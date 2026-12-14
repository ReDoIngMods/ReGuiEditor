#include "Selection.hpp"

#include "Document.hpp"
#include "LayoutCodec.hpp"
#include "LayoutTypes.hpp"

#include <Scripting/LuaClassInstance.hpp>

#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lua.h>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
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
	if (id == this->id_ && this->others_.empty())
		return;

	this->id_ = id;
	this->others_.clear();
	this->clearState();

	this->onChanged.emit();
	(void)this->refresh();
}

void editor::Selection::setMany(const std::vector<base::Uuid>& ids) {
	if (ids.empty()) {
		this->set(std::nullopt);
		return;
	}

	if (this->getIds() == ids)
		return;

	const bool primaryChanged = this->id_ != ids.front();
	this->id_ = ids.front();
	this->others_.clear();
	for (size_t index = 1; index < ids.size(); ++index) {
		if (ids[index] != ids.front() && std::find(this->others_.begin(), this->others_.end(), ids[index]) == this->others_.end())
			this->others_.push_back(ids[index]);
	}

	this->othersBounds_.clear();
	if (primaryChanged)
		this->clearState();

	this->onChanged.emit();
	(void)this->refresh();
}

void editor::Selection::toggle(const base::Uuid& id) {
	std::vector<base::Uuid> ids = this->getIds();
	const auto found = std::find(ids.begin(), ids.end(), id);
	if (found == ids.end()) {
		// The new widget becomes the primary one: it is what the user just worked on.
		ids.insert(ids.begin(), id);
	} else {
		ids.erase(found);
	}

	this->setMany(ids);
}

bool editor::Selection::toggleAt(float x, float y) {
	const std::optional<base::Uuid> found = this->document_.getWidgetUnderMouse(x, y);
	if (found)
		this->toggle(*found);

	return found.has_value();
}

std::vector<base::Uuid> editor::Selection::getIds() const {
	std::vector<base::Uuid> ids;
	if (!this->id_)
		return ids;

	ids.reserve(1 + this->others_.size());
	ids.push_back(*this->id_);
	ids.insert(ids.end(), this->others_.begin(), this->others_.end());
	return ids;
}

std::vector<base::Uuid> editor::Selection::getTopLevelIds() const {
	std::vector<base::Uuid> ids;
	if (!this->document_.getLayoutTree())
		return ids;

	// In the order of the tree, so that a paste keeps the widgets in the order they were in.
	const auto collect = [&](const auto& self, const LayoutTreeNode& node) -> void {
		if (this->isSelected(node.uniqueId) && !this->hasSelectedAncestor(node.uniqueId))
			ids.push_back(node.uniqueId);

		for (const LayoutTreeNode& child : node.children)
			self(self, child);
	};

	collect(collect, *this->document_.getLayoutTree());
	return ids;
}

bool editor::Selection::isSelected(const base::Uuid& id) const {
	return this->id_ == id || std::find(this->others_.begin(), this->others_.end(), id) != this->others_.end();
}

std::vector<std::optional<editor::WidgetBounds>> editor::Selection::getMemberBounds() const {
	std::vector<std::optional<WidgetBounds>> bounds;
	if (!this->id_)
		return bounds;

	bounds.reserve(1 + this->others_.size());
	bounds.push_back(this->bounds_);
	for (size_t index = 0; index < this->others_.size(); ++index)
		bounds.push_back(index < this->othersBounds_.size() ? this->othersBounds_[index] : std::nullopt);

	return bounds;
}

std::optional<editor::WidgetBounds> editor::Selection::getGroupBounds() const {
	std::optional<WidgetBounds> group;
	float right = 0.0f;
	float bottom = 0.0f;

	for (const std::optional<WidgetBounds>& member : this->getMemberBounds()) {
		if (!member)
			return std::nullopt;

		if (!group) {
			group = *member;
			right = member->x + member->width;
			bottom = member->y + member->height;
			continue;
		}

		group->x = std::min(group->x, member->x);
		group->y = std::min(group->y, member->y);
		right = std::max(right, member->x + member->width);
		bottom = std::max(bottom, member->y + member->height);
	}

	if (group) {
		group->width = right - group->x;
		group->height = bottom - group->y;
	}

	return group;
}

