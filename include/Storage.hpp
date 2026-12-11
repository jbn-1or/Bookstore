#pragma once

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

const int MAX_ENTRIES_PER_BLOCK = 500;
const int MAX_INDEX_LEN = 65;

template<class Entry>
class BlockListManager {
    struct Block {
        int next = -1;
        int size = 0;
        Entry entries[MAX_ENTRIES_PER_BLOCK] = {};
    };

    struct Boundary {
        int offset;
        Entry last;
    };

    static constexpr int header_size = 4 * sizeof(int);
    std::fstream file;
    int first = header_size;
    // Only the last key of each nonempty block is needed to locate its records.
    std::vector<Boundary> blocks;
    std::unordered_map<int, int> predecessor;
    std::vector<int> empty_blocks;

    typename std::vector<Boundary>::iterator locate(const Entry& entry) {
        return std::lower_bound(blocks.begin(), blocks.end(), entry,
            [](const Boundary& block, const Entry& value) { return block.last < value; });
    }

    void read_block(int offset, Block& block) {
        file.seekg(offset);
        file.read(reinterpret_cast<char*>(&block), sizeof(block));
        if (block.size < 0 || block.size > MAX_ENTRIES_PER_BLOCK) {
            throw std::runtime_error("Invalid block size");
        }
    }

    void write_block(int offset, const Block& block) {
        file.seekp(offset);
        file.write(reinterpret_cast<const char*>(&block), sizeof(block));
    }

public:
    BlockListManager(const std::string& filename, int index_length, int block_capacity,
                     bool scan_unsorted = false) {
        if (!std::ifstream(filename).good()) {
            std::ofstream create(filename, std::ios::binary);
            create.exceptions(std::ios::failbit | std::ios::badbit);
            const int header[] = {index_length, block_capacity, static_cast<int>(sizeof(Block)), first};
            const Block empty{};
            create.write(reinterpret_cast<const char*>(header), sizeof(header));
            create.write(reinterpret_cast<const char*>(&empty), sizeof(empty));
            create.close();
        }

        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.open(filename, std::ios::in | std::ios::out | std::ios::binary | std::ios::ate);
        const std::streamoff length = file.tellg();
        file.seekg(0);
        int header[4];
        file.read(reinterpret_cast<char*>(header), sizeof(header));
        if (header[0] != index_length || header[1] != MAX_ENTRIES_PER_BLOCK
                || header[1] != block_capacity || header[2] != sizeof(Block)) {
            throw std::runtime_error("Unsupported block format: " + filename);
        }
        first = header[3];
        const auto block_size = static_cast<std::streamoff>(sizeof(Block));
        auto remaining = (length - header_size) / block_size;
        bool ordered = true;
        int previous = -1;
        Block block{};
        for (int offset = first; offset != -1; offset = block.next) {
            if (offset < header_size || offset > length - block_size
                    || (offset - header_size) % block_size || remaining-- <= 0) {
                throw std::runtime_error("Invalid block offset: " + filename);
            }
            read_block(offset, block);
            predecessor.emplace(offset, previous);
            previous = offset;
            if (block.size > 0) {
                if (!scan_unsorted && ordered) {
                    ordered = (blocks.empty() || blocks.back().last < block.entries[0])
                        && std::adjacent_find(block.entries, block.entries + block.size,
                            [](const Entry& a, const Entry& b) { return !(a < b); }) == block.entries + block.size;
                }
                blocks.push_back({offset, block.entries[block.size - 1]});
            } else if (offset != first) {
                empty_blocks.push_back(offset);
            }
        }
        if (first == -1) throw std::runtime_error("Missing first block: " + filename);

        if (!ordered) {
            const auto temporary = filename + ".repair.data";
            std::remove(temporary.c_str());
            {
                BlockListManager<Entry> repaired(temporary, index_length, block_capacity, true);
                forEachEntry([&](const Entry& entry) {
                    if (!repaired.insertEntry(entry)) throw std::runtime_error("Duplicate key in " + filename);
                });
                std::swap(first, repaired.first);
                blocks.swap(repaired.blocks);
                predecessor.swap(repaired.predecessor);
                empty_blocks.swap(repaired.empty_blocks);
            }
            file.close();
            if (std::rename(temporary.c_str(), filename.c_str()) != 0) {
                throw std::runtime_error("Unable to repair " + filename);
            }
            file.open(filename, std::ios::in | std::ios::out | std::ios::binary);
        }
    }

