#include "BankWriter.hpp"

#include "BankFormat.hpp"
#include "FsbEncoder.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <set>

namespace {
	using video::BankGuid;

	// ---- RIFF tree ------------------------------------------------------------------------------------------

	using FourCC = std::array<char, 4>;

	FourCC fourCC(std::string_view text) {
		FourCC id = { ' ', ' ', ' ', ' ' };
		for (size_t index = 0; index < 4 && index < text.size(); ++index)
			id[index] = text[index];

		return id;
	}

	struct Chunk {
		FourCC id{};
		bool isList = false;
		FourCC type{}; // The list type of a LIST (or RIFF) chunk.
		std::vector<uint8_t> data; // The payload of a leaf chunk.
		std::vector<Chunk> kids;
	};

	uint32_t readU32(const uint8_t* bytes) {
		uint32_t value;
		std::memcpy(&value, bytes, 4);
		return value;
	}

	uint16_t readU16(const uint8_t* bytes) {
		uint16_t value;
		std::memcpy(&value, bytes, 2);
		return value;
	}

	void putU16(std::vector<uint8_t>& out, uint32_t value) {
		out.push_back(static_cast<uint8_t>(value));
		out.push_back(static_cast<uint8_t>(value >> 8));
	}

	void putU32(std::vector<uint8_t>& out, uint32_t value) {
		for (int shift = 0; shift < 32; shift += 8)
			out.push_back(static_cast<uint8_t>(value >> shift));
	}

	bool parseChildren(const std::vector<uint8_t>& file, size_t begin, size_t end, Chunk& parent) {
		size_t offset = begin;
		while (offset + 8 <= end) {
			Chunk chunk;
			std::memcpy(chunk.id.data(), file.data() + offset, 4);
			const size_t size = readU32(file.data() + offset + 4);
			if (offset + 8 + size > end)
				return false;

			if (std::string_view(chunk.id.data(), 4) == "LIST") {
				if (size < 4)
					return false;

				chunk.isList = true;
				std::memcpy(chunk.type.data(), file.data() + offset + 8, 4);
				if (!parseChildren(file, offset + 12, offset + 8 + size, chunk))
					return false;
			} else {
				chunk.data.assign(file.begin() + static_cast<std::ptrdiff_t>(offset) + 8, file.begin() + static_cast<std::ptrdiff_t>(offset + 8 + size));
			}

			parent.kids.push_back(std::move(chunk));
			offset += 8 + size + (size & 1);
		}

		return true;
	}

	bool parseBank(const std::vector<uint8_t>& file, Chunk& root) {
		if (file.size() < 12 || std::memcmp(file.data(), "RIFF", 4) != 0 || std::memcmp(file.data() + 8, "FEV ", 4) != 0)
			return false;

		const size_t size = readU32(file.data() + 4);
		if (8 + size != file.size())
			return false;

		root.id = fourCC("RIFF");
		root.isList = true;
		root.type = fourCC("FEV ");
		return parseChildren(file, 12, file.size(), root);
	}

	void serialize(const Chunk& chunk, std::vector<uint8_t>& out) {
		std::vector<uint8_t> body;
		if (chunk.isList) {
			body.insert(body.end(), chunk.type.begin(), chunk.type.end());
			for (const Chunk& kid : chunk.kids)
				serialize(kid, body);
		} else {
			body = chunk.data;
		}

		out.insert(out.end(), chunk.id.begin(), chunk.id.end());
		putU32(out, static_cast<uint32_t>(body.size()));
		out.insert(out.end(), body.begin(), body.end());
		if (body.size() & 1)
			out.push_back(0);
	}