bool editor::Selection::pruneMembers() {
	const std::optional<LayoutTreeNode>& tree = this->document_.getLayoutTree();
	bool changed = false;

	const auto exists = [&](const base::Uuid& id) -> bool {
		return tree && Document::findLayoutNode(*tree, id);
	};

	for (size_t index = 0; index < this->others_.size();) {
		if (exists(this->others_[index])) {
			++index;
			continue;
		}

		this->others_.erase(this->others_.begin() + static_cast<std::ptrdiff_t>(index));
		if (index < this->othersBounds_.size())
			this->othersBounds_.erase(this->othersBounds_.begin() + static_cast<std::ptrdiff_t>(index));

		changed = true;
	}

	if (this->id_ && !exists(*this->id_) && !this->others_.empty()) {
		this->id_ = this->others_.front();
		this->others_.erase(this->others_.begin());
		this->othersBounds_.clear();
		this->clearState();
		changed = true;
	}

	return changed;
}

bool editor::Selection::hasSelectedAncestor(const base::Uuid& id) const {
	const std::optional<LayoutTreeNode>& tree = this->document_.getLayoutTree();
	if (!tree)
		return false;

	const LayoutTreeNode* parent = findParentNode(*tree, id);
	while (parent && parent->uniqueId != tree->uniqueId) {
		if (this->isSelected(parent->uniqueId))
			return true;

		parent = findParentNode(*tree, parent->uniqueId);
	}

	return false;
}

bool editor::Selection::refreshOtherProperties(scripting::LuaClassInstance& loader) {
	std::vector<MemberProperties> members(this->others_.size());
	for (size_t index = 0; index < this->others_.size(); ++index) {
		const LayoutTreeNode* node = this->document_.getLayoutTree() ? Document::findLayoutNode(*this->document_.getLayoutTree(), this->others_[index]) : nullptr;
		members[index].schema = node ? this->document_.getWidgetInfo(node->type) : nullptr;
		if (!members[index].schema)
			continue;

		(void)loader.call("getWidgetProperties", [&](lua_State* L, int position) -> void {
			if (lua_istable(L, position))
				LayoutCodec::readPropertyValues(L, position, *members[index].schema, members[index].values);
		}, this->others_[index]);
	}

	std::vector<PropertyState> states;
	if (this->schema_) {
		size_t count = 0;
		for (const PropertyGroupSchema& group : this->schema_->groups)
			count += group.properties.size();

		states.assign(count, PropertyState());
		for (size_t index = 0; index < count; ++index) {
			const PropertyDescriptor* descriptor = getDescriptor(*this->schema_, index);
			if (!descriptor)
				continue;

			if (!members.empty() && descriptor->name == "name")
				states[index].isShared = false;

			for (const MemberProperties& member : members) {
				const size_t otherIndex = member.schema ? findPropertyIndex(*member.schema, descriptor->name) : npos;
				const PropertyDescriptor* other = otherIndex == npos ? nullptr : getDescriptor(*member.schema, otherIndex);
				if (!other || other->type != descriptor->type || otherIndex >= member.values.size()) {
					states[index].isShared = false;
					continue;
				}

				if (index < this->values_.size() && member.values[otherIndex] != this->values_[index])
					states[index].isMixed = true;
			}
		}
	}

	const bool changed = states != this->propertyStates_;
	this->othersProperties_ = std::move(members);
	this->propertyStates_ = std::move(states);
	return changed;
}

void editor::Selection::refreshOtherBounds(scripting::LuaClassInstance& loader) {
	std::vector<std::optional<WidgetBounds>> bounds(this->others_.size());
	for (size_t index = 0; index < this->others_.size(); ++index) {
		(void)loader.call("getWidgetBounds", [&](lua_State* L, int position) -> void {
			if (lua_istable(L, position))
				bounds[index] = LayoutCodec::readBounds(L, position);
		}, this->others_[index]);
	}

	this->othersBounds_ = std::move(bounds);
}

