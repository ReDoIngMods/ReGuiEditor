#include "ProcessStats.hpp"

#include <Render/D3D11Device.hpp>

#include <Windows.h>
#include <Psapi.h>
#include <dxgi1_4.h>
#pragma comment(lib, "psapi.lib")

ui::ProcessStats ui::readProcessStats(const rend::D3D11Device& device) {
	constexpr float BYTES_TO_MEGABYTES = 1.0f / (1024.0f * 1024.0f);

	ProcessStats stats;

	PROCESS_MEMORY_COUNTERS_EX2 counters{};
	if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters)))
		stats.cpuMegabytes = static_cast<float>(counters.PrivateUsage) * BYTES_TO_MEGABYTES;

	DXGI_QUERY_VIDEO_MEMORY_INFO videoMemory{};
	if (SUCCEEDED(device.getAdapter3()->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &videoMemory))) {
		stats.gpuMegabytes = static_cast<float>(videoMemory.CurrentUsage) * BYTES_TO_MEGABYTES;
		stats.gpuBudgetMegabytes = static_cast<float>(videoMemory.Budget) * BYTES_TO_MEGABYTES;
	}

	return stats;
}
