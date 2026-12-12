#include "BitStream.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

void base::BitWriter::writeBits(uint64_t value, uint32_t count) {
	while (count > 0) {
		if (this->bitOffset_ == 0)
			this->data_.push_back(0);

		const uint32_t space = 8 - this->bitOffset_;
		const uint32_t taken = std::min(space, count);
		const uint64_t mask = (uint64_t{ 1 } << taken) - 1;

		this->data_.back() |= static_cast<uint8_t>((value & mask) << this->bitOffset_);

		value >>= taken;
		count -= taken;
		this->bitOffset_ = (this->bitOffset_ + taken) & 7;
	}
}

void base::BitWriter::writeVarUInt(uint64_t value) {
	while (value >= 0x80) {
		this->writeBits((value & 0x7F) | 0x80, 8);
		value >>= 7;
	}

	this->writeBits(value, 8);
}

void base::BitWriter::alignToByte() {
	this->bitOffset_ = 0;
}

void base::BitWriter::writeBytes(const void* bytes, size_t size) {
	this->alignToByte();

	const uint8_t* begin = static_cast<const uint8_t*>(bytes);
	this->data_.insert(this->data_.end(), begin, begin + size);
}

uint64_t base::BitReader::readBits(uint32_t count) {
	if (this->failed_ || count > 64 || count > this->remainingBits()) {
		this->failed_ = true;
		return 0;
	}

	uint64_t value = 0;
	uint32_t written = 0;
	while (written < count) {
		const uint32_t offset = static_cast<uint32_t>(this->bitPosition_ & 7);
		const uint32_t taken = std::min(8 - offset, count - written);
		const uint64_t mask = (uint64_t{ 1 } << taken) - 1;

		const uint64_t bits = (this->data_[this->bitPosition_ >> 3] >> offset) & mask;
		value |= bits << written;

		written += taken;
		this->bitPosition_ += taken;
	}

	return value;
}

uint64_t base::BitReader::readVarUInt() {
	uint64_t value = 0;
	for (uint32_t index = 0; index < MAX_VAR_UINT_BYTES; ++index) {
		const uint64_t byte = this->readBits(8);
		if (this->failed_)
			return 0;

		value |= (byte & 0x7F) << (7 * index);
		if ((byte & 0x80) == 0)
			return value;
	}

	this->failed_ = true;
	return 0;
}

void base::BitReader::alignToByte() {
	this->bitPosition_ = (this->bitPosition_ + 7) & ~size_t{ 7 };
}

bool base::BitReader::readBytes(void* destination, size_t size) {
	this->alignToByte();

	if (this->failed_ || this->remainingBytes() < size) {
		this->failed_ = true;
		return false;
	}

	if (size > 0)
		std::memcpy(destination, this->data_.data() + (this->bitPosition_ >> 3), size);

	this->bitPosition_ += size * 8;
	return true;
}
