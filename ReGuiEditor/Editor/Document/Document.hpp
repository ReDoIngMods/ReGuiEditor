#pragma once
#include "LayoutTypes.hpp"
#include "Selection.hpp"

#include <Base/Signal/Signal.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace scripting {
	class LuaClassInstance;
	class LuaRuntime;
}

namespace editor {
	// The layout being edited. The tree lives in Lua; this keeps a copy and tells listeners when it changes.
	class Document final {
		static constexpr float POLL_INTERVAL_SECONDS = 0.1f;
		static constexpr float FAILED_REFRESH_RETRY_SECONDS = 2.0f;

		scripting::LuaRuntime& lua_;
		Selection selection_;

		std::filesystem::path layoutPath_;
		std::optional<LayoutTreeNode> layoutTree_;

		std::unordered_map<std::string, std::shared_ptr<const PropertySchema>> widgetInfoCache_;

		bool canUndo_ = false;
		bool canRedo_ = false;
		bool canPaste_ = false;
		bool isDirty_ = false;

		float pollTimer_ = 0.0f;
		float retryTimer_ = 0.0f;

		[[nodiscard]] bool refreshTree();
		[[nodiscard]] bool refreshHistory();
		[[nodiscard]] bool refreshAll();
		// Asks the Lua Loader to write the layout; on failure `error` says why.
		[[nodiscard]] bool writeLayout(const char* method, const std::filesystem::path& target, const std::string& format, std::string& error);

		bool applyHistoryChange(const char* method);
		bool selectNewWidget(const std::optional<base::Uuid>& uniqueId);
		bool selectNewWidgets(const std::vector<base::Uuid>& uniqueIds);
	public:
		base::Signal<> onLoaded;					 // A layout was loaded.
		base::Signal<> onTreeChanged;				 // The tree differs from the last read.
		base::Signal<> onHistoryChanged;			 // canUndo, canRedo, canPaste or isDirty differ from the last read.
		base::Signal<std::string> onOperationFailed; // Create, move or paste did not work; carries a short description for the user.

		explicit Document(scripting::LuaRuntime& lua) : lua_(lua), selection_(*this) {}

		Document(const editor::Document&) = delete;
		Document& operator=(const editor::Document&) = delete;

		[[nodiscard]] editor::Selection& getSelection() { return this->selection_; }
		[[nodiscard]] const editor::Selection& getSelection() const { return this->selection_; }

		// The Lua Loader, or nullptr when none is loaded.
		[[nodiscard]] scripting::LuaClassInstance* getLoader() const;

		// Re-reads tree, selection and history every POLL_INTERVAL_SECONDS to pick up changes made outside the editor.
		void poll(float deltaTime);

		// Re-reads tree, selection and history now.
		void refreshNow();

		// The Lua Loader reads a `.regui`, and converts a JsonGui `.gui` or a GuiInterface `.layout`.
		[[nodiscard]] bool loadLayout(const std::filesystem::path& layoutPath);

		// Starts an empty layout: a ReGuiInterface with nothing in it, and no file. Saving asks where to put it.
		[[nodiscard]] bool newLayout();

		// Starts a layout with what a template file holds, and no file of its own: saving asks where to put it.
		[[nodiscard]] bool newFromTemplate(const std::filesystem::path& templatePath);

		[[nodiscard]] bool hasLayout() const { return this->layoutTree_.has_value(); }
		[[nodiscard]] bool isDirty() const { return this->isDirty_; }

		// The file the layout was loaded from or last saved to; empty before the first load.
		[[nodiscard]] const std::filesystem::path& getLayoutPath() const { return this->layoutPath_; }

		// Writes the layout to `target` as `format` ("regui", "jsongui" or "guiinterface"). The layout is then unchanged and belongs to `target`.
		[[nodiscard]] bool saveLayout(const std::filesystem::path& target, const std::string& format, std::string& error);

		// Writes the layout to `target` as `format`; the layout itself is not affected.
		[[nodiscard]] bool exportLayout(const std::filesystem::path& target, const std::string& format, std::string& error);
		[[nodiscard]] const std::optional<editor::LayoutTreeNode>& getLayoutTree() const { return this->layoutTree_; }

		[[nodiscard]] static const editor::LayoutTreeNode* findLayoutNode(const editor::LayoutTreeNode& node, const base::Uuid& uniqueId);

		// Where a new widget goes when the user did not say: the selected widget if it takes children, otherwise its parent, otherwise the root. Empty without a layout.
		[[nodiscard]] std::optional<base::Uuid> getDefaultParentId() const;

		// The widget itself when it takes children, otherwise its parent; the root for a widget that is not in the tree. Empty without a layout.
		[[nodiscard]] std::optional<base::Uuid> getContainerFor(const base::Uuid& uniqueId) const;

		// Null when the widget type has no info. Valid until the tree changes.
		[[nodiscard]] std::shared_ptr<const editor::PropertySchema> getWidgetInfo(const std::string& type);

		// With a parent: only the types that widget accepts as a new child.
		[[nodiscard]] std::vector<editor::WidgetTypeInfo> getCreatableWidgetTypes(const std::optional<base::Uuid>& parentId = std::nullopt);
		[[nodiscard]] std::optional<base::Uuid> getWidgetUnderMouse(float x, float y);

		bool createWidget(const base::Uuid& parentId, const std::string& widgetType);
		bool deleteWidget(const base::Uuid& uniqueId);
		// One undo step; the widgets must not contain each other.
		bool deleteWidgets(const std::vector<base::Uuid>& uniqueIds);
		bool moveWidget(const base::Uuid& uniqueId, const base::Uuid& parentId, int index);

		[[nodiscard]] bool canUndo() const { return this->canUndo_; }
		[[nodiscard]] bool canRedo() const { return this->canRedo_; }
		[[nodiscard]] bool canPaste() const { return this->canPaste_; }

		bool undo();
		bool redo();

		// The widgets must not contain each other. Pasting selects the copies.
		bool copy(const std::vector<base::Uuid>& uniqueIds);
		bool cut(const std::vector<base::Uuid>& uniqueIds);
		bool paste(const base::Uuid& parentId);
	};
}
