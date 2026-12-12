#pragma once
#include <MyGui/MyGUI_IDataStream.h>
#include <MyGui/MyGUI_Types.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace gamegui {
	class MemoryDataStream final : public MyGUI::IDataStream {
		std::vector<uint8_t> data_;
		size_t position_ = 0;
	public:
		explicit MemoryDataStream(std::vector<uint8_t> data) : data_(std::move(data)) {}

		bool eof() override { return this->position_ >= this->data_.size(); }
		size_t size() override { return this->data_.size(); }

		void readline(std::string& source, MyGUI::Char delimiter = '\n') override {
			source.clear();
			while (this->position_ < this->data_.size()) {
				const char character = static_cast<char>(this->data_[this->position_++]);
				if (character == delimiter)
					break;

				source += character;
			}
		}

		size_t read(void* buffer, size_t count) override {
			const size_t toRead = std::min(count, this->data_.size() - this->position_);
			if (toRead > 0)
				std::memcpy(buffer, this->data_.data() + this->position_, toRead);

			this->position_ += toRead;
			return toRead;
		}
	};
}
