#include "Format.hpp"
#include "FormatTable.hpp"

const rend::FormatInfo& rend::getFormatInfo(rend::Format format) {
	const size_t index = static_cast<size_t>(format);
	return index < rend::FormatTable::ENTRIES.size() ? rend::FormatTable::ENTRIES[index] : rend::FormatTable::ENTRIES[0];
}

rend::Format rend::getDepthViewFormat(rend::Format format) {
	switch (format) {
	case rend::Format::R16_TYPELESS:      return rend::Format::D16_UNORM;
	case rend::Format::R24G8_TYPELESS:    return rend::Format::D24_UNORM_S8_UINT;
	case rend::Format::R32_TYPELESS:      return rend::Format::D32_FLOAT;
	case rend::Format::R32G8X24_TYPELESS: return rend::Format::D32_FLOAT_S8X24_UINT;
	case rend::Format::D16_UNORM:
	case rend::Format::D24_UNORM_S8_UINT:
	case rend::Format::D32_FLOAT:
	case rend::Format::D32_FLOAT_S8X24_UINT:
		return format;
	default: return rend::Format::Unknown;
	}
}

rend::Format rend::getFormatFromDXGIFormat(DXGI_FORMAT dxgiFormat) {
	for (const auto& formatInfo : rend::FormatTable::ENTRIES) {
		if (formatInfo.dxgiFormat == dxgiFormat)
			return formatInfo.format;
	}

	return rend::Format::Unknown;
}