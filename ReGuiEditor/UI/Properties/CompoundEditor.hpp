#pragma once
#include "PropertyEditors.hpp"

#include <QtCore/QString>

#include <functional>
#include <vector>

class QLineEdit;
class QVBoxLayout;
class QWidget;

namespace ui {
	class IconCache;
	class NumberField;

	// UDim, UDim2, Vector2 and Vector3 as a tree like Roblox Studio shows it: a line with the whole value as text ("{0.5, 0}"), that opens into its parts
	// (UDim2: X and Y, which are UDims that open into Scale and Offset). Typing one number into a line fills the parts: a Vector gets it everywhere, a UDim as its scale when it is a fraction up to 1 and as its offset otherwise; a letter after a number (2s, 16o) says which.
	class CompoundEditor final : public PropertyEditor {
		struct Spec {
			QString label;
			QString axis;       // The colour of the tag: x, y, z, s or o.
			size_t first = 0;   // Of the numbers of the value.
			size_t count = 1;
			bool isOffset = false;
			std::vector<Spec> children;
		};

		static constexpr int INDENT = SPACE_3;

		IconCache& icons_;
		Spec root_;
		editor::PropertyValue value_;
		std::vector<std::function<void()>> refreshers_;
		std::vector<NumberField*> fields_;

		[[nodiscard]] static Spec makeVector(const QString& labels, size_t first);
		[[nodiscard]] static Spec makeUDim(const QString& label, const QString& axis, size_t first);
		[[nodiscard]] static QString formatNumber(double value);
		[[nodiscard]] QString format(const Spec& spec) const;
		struct Token {
			double value = 0.0;
			char unit = 0; // s, o, or 0 when none was typed
		};

		[[nodiscard]] static std::vector<Token> parseTokens(const QString& text);
		static void collectLeaves(const Spec& spec, std::vector<const Spec*>& leaves);

		void build(const Spec& spec, QWidget* parent, QVBoxLayout* into);
		void applyText(const Spec& spec, const QString& text);
		void commit();
		void refresh();
	public:
		CompoundEditor(const std::string& type, IconCache& icons, QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
	};
}
