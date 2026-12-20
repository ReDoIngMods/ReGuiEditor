#pragma once

namespace base {
	class ICache;
}

namespace gamegui {
	class GameGui;
}

namespace platform {
	class FileSystem;
}

namespace scripting {
	class ApiRegistry;
}

namespace editor {
	struct VideoApiDeps {
		platform::FileSystem& fileSystem;
		base::ICache& cache;
		gamegui::GameGui& gameGui;
	};

	// The operations on the video converter: `video.probe`, `video.convert`, `video.status` and `video.cancel`; and `video.warmTexture`, which makes playing a video smooth.
	void registerVideoApi(scripting::ApiRegistry& api, const VideoApiDeps& deps);
}
