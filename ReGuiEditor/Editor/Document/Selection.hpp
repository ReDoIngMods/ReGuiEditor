#pragma once
#include "LayoutTypes.hpp"

#include <Base/Signal/Signal.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace scripting {
	class LuaClassInstance;
}

namespace editor {
	class Document;

	// The widgets the user works on. The primary one, the last picked, has its properties and bounds read from Lua; the others only have bounds.
	class Selection {
	public:
		// What the selected widgets have in common at one of the primary widget's properties.
		struct PropertyState {
			bool isShared = true; // Every selected widget has the property, with the same type, so an edit reaches all of them.
			bool isMixed = false; // The values differ.

			[[nodiscard]] bool operator==(const PropertyState& other) const = default;
		};

	private:
		struct MemberProperties {
			std::shared_ptr<const PropertySchema> schema;
			std::vector<PropertyValue> values;
		};

		Document& document_;

		std::optional<base::Uuid> id_;
		std::vector<base::Uuid> others_;
		std::vector<std::optional<WidgetBounds>> othersBounds_;
		std::vector<MemberProperties> othersProperties_;
		std::vector<PropertyState> propertyStates_;
		std::shared_ptr<const PropertySchema> schema_;
		std::vector<PropertyValue> values_;
		std::vector<PropertyValue> scratchValues_;
		std::optional<WidgetBounds> bounds_;
		std::optional<WidgetBounds> parentBounds_;
		std::vector<CustomProperty> customProperties_;
		std::vector<CustomProperty> scratchCustomProperties_;
		bool supportsCustomProperties_ = false;

		// Writes one property through Lua and stores it on success. Does not refresh.
		[[nodiscard]] bool applyProperty(size_t index, const PropertyValue& value);
		[[nodiscard]] const PropertyDescriptor& getDescriptor(size_t index) const;

		[[nodiscard]] static const LayoutTreeNode* findParentNode(const LayoutTreeNode& node, const base::Uuid& uniqueId);

		// The properties an edge move writes: the offsets of position and size, which the anchor point splits between them.
		[[nodiscard]] static bool computeTransform(const PropertyValue& position, const PropertyValue& size, const PropertyValue& anchorPoint, const EdgeDeltas& deltas, PropertyValue& newPosition, PropertyValue& newSize);

		[[nodiscard]] bool transformPrimary(const EdgeDeltas& deltas);
		[[nodiscard]] bool transformOther(const LayoutTreeNode& node, const EdgeDeltas& deltas);

		// Drops the members that are no longer in the layout, and makes another one primary if the primary is gone. True if anything changed.
		[[nodiscard]] bool pruneMembers();

		// Whether a widget above this one in the tree is selected too; this one then follows it and needs no change of its own.
		[[nodiscard]] bool hasSelectedAncestor(const base::Uuid& id) const;

		void refreshOtherBounds(scripting::LuaClassInstance& loader);

		// Reads the properties of the other widgets and works out what they share with the primary one. True if that changed.
		[[nodiscard]] bool refreshOtherProperties(scripting::LuaClassInstance& loader);

		[[nodiscard]] static size_t findPropertyIndex(const PropertySchema& schema, std::string_view name);
		[[nodiscard]] static const PropertyDescriptor* getDescriptor(const PropertySchema& schema, size_t index);

		// Drops schema, values and bounds. Emits onPropertiesChanged if there was something.
		void clearState();
	public:
		static constexpr size_t npos = static_cast<size_t>(-1);

		base::Signal<> onChanged;          // The selected id changed.
		base::Signal<> onPropertiesChanged; // Schema, values or bounds differ from the last read.

		explicit Selection(Document& document) : document_(document) {}

		// Selects one widget, or none.
		void set(const std::optional<base::Uuid>& id);
		bool selectAt(float x, float y);

		// Selects several widgets; the first becomes the primary one.
		void setMany(const std::vector<base::Uuid>& ids);

		// Adds the widget to the selection, or takes it out if it is in. A widget that is taken out while primary hands that over to the next one.
		void toggle(const base::Uuid& id);
		bool toggleAt(float x, float y);

		// The selected widgets that have no selected ancestor, in the order of getIds(). What a move, copy or delete acts on: the rest come with them.
		[[nodiscard]] std::vector<base::Uuid> getTopLevelIds() const;

		// Per property of the primary widget, as getSchema() lists them. Everything is shared and not mixed with one widget selected.
		[[nodiscard]] const std::vector<PropertyState>& getPropertyStates() const { return this->propertyStates_; }

		// All selected widgets, the primary one first.
		[[nodiscard]] std::vector<base::Uuid> getIds() const;
		[[nodiscard]] bool isSelected(const base::Uuid& id) const;
		[[nodiscard]] size_t getCount() const { return this->id_ ? 1 + this->others_.size() : 0; }

		// The bounds of every selected widget in the order of getIds(), and the rectangle around all of them.
		[[nodiscard]] std::vector<std::optional<WidgetBounds>> getMemberBounds() const;
		[[nodiscard]] std::optional<WidgetBounds> getGroupBounds() const;

		[[nodiscard]] const std::optional<base::Uuid>& getId() const { return this->id_; }
		[[nodiscard]] const LayoutTreeNode* getNode() const;

		[[nodiscard]] const PropertySchema* getSchema() const { return this->schema_.get(); }
		[[nodiscard]] const std::vector<PropertyValue>& getValues() const { return this->values_; }
		[[nodiscard]] const std::optional<WidgetBounds>& getBounds() const { return this->bounds_; }
		// The parent of the selected widget; empty for the root, whose children measure from the top left of the canvas.
		[[nodiscard]] const std::optional<WidgetBounds>& getParentBounds() const { return this->parentBounds_; }

		// Index into getValues(), or npos.
		[[nodiscard]] size_t findPropertyIndex(std::string_view name) const;

		[[nodiscard]] bool setPropertyValue(const std::string& name, const PropertyValue& value);

		// The primary widget's JsonGui values that no property of its type covers. False when its type takes none.
		[[nodiscard]] bool supportsCustomProperties() const { return this->supportsCustomProperties_; }
		[[nodiscard]] const std::vector<CustomProperty>& getCustomProperties() const { return this->customProperties_; }

		// Adds or changes a custom property of `type` ("String", "Float", "Boolean" or "Object") on every selected widget that takes custom properties. One undo step.
		// An Object holds JSON text in value.text; false when the text is not a JSON object or array.
		[[nodiscard]] bool setCustomProperty(const std::string& name, const std::string& type, const PropertyValue& value);

		// Removes the custom property from every selected widget that has it. One undo step.
		[[nodiscard]] bool removeCustomProperty(const std::string& name);

		// Moves the edges of every selected widget by its own deltas, in the order of getIds(). One undo step.
		[[nodiscard]] bool transformMembers(const std::vector<EdgeDeltas>& deltas);

		// Everything between beginChangeGroup and endChangeGroup is one undo step: a drag that moves the widgets while the mouse is down.
		void beginChangeGroup();
		void endChangeGroup();

		// Reads the selected widget's properties and bounds. False if a Lua call failed.
		[[nodiscard]] bool refresh();
	};
}
