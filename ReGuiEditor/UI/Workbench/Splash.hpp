#pragma once
#include <memory>
#include <string_view>

class QPixmap;
class QWidget;

namespace platform {
	class FileSystem;
}

namespace ui {
	class SplashWindow;

	// The editor's logo, white, `logicalWidth` wide, sharp on the primary screen. A null pixmap when the file cannot be read.
	[[nodiscard]] QPixmap loadLogo(platform::FileSystem& fileSystem, int logicalWidth);

	// The start-up screen: the splash image, the editor name, the current step and a progress bar.
	class Splash {
		static constexpr int LOGO_WIDTH = 340;

		std::unique_ptr<SplashWindow> window_;
		int stepCount_ = 1;
		int completedSteps_ = 0;
	public:
		// `stepCount` is how many beginStep calls the start-up makes; it drives the progress bar.
		Splash(platform::FileSystem& fileSystem, int stepCount);
		~Splash();

		// Starts the next start-up step: advances the progress bar and shows its name.
		void beginStep(std::string_view text);

		// Replaces the text of the current step without advancing.
		void setStatus(std::string_view text);

		// Closes the splash once `window` is on screen.
		void finish(QWidget* window);
	};
}