	// A path like "PROJ/TLNS/TMLN[0]/TLNB": each step names the id of a leaf chunk or the type of a list.
	Chunk* find(Chunk& root, std::string_view path) {
		Chunk* node = &root;
		while (!path.empty()) {
			const size_t slash = path.find('/');
			std::string_view step = path.substr(0, slash);
			path = slash == std::string_view::npos ? std::string_view() : path.substr(slash + 1);

			size_t index = 0;
			if (const size_t bracket = step.find('['); bracket != std::string_view::npos) {
				index = static_cast<size_t>(std::stoul(std::string(step.substr(bracket + 1))));
				step = step.substr(0, bracket);
			}

			const FourCC want = fourCC(step);
			Chunk* found = nullptr;
			size_t seen = 0;
			for (Chunk& kid : node->kids) {
				if ((kid.isList ? kid.type : kid.id) == want && seen++ == index) {
					found = &kid;
					break;
				}
			}

			if (!found)
				return nullptr;

			node = found;
		}

		return node;
	}

	// ---- The string table (STDT): a trie of paths -> GUIDs ---------------------------------------------------

	struct Entry {
		std::string path;
		BankGuid guid;
	};

	struct Reader {
		const std::vector<uint8_t>& bytes;
		size_t offset = 0;
		bool ok = true;

		uint32_t u16() {
			if (offset + 2 > bytes.size()) { ok = false; return 0; }
			const uint32_t value = readU16(bytes.data() + offset);
			offset += 2;
			return value;
		}

		uint32_t u32() {
			if (offset + 4 > bytes.size()) { ok = false; return 0; }
			const uint32_t value = readU32(bytes.data() + offset);
			offset += 4;
			return value;
		}

		uint32_t varint() {
			uint32_t value = u16();
			if (value & 0x8000)
				value = (value & 0x7fff) | (u16() << 15);

			return value;
		}

		// An array of equally long elements, each preceded by its size unless the low bit of the count says they share one.
		std::vector<const uint8_t*> sizedArray(size_t elementLength) {
			std::vector<const uint8_t*> elements;
			const uint32_t countAndFlag = varint();
			const uint32_t count = countAndFlag >> 1;
			const bool shared = (countAndFlag & 1) != 0;
			uint32_t sharedSize = 0;
			for (uint32_t index = 0; index < count && ok; ++index) {
				uint32_t size;
				if (shared) {
					if (index == 0)
						sharedSize = u16();

					size = sharedSize;
				} else {
					size = u16();
				}

				if (!ok || offset + std::max<size_t>(size, elementLength) > bytes.size()) { ok = false; break; }
				elements.push_back(bytes.data() + offset);
				offset += size;
			}

			return elements;
		}
	};

	uint32_t u24(const uint8_t* bytes, size_t index) {
		return bytes[3 * index] | (bytes[3 * index + 1] << 8) | (bytes[3 * index + 2] << 16);
	}

	bool decodeStrings(const std::vector<uint8_t>& body, std::vector<Entry>& entries) {
		Reader reader{ body };
		(void)reader.u32(); // Version
		const std::vector<const uint8_t*> nodes = reader.sizedArray(8);
		const std::vector<const uint8_t*> guids = reader.sizedArray(16);

		const uint32_t charCount = reader.varint();
		if (!reader.ok || reader.offset + charCount > body.size())
			return false;

		const char* chars = reinterpret_cast<const char*>(body.data() + reader.offset);
		reader.offset += charCount;

		const uint32_t leafCount = reader.varint();
		if (!reader.ok || reader.offset + 3ull * leafCount > body.size())
			return false;

		const uint8_t* leaves = body.data() + reader.offset;
		reader.offset += 3ull * leafCount;

		const uint32_t parentCount = reader.varint();
		if (!reader.ok || reader.offset + 3ull * parentCount > body.size())
			return false;

		const uint8_t* parents = body.data() + reader.offset;

		const auto label = [&](size_t node) -> std::string {
			const uint32_t start = readU32(nodes[node]) & 0xffffff;
			if (start == 0xffffff || start >= charCount)
				return {};

			return std::string(chars + start);
		};

		entries.clear();
		for (size_t index = 0; index < guids.size() && index < leafCount; ++index) {
			std::vector<std::string> parts;
			size_t node = u24(leaves, index);
			while (node != 0) {
				if (node >= nodes.size() || node >= parentCount)
					return false;

				parts.push_back(label(node));
				node = u24(parents, node);
			}

			Entry entry;
			for (auto part = parts.rbegin(); part != parts.rend(); ++part)
				entry.path += *part;

			std::memcpy(entry.guid.data(), guids[index], 16);
			entries.push_back(std::move(entry));
		}

		return reader.ok;
	}