    bool insertEntry(const Entry& entry) {
        Block current{};
        if (blocks.empty()) {
            read_block(first, current);
            current.entries[0] = entry;
            current.size = 1;
            write_block(first, current);
            blocks.push_back({first, entry});
            return true;
        }

        auto block = locate(entry);
        if (block == blocks.end()) --block;
        read_block(block->offset, current);
        const auto end = current.entries + current.size;
        const auto position = std::lower_bound(current.entries, end, entry);
        if (position != end && *position == entry) return false;

        if (current.size < MAX_ENTRIES_PER_BLOCK) {
            std::move_backward(position, end, end + 1);
            *position = entry;
            ++current.size;
            block->last = current.entries[current.size - 1];
            write_block(block->offset, current);
            return true;
        }

        Entry sorted[MAX_ENTRIES_PER_BLOCK + 1];
        auto inserted = std::copy(current.entries, position, sorted);
        *inserted++ = entry;
        std::copy(position, end, inserted);

        Block next{};
        const int total = current.size + 1;
        current.size = total / 2;
        next.size = total - current.size;
        std::copy_n(sorted, current.size, current.entries);
        std::copy_n(sorted + current.size, next.size, next.entries);

        int new_offset;
        if (empty_blocks.empty()) {
            file.seekp(0, std::ios::end);
            const std::streamoff end_offset = file.tellp();
            if (end_offset > std::numeric_limits<int>::max()) {
                throw std::runtime_error("Block storage limit exceeded");
            }
            new_offset = static_cast<int>(end_offset);
        } else {
            // Detach the empty slot before linking it at the split's sorted position.
            new_offset = empty_blocks.back();
            empty_blocks.pop_back();
            const int previous = predecessor.at(new_offset);
            int successor;
            file.seekg(new_offset);
            file.read(reinterpret_cast<char*>(&successor), sizeof(successor));
            if (previous == block->offset) {
                current.next = successor;
            } else {
                file.seekp(previous);
                file.write(reinterpret_cast<const char*>(&successor), sizeof(successor));
            }
            if (successor != -1) predecessor[successor] = previous;
        }
        next.next = current.next;
        predecessor[new_offset] = block->offset;
        if (next.next != -1) predecessor[next.next] = new_offset;
        current.next = new_offset;
        write_block(new_offset, next);
        write_block(block->offset, current);
        block->last = current.entries[current.size - 1];
        blocks.insert(block + 1, {current.next, next.entries[next.size - 1]});
        return true;
    }

    bool replaceEntry(const Entry& entry) {
        auto block = locate(entry);
        if (block == blocks.end()) return false;
        Block current{};
        read_block(block->offset, current);
        const auto end = current.entries + current.size;
        const auto position = std::lower_bound(current.entries, end, entry);
        if (position == end || !(*position == entry)) return false;
        *position = entry;
        if (position + 1 == end) block->last = entry;
        write_block(block->offset, current);
        return true;
    }

    void deleteEntry(const Entry& entry) {
        auto block = locate(entry);
        if (block == blocks.end()) return;
        Block current{};
        read_block(block->offset, current);
        const auto end = current.entries + current.size;
        const auto position = std::lower_bound(current.entries, end, entry);
        if (position == end || !(*position == entry)) return;
        std::move(position + 1, end, position);
        *(end - 1) = Entry{};
        --current.size;
        write_block(block->offset, current);
        if (current.size == 0) {
            if (block->offset != first) empty_blocks.push_back(block->offset);
            blocks.erase(block);
        } else block->last = current.entries[current.size - 1];
    }

    bool findEntry(const std::string& index, std::vector<Entry>& result) {
        auto block = std::lower_bound(blocks.begin(), blocks.end(), index,
            [](const Boundary& value, const std::string& key) { return value.last.get_index() < key; });
        const auto old_size = result.size();
        Block current{};
        for (; block != blocks.end(); ++block) {
            read_block(block->offset, current);
            if (index < current.entries[0].get_index()) break;
            const auto end = current.entries + current.size;
            auto match = std::lower_bound(current.entries, end, index,
                [](const Entry& value, const std::string& key) { return value.get_index() < key; });
            for (; match != end && match->get_index() == index; ++match) result.push_back(*match);
            if (match != end) break;
        }
        return result.size() != old_size;
    }

    template<class Visitor>
    bool forEachEntry(Visitor visit) {
        Block current{};
        for (const auto& block : blocks) {
            read_block(block.offset, current);
            for (int i = 0; i < current.size; ++i) visit(current.entries[i]);
        }
        return !blocks.empty();
    }

    bool printAllEntries() {
        return forEachEntry([](const Entry& entry) { std::cout << entry; });
    }
};
