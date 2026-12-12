#pragma once
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <MyGui/MyGUI_ILogListener.h>
#include <MyGui/MyGUI_LogLevel.h>

#include <ctime>
#include <filesystem>
#include <string>

namespace gamegui {
	class LogListener final : public MyGUI::ILogListener {
	public:
		void log(const std::string& section, MyGUI::LogLevel level, const struct tm*, const std::string& message, const char* file, int line) override {
			if (level == MyGUI::LogLevel::Info)
				return;

			// The game's own resource files define a few names twice. MyGUI keeps the first one, so this is noise, not a fault.
			if (level == MyGUI::LogLevel::Warning && message.starts_with("duplicate resource name"))
				return;

			const std::string fileName = std::filesystem::path(file).filename().string();
			if (level == MyGUI::LogLevel::Warning)
				LOG_WARNING(CATEGORY_GUI, "{} | {}:{} {}", section, fileName, line, message);
			else
				LOG_ERROR(CATEGORY_GUI, "{} | {}:{} {}", section, fileName, line, message);
		}
	};
}