	struct Node {
		uint8_t character = 0;
		std::string label;
		std::vector<Node*> kids;
		int guid = -1;
		uint32_t index = 0;
		uint32_t first = 0;
		Node* parent = nullptr;
	};

	struct Item {
		std::string lower;
		std::string original;
		int guid;
	};

	// FMOD orders GUIDs by their fields (a Windows GUID: u32, u16, u16, then 8 bytes), not bytewise.
	struct GuidLess {
		bool operator()(const BankGuid& left, const BankGuid& right) const {
			const uint32_t leftData1 = readU32(left.data());
			const uint32_t rightData1 = readU32(right.data());
			if (leftData1 != rightData1)
				return leftData1 < rightData1;

			const uint32_t leftData2 = readU16(left.data() + 4);
			const uint32_t rightData2 = readU16(right.data() + 4);
			if (leftData2 != rightData2)
				return leftData2 < rightData2;

			const uint32_t leftData3 = readU16(left.data() + 6);
			const uint32_t rightData3 = readU16(right.data() + 6);
			if (leftData3 != rightData3)
				return leftData3 < rightData3;

			return std::memcmp(left.data() + 8, right.data() + 8, 8) < 0;
		}
	};

	class TrieBuilder {
		std::vector<std::unique_ptr<Node>> pool_;
		std::vector<Node*> nodes_;
		std::string chars_;
		std::map<const Node*, uint32_t> labelOffsets_;

		Node* make(uint8_t character, std::string label) {
			pool_.push_back(std::make_unique<Node>());
			pool_.back()->character = character;
			pool_.back()->label = std::move(label);
			return pool_.back().get();
		}

		std::vector<Node*> makeGroup(const std::vector<Item>& items, size_t depth) {
			std::vector<Node*> kids;
			for (const Item& item : items) {
				if (item.lower.size() == depth) {
					Node* node = make(0, {});
					node->guid = item.guid;
					kids.push_back(node);
				}
			}

			std::vector<char> order;
			std::map<char, std::vector<const Item*>> byCharacter;
			for (const Item& item : items) {
				if (item.lower.size() > depth) {
					if (!byCharacter.contains(item.lower[depth]))
						order.push_back(item.lower[depth]);

					byCharacter[item.lower[depth]].push_back(&item);
				}
			}

			// Groups come in the order of the smallest original character at this depth.
			const auto smallest = [&](char character) -> unsigned char {
				unsigned char best = 255;
				for (const Item* item : byCharacter[character])
					best = std::min(best, static_cast<unsigned char>(item->original[depth]));

				return best;
			};
			std::ranges::stable_sort(order, [&](char left, char right) -> bool { return smallest(left) < smallest(right); });

			for (const char character : order) {
				const std::vector<const Item*>& group = byCharacter[character];
				if (group.size() == 1) {
					Node* node = make(static_cast<uint8_t>(character), group[0]->original.substr(depth));
					node->guid = group[0]->guid;
					kids.push_back(node);
					continue;
				}

				size_t common = depth;
				while (true) {
					bool same = true;
					for (const Item* item : group) {
						if (item->lower.size() <= common || item->lower[common] != group[0]->lower[common]) {
							same = false;
							break;
						}
					}

					if (!same)
						break;

					++common;
				}

				Node* node = make(static_cast<uint8_t>(character), group[0]->original.substr(depth, common - depth));
				std::vector<Item> subItems;
				for (const Item* item : group)
					subItems.push_back(*item);

				node->kids = makeGroup(subItems, common);
				kids.push_back(node);
			}

			return kids;
		}

