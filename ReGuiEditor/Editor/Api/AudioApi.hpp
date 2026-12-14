#pragma once

namespace platform {
	class AudioEngine;
}

namespace scripting {
	class ApiRegistry;
}

namespace editor {
	// The operations on sound, for diagnostics: `audio`.
	void registerAudioApi(scripting::ApiRegistry& api, platform::AudioEngine& audio);
}