bool editor::Selection::selectAt(float x, float y) {
	const std::optional<base::Uuid> found = this->document_.getWidgetUnderMouse(x, y);

	this->set(found);
	return found.has_value();
}

void editor::Selection::clearState() {
	const bool hadState = this->schema_ || !this->values_.empty() || this->bounds_ || this->parentBounds_ || !this->othersBounds_.empty() || this->supportsCustomProperties_ || !this->customProperties_.empty();

	this->schema_.reset();
	this->values_.clear();
	this->bounds_.reset();
	this->parentBounds_.reset();
	this->othersBounds_.clear();
	this->othersProperties_.clear();
	this->propertyStates_.clear();
	this->customProperties_.clear();
	this->supportsCustomProperties_ = false;

	if (hadState)
		this->onPropertiesChanged.emit();
}

const editor::PropertyDescriptor* editor::Selection::getDescriptor(const PropertySchema& schema, size_t index) {
	for (const PropertyGroupSchema& group : schema.groups) {
		if (index < group.properties.size())
			return &group.properties[index];

		index -= group.properties.size();
	}

	return nullptr;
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

size_t editor::Selection::findPropertyIndex(const PropertySchema& schema, std::string_view name) {
	size_t index = 0;
	for (const PropertyGroupSchema& group : schema.groups) {
		for (const PropertyDescriptor& descriptor : group.properties) {
			if (descriptor.name == name)
				return index;

			++index;
		}
	}

	return npos;
}

size_t editor::Selection::findPropertyIndex(std::string_view name) const {
	return this->schema_ ? findPropertyIndex(*this->schema_, name) : npos;
}

bool editor::Selection::applyProperty(size_t index, const PropertyValue& value) {
	const LayoutTreeNode* selected = this->getNode();
	scripting::LuaClassInstance* loader = this->document_.getLoader();
	if (!selected || !loader || !this->schema_ || index >= this->values_.size() || !value.hasValue)
		return false;

	const PropertyDescriptor* descriptor = getDescriptor(*this->schema_, index);
	if (!descriptor)
		return false;

	const auto pushValue = [&](lua_State* L) -> void {
		LayoutCodec::pushPropertyValue(L, *descriptor, value);
	};

	if (!loader->callBoolean("setWidgetProperty", selected->uniqueId, descriptor->name, pushValue))
		return false;

	this->values_[index] = value;
	return true;
}

bool editor::Selection::setPropertyValue(const std::string& name, const PropertyValue& value) {
	const size_t index = this->findPropertyIndex(name);
	if (index == npos)
		return false;

	scripting::LuaClassInstance* loader = this->document_.getLoader();
	const bool isGroup = !this->others_.empty() && loader;
	const bool isGrouped = isGroup && loader->callVoid("beginChangeGroup");

	bool success = this->applyProperty(index, value);

	// The other widgets get the value where they have the same property; "name" stays what it is, as names are unique among siblings.
	if (isGroup && name != "name" && this->document_.getLayoutTree()) {
		const PropertyDescriptor* primary = getDescriptor(*this->schema_, index);
		for (const base::Uuid& id : this->others_) {
			const LayoutTreeNode* node = Document::findLayoutNode(*this->document_.getLayoutTree(), id);
			const std::shared_ptr<const PropertySchema> schema = node ? this->document_.getWidgetInfo(node->type) : nullptr;
			if (!schema || !primary)
				continue;

			const size_t otherIndex = findPropertyIndex(*schema, name);
			const PropertyDescriptor* other = otherIndex == npos ? nullptr : getDescriptor(*schema, otherIndex);
			if (!other || other->type != primary->type)
				continue;

			success = loader->callBoolean("setWidgetProperty", id, other->name, [&](lua_State* L) -> void {
				LayoutCodec::pushPropertyValue(L, *other, value);
			}) && success;
		}
	}

	if (isGrouped)
		(void)loader->callVoid("endChangeGroup");

	// applyProperty already stored the value, so the refresh below sees no difference: the picture is told here.
	if (success)
		this->onPropertiesChanged.emit();

	(void)this->refresh();
	return success;
}

bool editor::Selection::setCustomProperty(const std::string& name, const std::string& type, const PropertyValue& value) {
	scripting::LuaClassInstance* loader = this->document_.getLoader();
	if (!loader || !this->id_ || name.empty() || !value.hasValue)
		return false;

	if (type == "Object" && !LayoutCodec::isJsonContainer(value.text))
		return false;

	const bool isGroup = !this->others_.empty();
	const bool isGrouped = isGroup && loader->callVoid("beginChangeGroup");

	bool success = false;
	for (const base::Uuid& id : this->getIds()) {
		success = loader->callBoolean("setCustomProperty", id, name, [&](lua_State* L) -> void {
			LayoutCodec::pushCustomValue(L, type, value);
		}) || success;
	}

	if (isGrouped)
		(void)loader->callVoid("endChangeGroup");

	if (success)
		this->onPropertiesChanged.emit();

	(void)this->refresh();
	return success;
}

bool editor::Selection::removeCustomProperty(const std::string& name) {
	scripting::LuaClassInstance* loader = this->document_.getLoader();
	if (!loader || !this->id_ || name.empty())
		return false;

	const bool isGroup = !this->others_.empty();
	const bool isGrouped = isGroup && loader->callVoid("beginChangeGroup");

	bool success = false;
	for (const base::Uuid& id : this->getIds())
		success = loader->callBoolean("removeCustomProperty", id, name) || success;

	if (isGrouped)
		(void)loader->callVoid("endChangeGroup");

	if (success)
		this->onPropertiesChanged.emit();

	(void)this->refresh();
	return success;
}

bool editor::Selection::computeTransform(const PropertyValue& position, const PropertyValue& size, const PropertyValue& anchorPoint, const EdgeDeltas& deltas, PropertyValue& newPosition, PropertyValue& newSize) {
	if (!position.hasValue || position.numbers.size() != 4 || !size.hasValue || size.numbers.size() != 4 || !anchorPoint.hasValue || anchorPoint.numbers.size() != 2)
		return false;

	const double widthChange = static_cast<double>(deltas.right) - deltas.left;
	const double heightChange = static_cast<double>(deltas.bottom) - deltas.top;

	newSize = size;
	newSize.numbers[1] += widthChange;
	newSize.numbers[3] += heightChange;

	newPosition = position;
	newPosition.numbers[1] += deltas.left + anchorPoint.numbers[0] * widthChange;
	newPosition.numbers[3] += deltas.top + anchorPoint.numbers[1] * heightChange;
	return true;
}

bool editor::Selection::transformPrimary(const EdgeDeltas& deltas) {
	const size_t positionIndex = this->findPropertyIndex("position");
	const size_t sizeIndex = this->findPropertyIndex("size");
	const size_t anchorIndex = this->findPropertyIndex("anchorPoint");
	if (positionIndex == npos || sizeIndex == npos || anchorIndex == npos)
		return false;

	PropertyValue newPosition;
	PropertyValue newSize;
	if (!computeTransform(this->values_[positionIndex], this->values_[sizeIndex], this->values_[anchorIndex], deltas, newPosition, newSize))
		return false;

	return this->applyProperty(sizeIndex, newSize) && this->applyProperty(positionIndex, newPosition);
}

bool editor::Selection::transformOther(const LayoutTreeNode& node, const EdgeDeltas& deltas) {
	scripting::LuaClassInstance* loader = this->document_.getLoader();
	const std::shared_ptr<const PropertySchema> schema = this->document_.getWidgetInfo(node.type);
	if (!loader || !schema)
		return false;

	std::vector<PropertyValue> values;
	bool hasProperties = false;
	if (!loader->call("getWidgetProperties", [&](lua_State* L, int index) -> void {
		hasProperties = lua_istable(L, index);
		if (hasProperties)
			LayoutCodec::readPropertyValues(L, index, *schema, values);
	}, node.uniqueId) || !hasProperties) {
		return false;
	}

	const size_t positionIndex = findPropertyIndex(*schema, "position");
	const size_t sizeIndex = findPropertyIndex(*schema, "size");
	const size_t anchorIndex = findPropertyIndex(*schema, "anchorPoint");
	if (positionIndex == npos || sizeIndex == npos || anchorIndex == npos || values.size() <= std::max({ positionIndex, sizeIndex, anchorIndex }))
		return false;

	PropertyValue newPosition;
	PropertyValue newSize;
	if (!computeTransform(values[positionIndex], values[sizeIndex], values[anchorIndex], deltas, newPosition, newSize))
		return false;

	const auto write = [&](size_t index, const PropertyValue& value) -> bool {
		const PropertyDescriptor* descriptor = getDescriptor(*schema, index);
		if (!descriptor)
			return false;

		return loader->callBoolean("setWidgetProperty", node.uniqueId, descriptor->name, [&](lua_State* L) -> void {
			LayoutCodec::pushPropertyValue(L, *descriptor, value);
		});
	};

	return write(sizeIndex, newSize) && write(positionIndex, newPosition);
}

bool editor::Selection::transformMembers(const std::vector<EdgeDeltas>& deltas) {
	const std::vector<base::Uuid> ids = this->getIds();
	if (ids.empty() || deltas.size() != ids.size())
		return false;

	bool isMoving = false;
	for (const EdgeDeltas& change : deltas)
		isMoving = isMoving || !change.isZero();

	if (!isMoving)
		return true;

	scripting::LuaClassInstance* loader = this->document_.getLoader();
	const bool isGrouped = loader && loader->callVoid("beginChangeGroup");

	bool success = true;
	for (size_t index = 0; index < ids.size(); ++index) {
		if (deltas[index].isZero() || this->hasSelectedAncestor(ids[index]))
			continue;

		if (index == 0) {
			success = this->transformPrimary(deltas[index]) && success;
			continue;
		}

		const LayoutTreeNode* node = this->document_.getLayoutTree() ? Document::findLayoutNode(*this->document_.getLayoutTree(), ids[index]) : nullptr;
		success = node && this->transformOther(*node, deltas[index]) && success;
	}

	if (isGrouped)
		(void)loader->callVoid("endChangeGroup");

	(void)this->refresh();
	return success;
}

void editor::Selection::beginChangeGroup() {
	if (scripting::LuaClassInstance* loader = this->document_.getLoader())
		(void)loader->callVoid("beginChangeGroup");
}

void editor::Selection::endChangeGroup() {
	if (scripting::LuaClassInstance* loader = this->document_.getLoader())
		(void)loader->callVoid("endChangeGroup");
}

bool editor::Selection::refresh() {
	if (this->pruneMembers())
		this->onChanged.emit();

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

	bool supportsCustomProperties = false;
	const bool customSucceeded = loader->call("getCustomProperties", [&](lua_State* L, int index) -> void {
		supportsCustomProperties = lua_istable(L, index);
		LayoutCodec::readCustomProperties(L, index, this->scratchCustomProperties_);
	}, selected->uniqueId);

	if (customSucceeded && (supportsCustomProperties != this->supportsCustomProperties_ || this->scratchCustomProperties_ != this->customProperties_)) {
		this->supportsCustomProperties_ = supportsCustomProperties;
		this->customProperties_.swap(this->scratchCustomProperties_);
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

	if (boundsSucceeded && !this->others_.empty()) {
		const std::vector<std::optional<WidgetBounds>> previous = this->othersBounds_;
		this->refreshOtherBounds(*loader);
		hasChanged = hasChanged || previous != this->othersBounds_;
	} else if (!this->othersBounds_.empty() && this->others_.empty()) {
		this->othersBounds_.clear();
	}

	if (boundsSucceeded && this->refreshOtherProperties(*loader))
		hasChanged = true;

	if (hasChanged)
		this->onPropertiesChanged.emit();

	return boundsSucceeded;
}
