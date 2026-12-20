#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <Video/Converter.hpp>
#include <Video/FmodRuntime.hpp>
#include <Video/VideoTypes.hpp>

#include <QtCore/QString>
#include <QtCore/qtmetamacros.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableWidget;
class QTimer;

namespace base {
	class ICache;
}

namespace editor {
	class ContentBrowser;
}

namespace platform {
	class Config;
	class FileSystem;
}

namespace ui {
	class FileIcons;
	class IconCache;
	class ThumbnailLoader;

	// File > Convert Video...: picks a video and an output folder, shows every setting of the converter, runs it and reports what it made.
	class VideoConverterDialog final : public FramelessDialog {
		Q_OBJECT

		static constexpr int DIALOG_WIDTH = 1040;
		static constexpr int DIALOG_HEIGHT = 800;
		static constexpr int MIN_WIDTH = 880;
		static constexpr int MIN_HEIGHT = 680;
		static constexpr int POLL_MILLISECONDS = 200;
		static constexpr int PREVIEW_MILLISECONDS = 50;

		enum class FieldKind { Integer, Number, Check, Text, Choice };

		struct Field {
			const char* key;
			const char* label;
			FieldKind kind;
			double minimum;
			double maximum;
			std::vector<const char*> choices;
			const char* group; // The tab of the field
		};

		static const std::vector<Field>& getFields();

		IconCache& icons_;
		ThumbnailLoader& thumbnails_;
		FileIcons& fileIcons_;
		editor::ContentBrowser& browser_;
		platform::FileSystem& fileSystem_;
		platform::Config& config_;
		video::Converter converter_;

		QLineEdit* input_ = nullptr;
		QLineEdit* output_ = nullptr;
		QComboBox* preset_ = nullptr;
		QLabel* source_ = nullptr;
		QLabel* estimate_ = nullptr;
		QProgressBar* progress_ = nullptr;
		QLabel* status_ = nullptr;
		QTableWidget* results_ = nullptr;
		QPushButton* convert_ = nullptr;
		QPushButton* cancel_ = nullptr;
		QPushButton* close_ = nullptr;
		QPushButton* play_ = nullptr;
		QTimer* timer_ = nullptr;
		QTimer* previewTimer_ = nullptr;
		std::unique_ptr<video::FmodRuntime> fmod_;
		std::string wavPath_;
		std::map<std::string, QWidget*> editors_;

		double sourceDuration_ = 0.0;
		double sourceFps_ = 0.0;
		int sourceWidth_ = 0;
		int sourceHeight_ = 0;
		bool isLoading_ = false;
		std::filesystem::path lastOutputPath_;
		std::filesystem::path lastOutputContentPath_;
		std::string convertedPath_;
		std::filesystem::path lastInputFolder_;

		void build();
		void load(const video::ConvertSettings& settings);
		[[nodiscard]] video::ConvertSettings collect() const;
		void applyPreset();
		void browseInput();
		void browseOutput();
		void readSource();
		void updateEstimate();
		void start();
		void poll();
		void showResult(const video::ConvertResult& result);
		void setRunning(bool running);
		void togglePreview();
	public:
		VideoConverterDialog(QWidget* parent, IconCache& icons, ThumbnailLoader& thumbnails, FileIcons& fileIcons, editor::ContentBrowser& browser, platform::FileSystem& fileSystem, base::ICache& cache, platform::Config& config);
		~VideoConverterDialog() override;

		// Starts with this video file chosen.
		void setInput(const QString& path);
		// The output folder (a $CONTENT_ path) of the last conversion that finished; empty when none did.
		[[nodiscard]] const std::string& getConvertedPath() const { return this->convertedPath_; }
	};
}
