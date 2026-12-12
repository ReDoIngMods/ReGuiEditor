#pragma once
#include <cstdint>

namespace rend {
	class IRefCounted {
	protected:
		IRefCounted() = default;
		virtual ~IRefCounted() = default;
	public:
		IRefCounted(IRefCounted&) = delete;
		IRefCounted(IRefCounted&&) = delete;
		IRefCounted& operator=(IRefCounted&) = delete;
		IRefCounted& operator=(IRefCounted&&) = delete;

		virtual uint32_t AddRef() noexcept = 0;
		virtual uint32_t Release() = 0;
		[[nodiscard]] virtual uint32_t GetRefCount() const noexcept = 0;
	};
}
