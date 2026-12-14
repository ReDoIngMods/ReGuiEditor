#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <QtGui/QColor>
#include <QtGui/QImage>

#include <optional>

class QLineEdit;
class QSpinBox;

namespace ui {
	class IconCache;

	// The square of saturation (to the right) and value (upwards) of one hue.
	class ColorPlane final : public QWidget {
		Q_OBJECT

		double hue_ = 0.0;
		double saturation_ = 1.0;
		double value_ = 1.0;
		QImage cache_;
		double cachedHue_ = -1.0;

		void pick(const QPointF& position);
	public:
		explicit ColorPlane(QWidget* parent);

		void setColor(double hue, double saturation, double value);
	Q_SIGNALS:
		void onPicked(double saturation, double value);
	protected:
		void paintEvent(QPaintEvent* event) override;
		void mousePressEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
	};

	// A bar of one channel from 0 to 1: the hue, or the opacity over a checkerboard in the colour.
	class ColorBar final : public QWidget {
		Q_OBJECT

		bool isHue_;
		double value_ = 0.0;
		QColor color_;

		void pick(const QPointF& position);
	public:
		ColorBar(bool isHue, QWidget* parent);

		void setValue(double value);
		void setColor(const QColor& color);
	Q_SIGNALS:
		void onPicked(double value);
	protected:
		void paintEvent(QPaintEvent* event) override;
		void mousePressEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
	};

	// Picks a colour with a plane, a hue bar and an opacity bar, and by its numbers and its hex code. The old colour stays beside the new one.
	class ColorPickerDialog final : public FramelessDialog {
		Q_OBJECT

		static constexpr int DIALOG_WIDTH = 360;
		static constexpr int PLANE_HEIGHT = 200;
		static constexpr int BUTTON_WIDTH = 96;

		QColor original_;
		double hue_ = 0.0;
		double saturation_ = 0.0;
		double value_ = 0.0;
		double alpha_ = 1.0;
		bool isSyncing_ = false;
		std::optional<QColor> result_;

		ColorPlane* plane_ = nullptr;
		ColorBar* hueBar_ = nullptr;
		ColorBar* alphaBar_ = nullptr;
		QWidget* newSwatch_ = nullptr;
		QLineEdit* hex_ = nullptr;
		QSpinBox* channels_[4] = {};

		ColorPickerDialog(QWidget* parent, IconCache& icons, const QColor& color, const QString& title);

		[[nodiscard]] QColor current() const;
		void setColor(const QColor& color, bool keepHue);
		void sync();
	public:
		// The colour the user accepted; nullopt when the dialog was cancelled.
		[[nodiscard]] static std::optional<QColor> pick(QWidget* parent, IconCache& icons, const QColor& color, const QString& title);
	};
}
