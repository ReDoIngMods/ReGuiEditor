#pragma once
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtGui/QColor>

#include <vector>

class QEvent;
class QFrame;
class QWidget;

namespace ui {
	class IconCache;

	// Short messages in the bottom-right corner of the main window. They fade in and out; hovering one keeps it, clicking it
	// or its cross dismisses it.
	class Toasts final : public QObject {
		Q_OBJECT
	public:
		enum class Type {
			Info,
			Warning,
			Error
		};
	private:
		struct TypeLook {
			const char* name;
			const char* icon;
			QColor color;
			int milliseconds;
		};

		static constexpr int TOAST_MARGIN = SPACE_3;
		static constexpr int TOAST_SPACING = SPACE_2;
		static constexpr int TOAST_WIDTH = 344;
		static constexpr int MAX_TOASTS = 5;
		static constexpr int SLIDE_MILLISECONDS = 220;
		static constexpr int SLIDE_DISTANCE = 96;
		static constexpr int ACCENT_WIDTH = 4;
		static constexpr int ICON_SIZE = 16;

		static constexpr int INFO_MILLISECONDS = 3000;
		static constexpr int WARNING_MILLISECONDS = 5000;
		static constexpr int ERROR_MILLISECONDS = 8000;

		QWidget* anchor_;
		IconCache& icons_;
		std::vector<QFrame*> toasts_;

		[[nodiscard]] static TypeLook lookOf(Type type);

		// Animated, the toasts glide to their slots; otherwise they jump (the window moved).
		void reposition(bool animated);
		void dismiss(QFrame* toast);
	protected:
		bool eventFilter(QObject* watched, QEvent* event) override;
	public:
		Toasts(QWidget* anchor, IconCache& icons);

		// `durationMilliseconds` of 0 picks one from the type: errors stay longer than information.
		void show(Type type, const QString& title, const QString& message, int durationMilliseconds = 0);
	};
}
