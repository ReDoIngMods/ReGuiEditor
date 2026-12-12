#pragma once

namespace rend {
	class D3D11Device;
}

namespace ui {
	struct ProcessStats {
		float cpuMegabytes = 0.0f;
		float gpuMegabytes = 0.0f;
		float gpuBudgetMegabytes = 0.0f;
	};

	// Private memory of this process and the video memory in use on the adapter.
	[[nodiscard]] ProcessStats readProcessStats(const rend::D3D11Device& device);
}