		void layoutLabel(const Node* node) {
			if (!node->label.empty()) {
				labelOffsets_[node] = static_cast<uint32_t>(chars_.size());
				chars_ += node->label;
				chars_.push_back('\0');
			} else {
				labelOffsets_[node] = 0xffffff;
			}
		}

		void layout(Node* node) {
			if (node->kids.empty())
				return;

			node->first = static_cast<uint32_t>(nodes_.size());
			for (Node* kid : node->kids) {
				kid->index = static_cast<uint32_t>(nodes_.size());
				kid->parent = node;
				nodes_.push_back(kid);
			}

			for (Node* kid : node->kids) {
				layoutLabel(kid);
				layout(kid);
			}
		}

		static void putVarint(std::vector<uint8_t>& out, uint32_t value) {
			if (value < 0x8000) {
				putU16(out, value);
			} else {
				putU16(out, (value & 0x7fff) | 0x8000);
				putU16(out, value >> 15);
			}
		}

		static void putU24(std::vector<uint8_t>& out, uint32_t value) {
			out.push_back(static_cast<uint8_t>(value));
			out.push_back(static_cast<uint8_t>(value >> 8));
			out.push_back(static_cast<uint8_t>(value >> 16));
		}
	public:
		std::vector<uint8_t> build(const std::vector<Entry>& entries) {
			std::set<BankGuid, GuidLess> guidSet;
			for (const Entry& entry : entries)
				guidSet.insert(entry.guid);

			const std::vector<BankGuid> guids(guidSet.begin(), guidSet.end());
			std::map<BankGuid, int, GuidLess> guidIndex;
			for (size_t index = 0; index < guids.size(); ++index)
				guidIndex[guids[index]] = static_cast<int>(index);

			std::vector<Item> items;
			for (const Entry& entry : entries) {
				std::string lower = entry.path;
				for (char& character : lower) {
					if (character >= 'A' && character <= 'Z')
						character = static_cast<char>(character - 'A' + 'a');
				}

				items.push_back({ std::move(lower), entry.path, guidIndex[entry.guid] });
			}

			std::ranges::stable_sort(items, [](const Item& left, const Item& right) -> bool { return left.original < right.original; });

			Node* root = make(0, {});
			root->kids = makeGroup(items, 0);
			nodes_.push_back(root);
			layout(root);

			std::vector<uint32_t> leafOf(guids.size(), 0);
			std::vector<uint8_t> nodeBytes;
			for (const Node* node : nodes_) {
				const uint32_t start = node == root ? 0xffffff : labelOffsets_[node];
				uint32_t second;
				if (!node->kids.empty()) {
					second = (static_cast<uint32_t>(node->kids.size()) << 24) | node->first;
				} else {
					second = static_cast<uint32_t>(node->guid);
					leafOf[static_cast<size_t>(node->guid)] = node->index;
				}

				putU32(nodeBytes, (static_cast<uint32_t>(node->character) << 24) | start);
				putU32(nodeBytes, second);
			}

			std::vector<uint8_t> body;
			putU32(body, 1);
			putVarint(body, static_cast<uint32_t>(nodes_.size()) * 2 + 1);
			putU16(body, 8);
			body.insert(body.end(), nodeBytes.begin(), nodeBytes.end());

			putVarint(body, static_cast<uint32_t>(guids.size()) * 2 + 1);
			putU16(body, 16);
			for (const BankGuid& guid : guids)
				body.insert(body.end(), guid.begin(), guid.end());

			putVarint(body, static_cast<uint32_t>(chars_.size()));
			body.insert(body.end(), chars_.begin(), chars_.end());

			putVarint(body, static_cast<uint32_t>(guids.size()));
			for (const uint32_t leaf : leafOf)
				putU24(body, leaf);

			putVarint(body, static_cast<uint32_t>(nodes_.size()));
			putU24(body, 0xffffff);
			for (size_t index = 1; index < nodes_.size(); ++index)
				putU24(body, nodes_[index]->parent->index);

			return body;
		}
	};

