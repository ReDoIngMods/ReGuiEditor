#pragma once
#include "../IRefCounted.hpp"

#include <format>
#include <string>
#include <typeinfo>

namespace rend {
	class Renderer;
	class ResourceManager;

	class Resource : public rend::IRefCounted {
		friend class rend::ResourceManager;

		rend::ResourceManager* owner_ = nullptr;
		const char* typeName_ = nullptr;
		std::string debugName_;
	public:
		~Resource();

		[[nodiscard]] rend::Renderer& getRenderer() const;

		void updateTypeName() {
			this->typeName_ = typeid(*this).name();
		}

		template<typename... Arguments>
		void setDebugName(const std::string& format, Arguments&&... arguments) {
			this->debugName_ = std::vformat(format, std::make_format_args(arguments...));
		}

		[[nodiscard]] const char* getTypeName() const noexcept {
			if (!this->typeName_)
				const_cast<rend::Resource*>(this)->updateTypeName();

			return this->typeName_;
		}

		[[nodiscard]] const char* getDebugName() const noexcept {
			return this->debugName_.empty() ? this->getTypeName() : this->debugName_.c_str();
		}
	};
}
