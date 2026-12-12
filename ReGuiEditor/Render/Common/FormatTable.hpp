#pragma once
#include "Format.hpp"

#include <dxgiformat.h>

#include <array>

namespace rend {
	struct FormatTable {
		static constexpr auto ENTRIES = std::to_array<rend::FormatInfo>({
			//                format,                                 dxgiFormat,                           type,                       R,     G,     B,     A,     depth, stencil, sRGB,  channels, bytesPerBlock, blockSize, name
			rend::FormatInfo{ rend::Format::Unknown,                  DXGI_FORMAT_UNKNOWN,                  rend::FormatType::Typeless, false, false, false, false, false, false,   false, 0,        0,             1,         "Unknown"                  },

			rend::FormatInfo{ rend::Format::R8_UNORM,                 DXGI_FORMAT_R8_UNORM,                 rend::FormatType::Unorm,    true,  false, false, false, false, false,   false, 1,        1,             1,         "R8_UNORM"                 },
			rend::FormatInfo{ rend::Format::RG8_UNORM,                DXGI_FORMAT_R8G8_UNORM,               rend::FormatType::Unorm,    true,  true,  false, false, false, false,   false, 2,        2,             1,         "RG8_UNORM"                },
			rend::FormatInfo{ rend::Format::RGBA8_UNORM,              DXGI_FORMAT_R8G8B8A8_UNORM,           rend::FormatType::Unorm,    true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "RGBA8_UNORM"              },
			rend::FormatInfo{ rend::Format::RGBA8_UNORM_SRGB,         DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,      rend::FormatType::Unorm,    true,  true,  true,  true,  false, false,   true,  4,        4,             1,         "RGBA8_UNORM_SRGB"         },
			rend::FormatInfo{ rend::Format::BGRA8_UNORM,              DXGI_FORMAT_B8G8R8A8_UNORM,           rend::FormatType::Unorm,    true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "BGRA8_UNORM"              },
			rend::FormatInfo{ rend::Format::BGRA8_UNORM_SRGB,         DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,      rend::FormatType::Unorm,    true,  true,  true,  true,  false, false,   true,  4,        4,             1,         "BGRA8_UNORM_SRGB"         },

			rend::FormatInfo{ rend::Format::R16_FLOAT,                DXGI_FORMAT_R16_FLOAT,                rend::FormatType::Float,    true,  false, false, false, false, false,   false, 1,        2,             1,         "R16_FLOAT"                },
			rend::FormatInfo{ rend::Format::RG16_FLOAT,               DXGI_FORMAT_R16G16_FLOAT,             rend::FormatType::Float,    true,  true,  false, false, false, false,   false, 2,        4,             1,         "RG16_FLOAT"               },
			rend::FormatInfo{ rend::Format::RGBA16_FLOAT,             DXGI_FORMAT_R16G16B16A16_FLOAT,       rend::FormatType::Float,    true,  true,  true,  true,  false, false,   false, 4,        8,             1,         "RGBA16_FLOAT"             },

			rend::FormatInfo{ rend::Format::R32_FLOAT,                DXGI_FORMAT_R32_FLOAT,                rend::FormatType::Float,    true,  false, false, false, false, false,   false, 1,        4,             1,         "R32_FLOAT"                },
			rend::FormatInfo{ rend::Format::RG32_FLOAT,               DXGI_FORMAT_R32G32_FLOAT,             rend::FormatType::Float,    true,  true,  false, false, false, false,   false, 2,        8,             1,         "RG32_FLOAT"               },
			rend::FormatInfo{ rend::Format::RGB32_FLOAT,              DXGI_FORMAT_R32G32B32_FLOAT,          rend::FormatType::Float,    true,  true,  true,  false, false, false,   false, 3,        12,            1,         "RGB32_FLOAT"              },
			rend::FormatInfo{ rend::Format::RGBA32_FLOAT,             DXGI_FORMAT_R32G32B32A32_FLOAT,       rend::FormatType::Float,    true,  true,  true,  true,  false, false,   false, 4,        16,            1,         "RGBA32_FLOAT"             },

			rend::FormatInfo{ rend::Format::R11G11B10_FLOAT,          DXGI_FORMAT_R11G11B10_FLOAT,          rend::FormatType::Float,    true,  true,  true,  false, false, false,   false, 3,        4,             1,         "R11G11B10_FLOAT"          },
			rend::FormatInfo{ rend::Format::RGB10A2_UNORM,            DXGI_FORMAT_R10G10B10A2_UNORM,        rend::FormatType::Unorm,    true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "RGB10A2_UNORM"            },

			rend::FormatInfo{ rend::Format::D16_UNORM,                DXGI_FORMAT_D16_UNORM,                rend::FormatType::Unorm,    false, false, false, false, true,  false,   false, 1,        2,             1,         "D16_UNORM"                },
			rend::FormatInfo{ rend::Format::D24_UNORM_S8_UINT,        DXGI_FORMAT_D24_UNORM_S8_UINT,        rend::FormatType::Unorm,    false, false, false, false, true,  true,    false, 2,        4,             1,         "D24_UNORM_S8_UINT"        },
			rend::FormatInfo{ rend::Format::D32_FLOAT,                DXGI_FORMAT_D32_FLOAT,                rend::FormatType::Float,    false, false, false, false, true,  false,   false, 1,        4,             1,         "D32_FLOAT"                },
			rend::FormatInfo{ rend::Format::D32_FLOAT_S8X24_UINT,     DXGI_FORMAT_D32_FLOAT_S8X24_UINT,     rend::FormatType::Float,    false, false, false, false, true,  true,    false, 2,        8,             1,         "D32_FLOAT_S8X24_UINT"     },

			rend::FormatInfo{ rend::Format::R16_TYPELESS,             DXGI_FORMAT_R16_TYPELESS,             rend::FormatType::Typeless, true,  false, false, false, false, false,   false, 1,        2,             1,         "R16_TYPELESS"             },
			rend::FormatInfo{ rend::Format::R24G8_TYPELESS,           DXGI_FORMAT_R24G8_TYPELESS,           rend::FormatType::Typeless, true,  true,  false, false, false, false,   false, 2,        4,             1,         "R24G8_TYPELESS"           },
			rend::FormatInfo{ rend::Format::R32_TYPELESS,             DXGI_FORMAT_R32_TYPELESS,             rend::FormatType::Typeless, true,  false, false, false, false, false,   false, 1,        4,             1,         "R32_TYPELESS"             },
			rend::FormatInfo{ rend::Format::R32G8X24_TYPELESS,        DXGI_FORMAT_R32G8X24_TYPELESS,        rend::FormatType::Typeless, true,  true,  false, false, false, false,   false, 2,        8,             1,         "R32G8X24_TYPELESS"        },

			rend::FormatInfo{ rend::Format::R16_UNORM,                DXGI_FORMAT_R16_UNORM,                rend::FormatType::Unorm,    true,  false, false, false, false, false,   false, 1,        2,             1,         "R16_UNORM"                },
			rend::FormatInfo{ rend::Format::R24_UNORM_X8_TYPELESS,    DXGI_FORMAT_R24_UNORM_X8_TYPELESS,    rend::FormatType::Unorm,    true,  false, false, false, false, false,   false, 1,        4,             1,         "R24_UNORM_X8_TYPELESS"    },
			rend::FormatInfo{ rend::Format::R32_FLOAT_X8X24_TYPELESS, DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS, rend::FormatType::Float,    true,  false, false, false, false, false,   false, 1,        8,             1,         "R32_FLOAT_X8X24_TYPELESS" },

			rend::FormatInfo{ rend::Format::BC4_UNORM,                DXGI_FORMAT_BC4_UNORM,                rend::FormatType::Unorm,    true,  false, false, false, false, false,   false, 1,        8,             4,         "BC4_UNORM"                },
			rend::FormatInfo{ rend::Format::BC5_UNORM,                DXGI_FORMAT_BC5_UNORM,                rend::FormatType::Unorm,    true,  true,  false, false, false, false,   false, 2,        16,            4,         "BC5_UNORM"                },
			rend::FormatInfo{ rend::Format::BC7_UNORM,                DXGI_FORMAT_BC7_UNORM,                rend::FormatType::Unorm,    true,  true,  true,  true,  false, false,   false, 4,        16,            4,         "BC7_UNORM"                },
			rend::FormatInfo{ rend::Format::BC7_UNORM_SRGB,           DXGI_FORMAT_BC7_UNORM_SRGB,           rend::FormatType::Unorm,    true,  true,  true,  true,  false, false,   true,  4,        16,            4,         "BC7_UNORM_SRGB"           },

			rend::FormatInfo{ rend::Format::R8_SNORM,                 DXGI_FORMAT_R8_SNORM,                 rend::FormatType::Snorm,    true,  false, false, false, false, false,   false, 1,        1,             1,         "R8_SNORM"                  },
			rend::FormatInfo{ rend::Format::R8_UINT,                  DXGI_FORMAT_R8_UINT,                  rend::FormatType::Uint,     true,  false, false, false, false, false,   false, 1,        1,             1,         "R8_UINT"                   },
			rend::FormatInfo{ rend::Format::R8_SINT,                  DXGI_FORMAT_R8_SINT,                  rend::FormatType::Sint,     true,  false, false, false, false, false,   false, 1,        1,             1,         "R8_SINT"                   },
			rend::FormatInfo{ rend::Format::RG8_SNORM,                DXGI_FORMAT_R8G8_SNORM,               rend::FormatType::Snorm,    true,  true,  false, false, false, false,   false, 2,        2,             1,         "RG8_SNORM"                 },
			rend::FormatInfo{ rend::Format::RG8_UINT,                 DXGI_FORMAT_R8G8_UINT,                rend::FormatType::Uint,     true,  true,  false, false, false, false,   false, 2,        2,             1,         "RG8_UINT"                  },
			rend::FormatInfo{ rend::Format::RG8_SINT,                 DXGI_FORMAT_R8G8_SINT,                rend::FormatType::Sint,     true,  true,  false, false, false, false,   false, 2,        2,             1,         "RG8_SINT"                  },
			rend::FormatInfo{ rend::Format::RGBA8_SNORM,              DXGI_FORMAT_R8G8B8A8_SNORM,           rend::FormatType::Snorm,    true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "RGBA8_SNORM"               },
			rend::FormatInfo{ rend::Format::RGBA8_UINT,               DXGI_FORMAT_R8G8B8A8_UINT,            rend::FormatType::Uint,     true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "RGBA8_UINT"                },
			rend::FormatInfo{ rend::Format::RGBA8_SINT,               DXGI_FORMAT_R8G8B8A8_SINT,            rend::FormatType::Sint,     true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "RGBA8_SINT"                },

			rend::FormatInfo{ rend::Format::R16_SNORM,                DXGI_FORMAT_R16_SNORM,                rend::FormatType::Snorm,    true,  false, false, false, false, false,   false, 1,        2,             1,         "R16_SNORM"                 },
			rend::FormatInfo{ rend::Format::R16_UINT,                 DXGI_FORMAT_R16_UINT,                 rend::FormatType::Uint,     true,  false, false, false, false, false,   false, 1,        2,             1,         "R16_UINT"                  },
			rend::FormatInfo{ rend::Format::R16_SINT,                 DXGI_FORMAT_R16_SINT,                 rend::FormatType::Sint,     true,  false, false, false, false, false,   false, 1,        2,             1,         "R16_SINT"                  },
			rend::FormatInfo{ rend::Format::RG16_UNORM,               DXGI_FORMAT_R16G16_UNORM,             rend::FormatType::Unorm,    true,  true,  false, false, false, false,   false, 2,        4,             1,         "RG16_UNORM"                },
			rend::FormatInfo{ rend::Format::RG16_SNORM,               DXGI_FORMAT_R16G16_SNORM,             rend::FormatType::Snorm,    true,  true,  false, false, false, false,   false, 2,        4,             1,         "RG16_SNORM"                },
			rend::FormatInfo{ rend::Format::RG16_UINT,                DXGI_FORMAT_R16G16_UINT,              rend::FormatType::Uint,     true,  true,  false, false, false, false,   false, 2,        4,             1,         "RG16_UINT"                 },
			rend::FormatInfo{ rend::Format::RG16_SINT,                DXGI_FORMAT_R16G16_SINT,              rend::FormatType::Sint,     true,  true,  false, false, false, false,   false, 2,        4,             1,         "RG16_SINT"                 },
			rend::FormatInfo{ rend::Format::RGBA16_UNORM,             DXGI_FORMAT_R16G16B16A16_UNORM,       rend::FormatType::Unorm,    true,  true,  true,  true,  false, false,   false, 4,        8,             1,         "RGBA16_UNORM"              },
			rend::FormatInfo{ rend::Format::RGBA16_SNORM,             DXGI_FORMAT_R16G16B16A16_SNORM,       rend::FormatType::Snorm,    true,  true,  true,  true,  false, false,   false, 4,        8,             1,         "RGBA16_SNORM"              },
			rend::FormatInfo{ rend::Format::RGBA16_UINT,              DXGI_FORMAT_R16G16B16A16_UINT,        rend::FormatType::Uint,     true,  true,  true,  true,  false, false,   false, 4,        8,             1,         "RGBA16_UINT"               },
			rend::FormatInfo{ rend::Format::RGBA16_SINT,              DXGI_FORMAT_R16G16B16A16_SINT,        rend::FormatType::Sint,     true,  true,  true,  true,  false, false,   false, 4,        8,             1,         "RGBA16_SINT"               },

			rend::FormatInfo{ rend::Format::R32_UINT,                 DXGI_FORMAT_R32_UINT,                 rend::FormatType::Uint,     true,  false, false, false, false, false,   false, 1,        4,             1,         "R32_UINT"                  },
			rend::FormatInfo{ rend::Format::R32_SINT,                 DXGI_FORMAT_R32_SINT,                 rend::FormatType::Sint,     true,  false, false, false, false, false,   false, 1,        4,             1,         "R32_SINT"                  },
			rend::FormatInfo{ rend::Format::RG32_UINT,                DXGI_FORMAT_R32G32_UINT,              rend::FormatType::Uint,     true,  true,  false, false, false, false,   false, 2,        8,             1,         "RG32_UINT"                 },
			rend::FormatInfo{ rend::Format::RG32_SINT,                DXGI_FORMAT_R32G32_SINT,              rend::FormatType::Sint,     true,  true,  false, false, false, false,   false, 2,        8,             1,         "RG32_SINT"                 },
			rend::FormatInfo{ rend::Format::RGB32_UINT,               DXGI_FORMAT_R32G32B32_UINT,           rend::FormatType::Uint,     true,  true,  true,  false, false, false,   false, 3,        12,            1,         "RGB32_UINT"                },
			rend::FormatInfo{ rend::Format::RGB32_SINT,               DXGI_FORMAT_R32G32B32_SINT,           rend::FormatType::Sint,     true,  true,  true,  false, false, false,   false, 3,        12,            1,         "RGB32_SINT"                },
			rend::FormatInfo{ rend::Format::RGBA32_UINT,              DXGI_FORMAT_R32G32B32A32_UINT,        rend::FormatType::Uint,     true,  true,  true,  true,  false, false,   false, 4,        16,            1,         "RGBA32_UINT"               },
			rend::FormatInfo{ rend::Format::RGBA32_SINT,              DXGI_FORMAT_R32G32B32A32_SINT,        rend::FormatType::Sint,     true,  true,  true,  true,  false, false,   false, 4,        16,            1,         "RGBA32_SINT"               },

			rend::FormatInfo{ rend::Format::RGB10A2_UINT,             DXGI_FORMAT_R10G10B10A2_UINT,         rend::FormatType::Uint,     true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "RGB10A2_UINT"              },

			rend::FormatInfo{ rend::Format::RGBA8_TYPELESS,           DXGI_FORMAT_R8G8B8A8_TYPELESS,        rend::FormatType::Typeless, true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "RGBA8_TYPELESS"            },
			rend::FormatInfo{ rend::Format::BGRA8_TYPELESS,           DXGI_FORMAT_B8G8R8A8_TYPELESS,        rend::FormatType::Typeless, true,  true,  true,  true,  false, false,   false, 4,        4,             1,         "BGRA8_TYPELESS"            },
			rend::FormatInfo{ rend::Format::RGBA16_TYPELESS,          DXGI_FORMAT_R16G16B16A16_TYPELESS,    rend::FormatType::Typeless, true,  true,  true,  true,  false, false,   false, 4,        8,             1,         "RGBA16_TYPELESS"           },
			rend::FormatInfo{ rend::Format::RGBA32_TYPELESS,          DXGI_FORMAT_R32G32B32A32_TYPELESS,    rend::FormatType::Typeless, true,  true,  true,  true,  false, false,   false, 4,        16,            1,         "RGBA32_TYPELESS"           },
		});

		[[nodiscard]] static constexpr bool matchesEnum() {
			for (size_t index = 0; index < ENTRIES.size(); ++index) {
				if (static_cast<size_t>(ENTRIES[index].format) != index)
					return false;
			}

			return true;
		}
	};

	static_assert(FormatTable::matchesEnum(), "FormatTable::ENTRIES order must match rend::Format");
}
