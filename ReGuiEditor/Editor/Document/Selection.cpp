#include "Selection.hpp"

#include "Document.hpp"
#include "LayoutCodec.hpp"
#include "LayoutTypes.hpp"

#include <Scripting/LuaClassInstance.hpp>

#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lua.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

const editor::LayoutTreeNode* editor::Selection::getNode() const {
	if (!this->id_ || !this->document_.getLayoutTree())
		return nullptr;

	return Document::findLayoutNode(*this->document_.getLayoutTree(), *this->id_);
}

void editor::Selection::set(const std::optional<base::Uuid>& id) {
	if (id == this->id_)
		return;

	this->id_ = id;
	this->clearState();

	this->onChanged.emit();
	(void)this->refresh();
}

bool editor::Selection::selectAt(float x, float y) {
	const std::optional<base::Uuid> found = this->document_.getWidgetUnderMouse(x, y);

	this->set(found);
	return found.has_value();
}

void editor::Selection::clearState() {
	const bool hadState = this->schema_ || !this->values_.empty() || this->bounds_ || this->parentBounds_;

	this->schema_.reset();
	this->values_.clear();
	this->bounds_.reset();
	this->parentBounds_.reset();

	if (hadState)
		this->onPropertiesChanged.emit();
}

const editor::PropertyDescriptor& editor::Selection::getDescriptor(size_t index) const {
	for (const PropertyGroupSchema& group : this->schema_->groups) {
		if (index < group.properties.size())
			return group.properties[index];

		index -= group.properties.size();
	}

	static const editor::PropertyDescriptor empty;
	return empty;
}

const editor::LayoutTreeNode* editor::Selection::findParentNode(const LayoutTreeNode& node, const base::Uuid& uniqueId) {
	for (const LayoutTreeNode& child : node.children) {
		if (child.uniqueId == uniqueId)
			return &node;

		if (const LayoutTreeNode* found = findParentNode(child, uniqueId))
			return found;
	}

	return nullptr;
}

size_t editor::Selection::findPropertyIndex(std::string_view name) const {
	if (!this->schema_)
		return npos;

	size_t index = 0;
	for (const PropertyGroupSchema& group : this->schema_->groups) {
		for (const PropertyDescriptor& descriptor : group.properties) {
			if (descriptor.name == name)
				return index;

			++index;
		}
	}

	return npos;
}

bool editor::Selection::applyProperty(size_t index, const PropertyValue& value) {
	const LayoutTreeNode* selected = this->getNode();
	scripting::LuaClassInstance* loader = this->document_.getLoader();
	if (!selected || !loader || !this->schema_ || index >= this->values_.size() || !value.hasValue)
		return false;

	const PropertyDescriptor& descriptor = this->getDescriptor(index);
	const auto pushValue = [&](lua_State* L) -> void {
		LayoutCodec::pushPropertyValue(L, descriptor, value);
	};

	if (!loader->callBoolean("setWidgetProperty", selected->uniqueId, descriptor.name, pushValue))
		return false;

	this->values_[index] = value;
	return true;
}

bool editor::Selection::setPropertyValue(const std::string& name, const PropertyValue& value) {
	const size_t index = this->findPropertyIndex(name);
	if (index == npos || !this->applyProperty(index, value))
		return false;

	(void)this->refresh();
	return true;
}

bool editor::Selection::transform(float left, float top, float right, float bottom) {
	if (left == 0.0f && top == 0.0f && right == 0.0f && bottom == 0.0f)
		return true;

	const size_t positionIndex = this->findPropertyIndex("position");
	const size_t sizeIndex = this->findPropertyIndex("size");
	const size_t anchorIndex = this->findPropertyIndex("anchorPoint");
	if (positionIndex == npos || sizeIndex == npos || anchorIndex == npos)
		return false;

	const PropertyValue& position = this->values_[positionIndex];
	const PropertyValue& size = this->values_[sizeIndex];
	const PropertyValue& anchorPoint = this->values_[anchorIndex];
	if (!position.hasValue || position.numbers.size() != 4 || !size.hasValue || size.numbers.size() != 4 || !anchorPoint.hasValue || anchorPoint.numbers.size() != 2)
		return false;

	const double widthChange = static_cast<double>(right) - left;
	const double heightChange = static_cast<double>(bottom) - top;

	PropertyValue newSize = size;
	newSize.numbers[1] += widthChange;
	newSize.numbers[3] += heightChange;

	PropertyValue newPosition = position;
	newPosition.numbers[1] += left + anchorPoint.numbers[0] * widthChange;
	newPosition.numbers[3] += top + anchorPoint.numbers[1] * heightChange;

	scripting::LuaClassInstance* loader = this->document_.getLoader();
	const bool isGrouped = loader && loader->callVoid("beginChangeGroup");
	const bool success = this->applyProperty(sizeIndex, newSize) && this->applyProperty(positionIndex, newPosition);
	if (isGrouped)
		(void)loader->callVoid("endChangeGroup");

	(void)this->refresh();
	return success;
}

bool editor::Selection::refresh() {
	const LayoutTreeNode* selected = this->getNode();
	scripting::LuaClassInstance* loader = this->document_.getLoader();
	if (!selected || !loader) {
		this->clearState();
		return true;
	}

	const std::shared_ptr<const PropertySchema> info = this->document_.getWidgetInfo(selected->type);
	if (!info)
		return false;

	bool hasChanged = false;
	if (!this->schema_ || (this->schema_ != info && *this->schema_ != *info)) {
		this->schema_ = info;
		hasChanged = true;
	}

	bool hasProperties = false;
	const bool propertiesSucceeded = loader->call("getWidgetProperties", [&](lua_State* L, int index) -> void {
		hasProperties = lua_istable(L, index);

		if (hasProperties)
			LayoutCodec::readPropertyValues(L, index, *this->schema_, this->scratchValues_);
	}, selected->uniqueId);

	if (!propertiesSucceeded) {
		if (hasChanged)
			this->onPropertiesChanged.emit();

		return false;
	}

	if (!hasProperties) {
		this->clearState();
		return true;
	}

	if (this->scratchValues_ != this->values_) {
		this->values_.swap(this->scratchValues_);
		hasChanged = true;
	}

	std::optional<WidgetBounds> bounds;
	const bool boundsSucceeded = loader->call("getWidgetBounds", [&](lua_State* L, int index) -> void {
		if (lua_istable(L, index))
			bounds = LayoutCodec::readBounds(L, index);
	}, selected->uniqueId);

	std::optional<WidgetBounds> parentBounds;
	if (boundsSucceeded && this->document_.getLayoutTree()) {
		const LayoutTreeNode* parent = findParentNode(*this->document_.getLayoutTree(), selected->uniqueId);
		if (parent && parent->uniqueId != this->document_.getLayoutTree()->uniqueId) {
			(void)loader->call("getWidgetBounds", [&](lua_State* L, int index) -> void {
				if (lua_istable(L, index))
					parentBounds = LayoutCodec::readBounds(L, index);
			}, parent->uniqueId);
		}
	}

	if (boundsSucceeded && parentBounds != this->parentBounds_) {
		this->parentBounds_ = parentBounds;
		hasChanged = true;
	}

	if (boundsSucceeded && bounds != this->bounds_) {
		this->bounds_ = bounds;
		hasChanged = true;
	}

	if (hasChanged)
		this->onPropertiesChanged.emit();

	return boundsSucceeded;
}
