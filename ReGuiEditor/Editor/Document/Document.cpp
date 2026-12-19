#include "Document.hpp"

#include "LayoutCodec.hpp"
#include "LayoutTypes.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Scripting/LuaClassInstance.hpp>
#include <Scripting/LuaRuntime.hpp>
#include <Scripting/LuaUtil.hpp>

#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lua.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

scripting::LuaClassInstance* editor::Document::getLoader() const {
	scripting::LuaClassInstance* loader = this->lua_.getLoader();
	if (!loader || !loader->exists())
		return nullptr;
	
	return loader;
}

void editor::Document::poll(float deltaTime) {
	if (this->retryTimer_ > 0.0f) {
		this->retryTimer_ -= deltaTime;
		return;
	}

	// There is always a layout to work on. The Loader has none when it was just loaded again (a script changed): the file the layout came from is read again, or a new one is started.
	if (!this->hasLayout() && this->getLoader()) {
		const std::filesystem::path path = this->layoutPath_;
		const bool wasOpen = !path.empty();
		const bool success = wasOpen ? this->loadLayout(path) || this->newLayout() : this->newLayout();
		if (!success) {
			this->retryTimer_ = FAILED_REFRESH_RETRY_SECONDS;
			return;
		}

		if (wasOpen && this->hasLayout())
			this->onOperationFailed.emit("The scripts were reloaded, so the layout was read from its file again. Changes that were not saved are gone.");
	}

	this->pollTimer_ += deltaTime;
	if (this->pollTimer_ < POLL_INTERVAL_SECONDS)
		return;

	this->pollTimer_ = 0.0f;
	if (!this->refreshAll())
		this->retryTimer_ = FAILED_REFRESH_RETRY_SECONDS;
}

void editor::Document::refreshNow() {
	(void)this->refreshAll();
}

bool editor::Document::refreshAll() {
	const bool treeSucceeded = this->refreshTree();
	const bool selectionSucceeded = this->selection_.refresh();
	const bool historySucceeded = this->refreshHistory();

	return treeSucceeded && selectionSucceeded && historySucceeded;
}

bool editor::Document::refreshTree() {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		LOG_ERROR(CATEGORY_LAYOUT, "No Lua Loader class is loaded.");
		return false;
	}

	std::optional<editor::LayoutTreeNode> layoutTree;
	if (loader) {
		bool isValid = true;

		const bool success = loader->call("getLayoutTree", [&](lua_State* L, int index) -> void {
			if (lua_istable(L, index)) {
				editor::LayoutTreeNode root;
				isValid = editor::LayoutCodec::readTreeNode(L, index, root);
				layoutTree = std::move(root);
			} else {
				isValid = lua_isnil(L, index);
			}
		});

		if (!success)
			return false;

		if (!isValid) {
			LOG_ERROR(CATEGORY_LAYOUT, "The Lua 'getLayoutTree' method returned an invalid tree: it must be nil, or a table where every node has a Uuid 'uniqueId'.");
			return false;
		}
	}

	if (layoutTree == this->layoutTree_)
		return true;

	this->layoutTree_ = std::move(layoutTree);
	this->widgetInfoCache_.clear();

	if (this->selection_.getId() && !this->selection_.getNode())
		this->selection_.set(std::nullopt);

	this->onTreeChanged.emit();
	return true;
}

std::shared_ptr<const editor::PropertySchema> editor::Document::getWidgetInfo(const std::string& type) {
	const auto cached = this->widgetInfoCache_.find(type);
	if (cached != this->widgetInfoCache_.end())
		return cached->second;

	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader)
		return nullptr;

	PropertySchema schema;
	bool hasInfo = false;

	const bool success = loader->call("getWidgetInfo", [&](lua_State* L, int index) -> void {
		hasInfo = lua_istable(L, index);

		if (hasInfo)
			schema = LayoutCodec::readWidgetInfo(L, index);
	}, type);

	if (!success)
		return nullptr;

	if (!hasInfo) {
		LOG_ERROR(CATEGORY_LAYOUT, "The Lua 'getWidgetInfo' method returned no info for the type '{}'.", type);
		return nullptr;
	}

	return this->widgetInfoCache_.emplace(type, std::make_shared<const PropertySchema>(std::move(schema))).first->second;
}

bool editor::Document::refreshHistory() {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		LOG_ERROR(CATEGORY_LAYOUT, "No Lua Loader class is loaded.");
		return false;
	}

	bool canUndo = false;
	bool canRedo = false;
	bool canPaste = false;
	bool isDirty = false;

	if (loader) {
		const bool success = loader->call("getHistoryState", [&](lua_State* L, int index) -> void {
			canUndo = editor::LayoutCodec::readBoolean(L, index, "canUndo");
			canRedo = editor::LayoutCodec::readBoolean(L, index, "canRedo");
			canPaste = editor::LayoutCodec::readBoolean(L, index, "canPaste");
			isDirty = editor::LayoutCodec::readBoolean(L, index, "isDirty");
		});

		if (!success)
			return false;
	}

	if (canUndo == this->canUndo_ && canRedo == this->canRedo_ && canPaste == this->canPaste_ && isDirty == this->isDirty_)
		return true;

	this->canUndo_ = canUndo;
	this->canRedo_ = canRedo;
	this->canPaste_ = canPaste;
	this->isDirty_ = isDirty;

	this->onHistoryChanged.emit();
	return true;
}