	BankGuid xorGuid(const BankGuid& guid) {
		BankGuid result;
		for (size_t index = 0; index < 16; ++index)
			result[index] = guid[index] ^ video::bank::STRINGS_BANK_XOR[index];

		return result;
	}

	bool isZero(const BankGuid& guid) {
		return std::ranges::all_of(guid, [](uint8_t byte) -> bool { return byte == 0; });
	}
}

std::string video::BankWriter::sanitizeName(std::string_view name) {
	std::string result;
	bool pendingSeparator = false;
	for (const char raw : name) {
		const char character = (raw >= 'A' && raw <= 'Z') ? static_cast<char>(raw - 'A' + 'a') : raw;
		if ((character >= 'a' && character <= 'z') || (character >= '0' && character <= '9')) {
			if (pendingSeparator && !result.empty())
				result.push_back('_');

			pendingSeparator = false;
			result.push_back(character);
		} else if (character == '_') {
			pendingSeparator = true;
		} else {
			pendingSeparator = true;
		}
	}

	return result;
}

video::BankGuid video::BankWriter::randomGuid() {
	static std::mutex mutex;
	static std::mt19937_64 engine{ std::random_device{}() };

	BankGuid guid;
	{
		std::lock_guard lock(mutex);
		for (size_t offset = 0; offset < 16; offset += 8) {
			const uint64_t value = engine();
			std::memcpy(guid.data() + offset, &value, 8);
		}
	}

	guid[7] = static_cast<uint8_t>((guid[7] & 0x0f) | 0x40); // Version 4
	guid[8] = static_cast<uint8_t>((guid[8] & 0x3f) | 0x80);
	return guid;
}

std::string video::BankWriter::guidToString(const BankGuid& guid) {
	return std::format("{{{:08x}-{:04x}-{:04x}-{:02x}{:02x}-{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}}}", readU32(guid.data()), readU16(guid.data() + 4), readU16(guid.data() + 6), guid[8], guid[9], guid[10], guid[11], guid[12], guid[13], guid[14], guid[15]);
}

