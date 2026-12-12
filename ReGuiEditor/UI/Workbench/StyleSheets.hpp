#pragma once
#include <Base/HotReload/HotReloadable.hpp>

#include <cstdint>
#include <string>
#include <vector>

class QApplication;

namespace platform {
	class FileSystem;
}

namespace ui {
	// The editor's Qt style sheets: the .qss files in $RGE_DATA/Styles, applied to the whole application.
	// Saving one of the files restyles the running editor; a file that cannot be read keeps the previous look.
	class StyleSheets final : public base::HotReloadable {
		// Later files override earlier ones.
		static constexpr const char* STYLE_FILES[] = {
			"$RGE_DATA/Styles/theme.qss",
			"$RGE_DATA/Styles/workbench.qss",
			"$RGE_DATA/Styles/explorer.qss",
			"$RGE_DATA/Styles/properties.qss",
			"$RGE_DATA/Styles/file_picker.qss"
		};

		QApplication& application_;
		platform::FileSystem& fileSystem_;
		std::vector<std::string> files_;
		std::vector<int64_t> writeTimes_; // what was loaded, per file

		[[nodiscard]] bool apply();
		void rememberWriteTimes();
	public:
		StyleSheets(QApplication& application, platform::FileSystem& fileSystem, base::HotReloadManager& hotReload);
		~StyleSheets() override { this->unregister(); }

		// Loads and applies every style sheet. False if one cannot be read.
		[[nodiscard]] bool load();

		// Applies the sheets again, e.g. after the interface scale changed.
		void reapply() { (void)this->apply(); }

		[[nodiscard]] bool hasSourceChanged() const override;
		void reload() override;
		[[nodiscard]] std::string getName() const override { return "Style sheets"; }
	};
}