bool editor::Document::loadLayout(const std::filesystem::path& layoutPath) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		LOG_ERROR(CATEGORY_LAYOUT, "No Lua Loader class is loaded.");
		return false;
	}

	if (!loader->callBoolean("loadLayout", layoutPath.generic_string()))
		return false;

	this->layoutPath_ = layoutPath;
	this->retryTimer_ = 0.0f;

	this->refreshNow();
	this->onLoaded.emit();
	return true;
}

bool editor::Document::newLayout() {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader || !loader->callBoolean("newLayout"))
		return false;

	this->layoutPath_.clear();
	this->retryTimer_ = 0.0f;

	this->refreshNow();
	this->onLoaded.emit();
	return true;
}

bool editor::Document::newFromTemplate(const std::filesystem::path& templatePath) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		LOG_ERROR(CATEGORY_LAYOUT, "No Lua Loader class is loaded.");
		return false;
	}

	if (!loader->callBoolean("loadLayout", templatePath.generic_string()))
		return false;

	this->layoutPath_.clear();
	this->retryTimer_ = 0.0f;

	this->refreshNow();
	this->onLoaded.emit();
	return true;
}

bool editor::Document::writeLayout(const char* method, const std::filesystem::path& target, const std::string& format, std::string& error) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		error = "No Lua Loader class is loaded.";
		return false;
	}

	// The Loader returns nothing when it worked, and the reason when it did not.
	const bool called = loader->call(method, [&](lua_State* L, int index) -> void {
		if (lua_isstring(L, index))
			error = lua_tostring(L, index);
	}, target.generic_string(), format);

	if (!called && error.empty())
		error = "The Lua Loader failed to write the layout.";

	return called && error.empty();
}

bool editor::Document::saveLayout(const std::filesystem::path& target, const std::string& format, std::string& error) {
	if (!this->writeLayout("saveLayout", target, format, error))
		return false;

	this->layoutPath_ = target;
	(void)this->refreshHistory();
	return true;
}

bool editor::Document::exportLayout(const std::filesystem::path& target, const std::string& format, std::string& error) {
	return this->writeLayout("exportLayout", target, format, error);
}

const editor::LayoutTreeNode* editor::Document::findLayoutNode(const editor::LayoutTreeNode& node, const base::Uuid& uniqueId) {
	if (node.uniqueId == uniqueId)
		return &node;

	for (const editor::LayoutTreeNode& child : node.children) {
		if (const editor::LayoutTreeNode* found = editor::Document::findLayoutNode(child, uniqueId))
			return found;
	}

	return nullptr;
}

// The parent of `target` in the subtree of `node`, or null.
[[nodiscard]] static const editor::LayoutTreeNode* findParentNode(const editor::LayoutTreeNode& node, const base::Uuid& target) {
	for (const editor::LayoutTreeNode& child : node.children) {
		if (child.uniqueId == target)
			return &node;

		if (const editor::LayoutTreeNode* found = findParentNode(child, target))
			return found;
	}

	return nullptr;
}

std::optional<base::Uuid> editor::Document::getContainerFor(const base::Uuid& uniqueId) const {
	if (!this->layoutTree_)
		return std::nullopt;

	const editor::LayoutTreeNode& root = *this->layoutTree_;
	const editor::LayoutTreeNode* node = editor::Document::findLayoutNode(root, uniqueId);
	if (!node)
		return root.uniqueId;

	if (node->allowsChildren)
		return node->uniqueId;

	const editor::LayoutTreeNode* parent = findParentNode(root, uniqueId);
	return parent ? parent->uniqueId : root.uniqueId;
}

std::optional<base::Uuid> editor::Document::getDefaultParentId() const {
	if (!this->layoutTree_)
		return std::nullopt;

	const std::optional<base::Uuid>& selected = this->selection_.getId();
	return selected ? this->getContainerFor(*selected) : std::optional<base::Uuid>(this->layoutTree_->uniqueId);
}

std::optional<base::Uuid> editor::Document::getWidgetUnderMouse(float x, float y) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader)
		return std::nullopt;

	return loader->callUuid("getWidgetUnderMouse", x, y);
}