bool video::BankWriter::write(const BankSpec& spec, std::vector<uint8_t>& bank, std::vector<uint8_t>& strings, std::string& error, BankResult* result) {
	namespace format = video::bank;

	if (!format::BANK_WRITER_ENABLED) {
		error = "The bank writer is turned off";
		return false;
	}

	if (spec.channels < 1 || spec.channels > 2 || spec.pcm.empty() || spec.pcm.size() % static_cast<size_t>(spec.channels) != 0) {
		error = "Invalid audio";
		return false;
	}

	const std::string bankName = sanitizeName(spec.bankName).substr(0, 40);
	const std::string eventName = sanitizeName(spec.eventName).substr(0, 40);
	if (bankName.empty() || eventName.empty()) {
		error = "The bank and event names need at least one letter or digit";
		return false;
	}

	const BankGuid bankGuid = isZero(spec.bankGuid) ? randomGuid() : spec.bankGuid;
	const BankGuid eventGuid = isZero(spec.eventGuid) ? randomGuid() : spec.eventGuid;
	const std::string eventPath = std::format("event:/regui/{}/{}", bankName, eventName);

	Chunk tree;
	Chunk stringsTree;
	if (!parseBank(spec.templateBank, tree) || !parseBank(spec.templateStrings, stringsTree)) {
		error = "The bank template is damaged";
		return false;
	}

	Chunk* project = find(tree, "PROJ");
	Chunk* stringsProject = find(stringsTree, "PROJ");
	Chunk* stringTable = stringsProject ? find(*stringsProject, "STDT") : nullptr;
	Chunk* bankInfo = project ? find(*project, "BNKI") : nullptr;
	Chunk* stringsInfo = stringsProject ? find(*stringsProject, "BNKI") : nullptr;
	Chunk* events = project ? find(*project, "EVTS") : nullptr;
	Chunk* hash = project ? find(*project, "HASH") : nullptr;
	Chunk* timeline = project ? find(*project, "TLNS/TMLN[0]/TLNB") : nullptr;
	Chunk* soundHeader = project ? find(*project, "SNDH") : nullptr;
	if (!project || !stringTable || !bankInfo || !stringsInfo || !events || !hash || !timeline || !soundHeader || bankInfo->data.size() < 16 || stringsInfo->data.size() < 16) {
		error = "The bank template does not have the expected chunks";
		return false;
	}

	std::vector<Entry> entries;
	if (!decodeStrings(stringTable->data, entries)) {
		error = "The string table of the bank template could not be read";
		return false;
	}

	const auto templateEvent = std::ranges::find_if(entries, [](const Entry& entry) -> bool { return entry.path == format::TEMPLATE_EVENT_PATH; });
	if (templateEvent == entries.end()) {
		error = "The bank template has no event to rewrite";
		return false;
	}

	const BankGuid templateEventGuid = templateEvent->guid;

	// The bank's identity.
	std::ranges::copy(bankGuid, bankInfo->data.begin());

	// The event: its GUID, and the events stay ordered by GUID.
	std::vector<Chunk> others;
	std::vector<Chunk> eventLists;
	for (Chunk& kid : events->kids) {
		if (kid.isList && std::string_view(kid.type.data(), 4) == "EVNT") {
			Chunk* eventBody = find(kid, "EVTB");
			if (eventBody && eventBody->data.size() >= 16 && std::memcmp(eventBody->data.data(), templateEventGuid.data(), 16) == 0)
				std::ranges::copy(eventGuid, eventBody->data.begin());

			eventLists.push_back(std::move(kid));
		} else {
			others.push_back(std::move(kid));
		}
	}

	std::ranges::stable_sort(eventLists, [](const Chunk& left, const Chunk& right) -> bool {
		const Chunk* leftBody = find(const_cast<Chunk&>(left), "EVTB");
		const Chunk* rightBody = find(const_cast<Chunk&>(right), "EVTB");
		if (!leftBody || !rightBody || leftBody->data.size() < 16 || rightBody->data.size() < 16)
			return false;

		return std::memcmp(leftBody->data.data(), rightBody->data.data(), 16) < 0;
	});
	events->kids = std::move(others);
	for (Chunk& list : eventLists)
		events->kids.push_back(std::move(list));

	// The hash table of event GUIDs.
	if (hash->data.size() < 4) {
		error = "The bank template has a damaged hash table";
		return false;
	}

	const size_t hashCount = readU16(hash->data.data()) >> 1;
	if (hash->data.size() < 4 + hashCount * format::HASH_ENTRY_SIZE) {
		error = "The bank template has a damaged hash table";
		return false;
	}

	std::vector<std::array<uint8_t, format::HASH_ENTRY_SIZE>> hashEntries(hashCount);
	for (size_t index = 0; index < hashCount; ++index) {
		std::memcpy(hashEntries[index].data(), hash->data.data() + 4 + index * format::HASH_ENTRY_SIZE, format::HASH_ENTRY_SIZE);
		if (std::memcmp(hashEntries[index].data(), templateEventGuid.data(), 16) == 0)
			std::ranges::copy(eventGuid, hashEntries[index].begin());
	}

	std::ranges::stable_sort(hashEntries, [](const auto& left, const auto& right) -> bool { return std::memcmp(left.data(), right.data(), 16) < 0; });
	hash->data.resize(4);
	for (const auto& entry : hashEntries)
		hash->data.insert(hash->data.end(), entry.begin(), entry.end());

	// The length of the event.
	const size_t frames = spec.pcm.size() / static_cast<size_t>(spec.channels);
	const uint32_t length = static_cast<uint32_t>(std::llround(static_cast<double>(frames) * format::TIMELINE_UNITS_PER_SECOND / spec.sampleRate));
	if (timeline->data.size() < format::TIMELINE_LENGTH_OFFSET + 4) {
		error = "The bank template has a damaged timeline";
		return false;
	}

	std::memcpy(timeline->data.data() + format::TIMELINE_LENGTH_OFFSET, &length, 4);

	// The sound: an FSB5 at the end of the file, on a 32 byte boundary.
	const std::optional<video::FsbCodec> codec = video::FsbEncoder::parseCodec(spec.codec);
	if (!codec) {
		error = "Unknown audio codec '" + spec.codec + "'";
		return false;
	}

	video::FsbInput input;
	input.pcm = spec.pcm.data();
	input.frames = frames;
	input.channels = spec.channels;
	input.sampleRate = spec.sampleRate;
	input.name = format::SAMPLE_NAME;
	input.codec = *codec;

	std::vector<uint8_t> fsb;
	if (!video::FsbEncoder::encode(input, fsb, error))
		return false;

	Chunk sound;
	for (auto it = tree.kids.begin(); it != tree.kids.end();) {
		if (!it->isList && std::string_view(it->id.data(), 4) == "SND ") {
			sound = std::move(*it);
			it = tree.kids.erase(it);
		} else {
			++it;
		}
	}

	sound.id = fourCC("SND ");
	soundHeader = find(*find(tree, "PROJ"), "SNDH"); // The erase above moved the chunks.

	const auto writeSoundHeader = [&](uint32_t offset) -> void {
		soundHeader->data.clear();
		putU16(soundHeader->data, 3);
		putU16(soundHeader->data, 8);
		putU32(soundHeader->data, offset);
		putU32(soundHeader->data, static_cast<uint32_t>(fsb.size()));
	};

	writeSoundHeader(0);
	std::vector<uint8_t> before;
	serialize(tree, before);
	const size_t dataOffset = before.size() + 8;
	const size_t padding = (format::SOUND_ALIGNMENT - dataOffset % format::SOUND_ALIGNMENT) % format::SOUND_ALIGNMENT;
	writeSoundHeader(static_cast<uint32_t>(dataOffset + padding));

	sound.data.assign(padding, 0);
	sound.data.insert(sound.data.end(), fsb.begin(), fsb.end());
	tree.kids.push_back(std::move(sound));

	std::vector<uint8_t> newBank;
	serialize(tree, newBank);

	// The strings bank: its own GUID, and the paths of this bank and event.
	std::ranges::copy(xorGuid(bankGuid), stringsInfo->data.begin());

	const std::string templateBankPath = std::string("bank:/") + format::TEMPLATE_BANK_NAME;
	std::vector<Entry> newEntries;
	for (const Entry& entry : entries) {
		if (entry.path == templateBankPath)
			newEntries.push_back({ "bank:/" + bankName, bankGuid });
		else if (entry.path == templateBankPath + ".strings")
			newEntries.push_back({ "bank:/" + bankName + ".strings", xorGuid(bankGuid) });
		else if (entry.path == format::TEMPLATE_EVENT_PATH)
			newEntries.push_back({ eventPath, eventGuid });
		else
			newEntries.push_back(entry);
	}

	TrieBuilder builder;
	stringTable->data = builder.build(newEntries);

	std::vector<uint8_t> newStrings;
	serialize(stringsTree, newStrings);

	bank = std::move(newBank);
	strings = std::move(newStrings);
	if (result) {
		result->eventPath = eventPath;
		result->bankName = bankName;
		result->eventName = eventName;
		result->bankGuid = bankGuid;
		result->eventGuid = eventGuid;
	}

	return true;
}
