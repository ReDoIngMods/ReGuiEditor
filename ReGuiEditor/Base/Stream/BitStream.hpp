#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <vector>

namespace base {
	// LSB-first. Byte-oriented writes pad to a byte boundary first, so blobs stay memcpy-able.
	class BitWriter {
		std::vector<uint8_t> data_;
		uint32_t bitOffset_ = 0; // used bits of the last byte, 0 when the stream is byte aligned
	public:
		// count is at most 64; value bits above count are ignored.
		void writeBits(uint64_t value, uint32_t count);
		void writeBool(bool value) { this->writeBits(value ? 1 : 0, 1); }

		// 7 bits per byte, low bits first; small numbers take one byte.
		void writeVarUInt(uint64_t value);

		void alignToByte();
		void writeBytes(const void* bytes, size_t size);

		template <typename T>
		void write(const T& value) {
			static_assert(std::is_trivially_copyable_v<T>);
			this->writeBytes(&value, sizeof(T));
		}

		[[nodiscard]] const std::vector<uint8_t>& getData() const { return this->data_; }
		[[nodiscard]] std::vector<uint8_t> finish() { return std::move(this->data_); }
	};

	// Failure is sticky: after a bad read every later read fails too, so callers can check once at the end.
	class BitReader {
		static constexpr uint32_t MAX_VAR_UINT_BYTES = 10;

		std::span<const uint8_t> data_;
		size_t bitPosition_ = 0;
		bool failed_ = false;
	public:
		BitReader() = default;
		explicit BitReader(std::span<const uint8_t> data) : data_(data) {}

		[[nodiscard]] uint64_t readBits(uint32_t count);
		[[nodiscard]] bool readBool() { return this->readBits(1) != 0; }
		[[nodiscard]] uint64_t readVarUInt();

		void alignToByte();
		[[nodiscard]] bool readBytes(void* destination, size_t size);

		template <typename T>
		[[nodiscard]] bool read(T& value) {
			static_assert(std::is_trivially_copyable_v<T>);
			return this->readBytes(&value, sizeof(T));
		}

		void fail() { this->failed_ = true; }
		[[nodiscard]] bool hasFailed() const { return this->failed_; }
		[[nodiscard]] size_t remainingBits() const { return this->data_.size() * 8 - this->bitPosition_; }
		[[nodiscard]] size_t remainingBytes() const { return this->remainingBits() / 8; }
	};
}
