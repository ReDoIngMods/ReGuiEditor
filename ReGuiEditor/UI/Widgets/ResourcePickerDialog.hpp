#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtGui/QImage>

#include <functional>
#include <optional>
#include <string>
#include <vector>

class QCheckBox;
class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;

namespace ui {
	class IconCache;

	// Picks a skin or a font from everything that is available: the game's and what the mods added. A picture of the one under the cursor is on the right.
	class ResourcePickerDialog final : public FramelessDialog {
		static constexpr int DIALOG_WIDTH = 1060;
		static constexpr int LIST_HEIGHT = 420;
		static constexpr int BUTTON_WIDTH = 96;
		static constexpr int SIDE_WIDTH = 340;
		static constexpr int PICTURE_HEIGHT = 220;
		static constexpr int NAME_COLUMN_WIDTH = 190;
		static constexpr int COLUMN_WIDTH = 88;
		static constexpr int MAX_SPIN = 1024;
		static constexpr int MAX_ZOOM = 8;
		static constexpr int FRAME_BORDERS = 4; // The frame of the picture takes this much from its size.
	public:
		struct Entry {
			QString name;
			QStringList cells;    // One for each of Options::headers.
			QString source;       // Where it comes from: the game, or the name of a mod.
			QString toolTip;      // The whole of a cell that is cut short.
			bool isFit = true;    // Made for the widget that is being edited, or for no widget that is known.
			bool isInternal = false; // A part of other skins that no layout uses on its own.
			QSize defaultSize;    // Of a skin: what it is made for.
		};

		// What the picture shows. Nothing is drawn when `image` is null.
		struct Picture {
			QImage image;
			QString error;
			QString info;                  // Facts about the entry, one on each line.
			std::vector<QRect> parts;      // The pieces of a skin, for the debug view.
		};

		enum class PreviewKind {
			None,
			Skin, // With a size and the debug view.
			Font  // With a text to draw.
		};

		// The picture of an entry; `size` is the size of the widget (not set for a font), `text` the text of a font, `state` which of the states of a skin is shown: normal, highlighted, pressed, disabled.
		using PictureProvider = std::function<Picture(const QString& name, const QSize& size, const QString& text, int state)>;

		struct Options {
			QString title;
			QStringList headers;  // The columns between the name and where it comes from.
			QString fitText;      // The check box that keeps only the entries that fit; empty when nothing can be said about fit.
			QString internalText; // The check box that adds the internal entries; empty when there are none.
			PreviewKind previewKind = PreviewKind::None;
			PictureProvider provider;
		};
	private:
		std::vector<Entry> entries_;
		Options options_;
		QLineEdit* search_ = nullptr;
		QCheckBox* onlyFit_ = nullptr;
		QCheckBox* withInternal_ = nullptr;
		QTreeWidget* list_ = nullptr;
		QLabel* picture_ = nullptr;
		QLabel* info_ = nullptr;
		QSpinBox* width_ = nullptr;
		QSpinBox* height_ = nullptr;
		QCheckBox* useDefaultSize_ = nullptr;
		QCheckBox* debugDraw_ = nullptr;
		QComboBox* state_ = nullptr;
		QLineEdit* sampleText_ = nullptr;
		std::optional<std::string> result_;
		QString current_;

		ResourcePickerDialog(QWidget* parent, IconCache& icons, std::vector<Entry> entries, const QString& current, const Options& options);

		void buildSide(QWidget* side);
		void fill();
		void choose();
		void showPicture();
		[[nodiscard]] const Entry* findEntry(const QString& name) const;
	protected:
		bool eventFilter(QObject* watched, QEvent* event) override;
	public:
		// The name that was chosen; nullopt when the dialog was cancelled.
		[[nodiscard]] static std::optional<std::string> pick(QWidget* parent, IconCache& icons, std::vector<Entry> entries, const QString& current, const Options& options);
	};
}
