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

namespace editor {
	class Document;

	// The widget the user works on: its id and the properties and bounds read from Lua.
	class Selection {
		Document& document_;

		std::optional<base::Uuid> id_;
		std::shared_ptr<const PropertySchema> schema_;
		std::vector<PropertyValue> values_;
		std::vector<PropertyValue> scratchValues_;
		std::optional<WidgetBounds> bounds_;
		std::optional<WidgetBounds> parentBounds_;

		// Writes one property through Lua and stores it on success. Does not refresh.
		[[nodiscard]] bool applyProperty(size_t index, const PropertyValue& value);
		[[nodiscard]] const PropertyDescriptor& getDescriptor(size_t index) const;

		[[nodiscard]] static const LayoutTreeNode* findParentNode(const LayoutTreeNode& node, const base::Uuid& uniqueId);

		// Drops schema, values and bounds. Emits onPropertiesChanged if there was something.
		void clearState();
	public:
		static constexpr size_t npos = static_cast<size_t>(-1);

		base::Signal<> onChanged;          // The selected id changed.
		base::Signal<> onPropertiesChanged; // Schema, values or bounds differ from the last read.

		explicit Selection(Document& document) : document_(document) {}

		void set(const std::optional<base::Uuid>& id);
		bool selectAt(float x, float y);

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
		[[nodiscard]] bool transform(float left, float top, float right, float bottom);

		// Reads the selected widget's properties and bounds. False if a Lua call failed.
		[[nodiscard]] bool refresh();
	};
}
