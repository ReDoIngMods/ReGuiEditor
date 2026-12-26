#pragma once
#include <Base/Uuid/Uuid.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace editor {
	struct LayoutTreeNode {
		base::Uuid uniqueId;

		std::string type;
		std::string typeDisplayName;
		std::string name;

		// False for widgets that cannot hold children, such as UI components.
		bool allowsChildren = true;

		std::vector<LayoutTreeNode> children;

		[[nodiscard]] bool operator==(const LayoutTreeNode& other) const = default;
	};

	// What a property is. Cached per widget type; never changes while the widget exists.
	struct PropertyDescriptor {
		std::string name;
		std::string displayName;
		std::string description;

		std::string type;
		std::vector<std::string> options; // The values of an "Enum" property
		std::string picker; // A string property with a picker gets a button and takes dropped files: "video"
		bool hasRange = false; // A number property with a range gets a slider
		double minimum = 0.0;
		double maximum = 1.0;
		std::string maximumFrom; // The name of the property whose value is the maximum, for a range that depends on the widget

		[[nodiscard]] bool operator==(const PropertyDescriptor& other) const = default;
	};

	struct PropertyGroupSchema {
		std::string name;
		std::string displayName;
		std::string description;

		std::vector<PropertyDescriptor> properties;

		[[nodiscard]] bool operator==(const PropertyGroupSchema& other) const = default;
	};

	// The property layout of a widget type. The flat property order (groups in order, properties in order)
	// is the order of the PropertyValue vector that goes with it.
	struct PropertySchema {
		std::vector<PropertyGroupSchema> groups;
		std::string widgetType; // The MyGUI widget the type is drawn with, like TextBox; empty for a type that is not a widget.

		[[nodiscard]] bool operator==(const PropertySchema& other) const = default;

		[[nodiscard]] size_t countProperties() const {
			size_t count = 0;
			for (const PropertyGroupSchema& group : this->groups)
				count += group.properties.size();

			return count;
		}
	};

	// The current value of one property of the selected widget.
	struct PropertyValue {
		std::string text;            // String
		std::vector<double> numbers; // Float and Integer: 1; UDim, Vector2: 2; Vector3: 3; Color: 4; UDim2: 4 (x scale, x offset, y scale, y offset)
		bool boolean = false;        // Boolean

		bool hasValue = false;       // False when Lua gave no value that fits the property type

		[[nodiscard]] bool operator==(const PropertyValue& other) const = default;
	};

	// A JsonGui value that no property of the widget type covers. `type` is "String", "Float", "Boolean" or "Object"; an Object holds JSON text in value.text.
	struct CustomProperty {
		std::string name;
		std::string type;
		PropertyValue value;

		[[nodiscard]] bool operator==(const CustomProperty& other) const = default;
	};

	struct WidgetTypeInfo {
		std::string type;
		std::string displayName;
		std::string category = "Widgets"; // "Widgets" or "UI Components" unless the class sets its own.
		bool isComponent = false;         // A component goes into the selected widget instead of being drawn on the canvas.
		std::string mod;                  // The id of the mod that defined the type: sm.regui or an addon.
		std::string description;          // What the type is for, from its documentation.
	};

	// How far the edges of a widget move, in layout units.
	struct EdgeDeltas {
		float left = 0.0f;
		float top = 0.0f;
		float right = 0.0f;
		float bottom = 0.0f;

		[[nodiscard]] bool isZero() const { return this->left == 0.0f && this->top == 0.0f && this->right == 0.0f && this->bottom == 0.0f; }
	};

	struct WidgetBounds {
		float x = 0.0f;
		float y = 0.0f;
		float width = 0.0f;
		float height = 0.0f;

		[[nodiscard]] bool operator==(const WidgetBounds& other) const = default;
	};
}