bool editor::Document::selectNewWidget(const std::optional<base::Uuid>& uniqueId) {
	if (!uniqueId)
		return false;

	// The tree must know the widget before it can be selected; the selection reads it right away.
	(void)this->refreshTree();
	this->selection_.set(uniqueId);
	(void)this->refreshHistory();
	return true;
}

bool editor::Document::selectNewWidgets(const std::vector<base::Uuid>& uniqueIds) {
	if (uniqueIds.empty())
		return false;

	(void)this->refreshTree();
	this->selection_.setMany(uniqueIds);
	(void)this->refreshHistory();
	return true;
}

std::vector<editor::WidgetTypeInfo> editor::Document::getCreatableWidgetTypes(const std::optional<base::Uuid>& parentId) {
	std::vector<editor::WidgetTypeInfo> widgetTypes;

	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader)
		return widgetTypes;

	const auto read = [&](lua_State* L, int index) -> void {
		widgetTypes = editor::LayoutCodec::readWidgetTypes(L, index);
	};

	if (parentId)
		(void)loader->call("getWidgetTypes", read, *parentId);
	else
		(void)loader->call("getWidgetTypes", read);

	return widgetTypes;
}

bool editor::Document::createWidget(const base::Uuid& parentId, const std::string& widgetType) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		this->onOperationFailed.emit("No Lua Loader class is loaded.");
		return false;
	}

	if (this->selectNewWidget(loader->callUuid("createWidget", parentId, widgetType)))
		return true;

	this->onOperationFailed.emit("Failed to create the widget.");
	return false;
}

bool editor::Document::deleteWidget(const base::Uuid& uniqueId) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		this->onOperationFailed.emit("No Lua Loader class is loaded.");
		return false;
	}

	if (!loader->callBoolean("deleteWidget", uniqueId)) {
		this->onOperationFailed.emit("Failed to delete the widget.");
		return false;
	}

	this->refreshNow();
	return true;
}

bool editor::Document::deleteWidgets(const std::vector<base::Uuid>& uniqueIds) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		this->onOperationFailed.emit("No Lua Loader class is loaded.");
		return false;
	}

	const bool isGrouped = loader->callVoid("beginChangeGroup");

	bool success = true;
	for (const base::Uuid& id : uniqueIds)
		success = loader->callBoolean("deleteWidget", id) && success;

	if (isGrouped)
		(void)loader->callVoid("endChangeGroup");

	if (!success)
		this->onOperationFailed.emit("Failed to delete a widget.");

	this->refreshNow();
	return success;
}

bool editor::Document::moveWidget(const base::Uuid& uniqueId, const base::Uuid& parentId, int index) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		this->onOperationFailed.emit("No Lua Loader class is loaded.");
		return false;
	}

	if (!loader->callBoolean("moveWidget", uniqueId, parentId, static_cast<double>(index))) {
		this->onOperationFailed.emit("Failed to move the widget.");
		return false;
	}

	this->refreshNow();
	return true;
}

bool editor::Document::applyHistoryChange(const char* method) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		this->onOperationFailed.emit("No Lua Loader class is loaded.");
		return false;
	}

	if (!loader->callBoolean(method))
		return false;

	this->refreshNow();
	return true;
}

bool editor::Document::undo() {
	return this->applyHistoryChange("undoChange");
}

bool editor::Document::redo() {
	return this->applyHistoryChange("redoChange");
}

bool editor::Document::copy(const std::vector<base::Uuid>& uniqueIds) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader || uniqueIds.empty())
		return false;

	const bool success = loader->callBoolean("copyWidgets", [&](lua_State* L) -> void {
		lua_createtable(L, static_cast<int>(uniqueIds.size()), 0);
		int index = 1;
		for (const base::Uuid& id : uniqueIds) {
			scripting::LuaUtils::pushArgument(L, id);
			lua_rawseti(L, -2, index++);
		}
	});

	(void)this->refreshHistory();
	return success;
}

bool editor::Document::cut(const std::vector<base::Uuid>& uniqueIds) {
	return this->copy(uniqueIds) && this->deleteWidgets(uniqueIds);
}

bool editor::Document::paste(const base::Uuid& parentId) {
	scripting::LuaClassInstance* loader = this->getLoader();
	if (!loader) {
		this->onOperationFailed.emit("No Lua Loader class is loaded.");
		return false;
	}

	std::vector<base::Uuid> pasted;
	(void)loader->call("pasteWidgets", [&](lua_State* L, int index) -> void {
		if (!lua_istable(L, index))
			return;

		const int count = static_cast<int>(lua_objlen(L, index));
		for (int position = 1; position <= count; ++position) {
			lua_rawgeti(L, index, position);
			if (const std::optional<base::Uuid> id = scripting::LuaUtils::readUuid(L, -1))
				pasted.push_back(*id);

			lua_pop(L, 1);
		}
	}, parentId);

	if (this->selectNewWidgets(pasted))
		return true;

	this->onOperationFailed.emit("Failed to paste.");
	return false;
}
