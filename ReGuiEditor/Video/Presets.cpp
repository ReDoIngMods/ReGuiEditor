#include "VideoTypes.hpp"

video::ConvertSettings video::getPreset(const std::string& name) {
	ConvertSettings settings;
	if (name == "small") {
		settings.maxHeight = 480;
		settings.fps = 24.0;
		settings.targetSsim = 0.94;
		settings.mergeSsim = 0.995;
		settings.maxHoldTicks = 3;
	} else if (name == "high") {
		settings.maxHeight = 1080;
		settings.fps = 30.0;
		settings.targetSsim = 0.985;
		settings.mergeSsim = 0.999;
		settings.holdSsim = 0.9998;
	}

	return settings;
}
