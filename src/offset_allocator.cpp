module loia.mem;

import loia.core;

namespace loia {

namespace {

static_assert(sizeof(unsigned int) == sizeof(u32), "clz/ctz helpers assume 32-bit unsigned int");

constexpr u32 k_mantissa_bits = 3;
constexpr u32 k_mantissa_value = 1u << k_mantissa_bits;
constexpr u32 k_mantissa_mask = k_mantissa_value - 1u;

inline u32 clz32(u32 x) noexcept {
    detail::debug_assert(x != 0u);
    return static_cast<u32>(__builtin_clz(x));
}

inline u32 ctz32(u32 x) noexcept {
    detail::debug_assert(x != 0u);
    return static_cast<u32>(__builtin_ctz(x));
}

// Rounds size up to the smallest representable 8-bit float bin >= size (used by allocate).
u32 uint_to_float_round_up(u32 size) noexcept {
    u32 exp = 0;
    u32 mantissa = 0;

    if (size < k_mantissa_value) {
        mantissa = size;
    } else {
        const u32 leading_zeros = clz32(size);
        const u32 highest_set_bit = 31u - leading_zeros;
        const u32 mantissa_start_bit = highest_set_bit - k_mantissa_bits;
        exp = mantissa_start_bit + 1u;
        mantissa = (size >> mantissa_start_bit) & k_mantissa_mask;

        const u32 low_bits_mask = (1u << mantissa_start_bit) - 1u;
        if ((size & low_bits_mask) != 0u) {
            ++mantissa;
        }
    }

    // Addition (not bitwise OR) propagates mantissa == 8 carry into exp.
    return (exp << k_mantissa_bits) + mantissa;
}

// Rounds size down to the largest representable 8-bit float bin <= size (used on free/insert).
u32 uint_to_float_round_down(u32 size) noexcept {
    u32 exp = 0;
    u32 mantissa = 0;

    if (size < k_mantissa_value) {
        mantissa = size;
    } else {
        const u32 leading_zeros = clz32(size);
        const u32 highest_set_bit = 31u - leading_zeros;
        const u32 mantissa_start_bit = highest_set_bit - k_mantissa_bits;
        exp = mantissa_start_bit + 1u;
        mantissa = (size >> mantissa_start_bit) & k_mantissa_mask;
    }

    return (exp << k_mantissa_bits) | mantissa;
}

u32 float_to_uint(u32 float_value) noexcept {
    const u32 exp = float_value >> k_mantissa_bits;
    const u32 mantissa = float_value & k_mantissa_mask;
    if (exp == 0u) {
        return mantissa;
    }
    // Bins >= 240 (exp >= 30) represent values >= 2^32 and cannot hold any u32 free block.
    if (exp >= 30u) {
        return 0xffffffffu;
    }
    return (mantissa | k_mantissa_value) << (exp - 1u);
}

} // namespace

struct OffsetAllocator::Node {
    u32 data_offset = 0;
    u32 data_size = 0;
    u32 bin_list_prev = k_unused;
    u32 bin_list_next = k_unused;
    u32 neighbor_prev = k_unused;
    u32 neighbor_next = k_unused;
    bool used = false;
};

OffsetAllocator::OffsetAllocator(u32 size, u32 max_allocs) noexcept {
    if (size > k_max_size) {
        size = k_max_size;
    }
    if (max_allocs == k_unused) {
        --max_allocs;
    }
    if (size == 0u || max_allocs == 0u) {
        return;
    }

    nodes_ = loia::alloc_array<Node>(max_allocs);
    if (nodes_ == nullptr) {
        loia::oom_abort();
    }
    free_nodes_ = loia::alloc_array<u32>(max_allocs);
    if (free_nodes_ == nullptr) {
        loia::free_array(nodes_, max_allocs);
        nodes_ = nullptr;
        loia::oom_abort();
    }

    size_ = size;
    max_allocs_ = max_allocs;
    reset();
}

OffsetAllocator::OffsetAllocator(OffsetAllocator &&other) noexcept
    : size_(loia::exchange(other.size_, 0u)), max_allocs_(loia::exchange(other.max_allocs_, 0u)),
      free_storage_(loia::exchange(other.free_storage_, 0u)), used_bins_top_(loia::exchange(other.used_bins_top_, 0u)),
      free_count_(loia::exchange(other.free_count_, 0u)), nodes_(loia::exchange(other.nodes_, nullptr)),
      free_nodes_(loia::exchange(other.free_nodes_, nullptr)) {
    loia::mem_copy(used_bins_, other.used_bins_, sizeof(used_bins_));
    loia::mem_copy(bin_indices_, other.bin_indices_, sizeof(bin_indices_));
    loia::mem_set(other.used_bins_, 0, sizeof(other.used_bins_));
    loia::mem_set(other.bin_indices_, 0, sizeof(other.bin_indices_));
}

OffsetAllocator &OffsetAllocator::operator=(OffsetAllocator &&other) noexcept {
    if (this != loia::addressof(other)) {
        release_storage();
        size_ = loia::exchange(other.size_, 0u);
        max_allocs_ = loia::exchange(other.max_allocs_, 0u);
        free_storage_ = loia::exchange(other.free_storage_, 0u);
        used_bins_top_ = loia::exchange(other.used_bins_top_, 0u);
        free_count_ = loia::exchange(other.free_count_, 0u);
        nodes_ = loia::exchange(other.nodes_, nullptr);
        free_nodes_ = loia::exchange(other.free_nodes_, nullptr);
        loia::mem_copy(used_bins_, other.used_bins_, sizeof(used_bins_));
        loia::mem_copy(bin_indices_, other.bin_indices_, sizeof(bin_indices_));
        loia::mem_set(other.used_bins_, 0, sizeof(other.used_bins_));
        loia::mem_set(other.bin_indices_, 0, sizeof(other.bin_indices_));
    }
    return *this;
}

OffsetAllocator::~OffsetAllocator() noexcept { release_storage(); }

void OffsetAllocator::release_storage() noexcept {
    if (nodes_ != nullptr) {
        loia::free_array(nodes_, max_allocs_);
        nodes_ = nullptr;
    }
    if (free_nodes_ != nullptr) {
        loia::free_array(free_nodes_, max_allocs_);
        free_nodes_ = nullptr;
    }
    size_ = 0u;
    max_allocs_ = 0u;
    free_storage_ = 0u;
    used_bins_top_ = 0u;
    free_count_ = 0u;
}

void OffsetAllocator::reset() noexcept {
    free_storage_ = 0u;
    used_bins_top_ = 0u;
    loia::mem_set(used_bins_, 0, sizeof(used_bins_));
    for (u32 i = 0; i < k_num_leaf_bins; ++i) {
        bin_indices_[i] = k_unused;
    }

    if (nodes_ == nullptr || size_ == 0u || max_allocs_ == 0u) {
        free_count_ = 0u;
        return;
    }

    for (u32 i = 0; i < max_allocs_; ++i) {
        nodes_[i] = Node{};
        free_nodes_[i] = max_allocs_ - 1u - i;
    }
    free_count_ = max_allocs_;

    insert_node_into_bin(size_, 0u);
}

Optional<OffsetAlloc> OffsetAllocator::allocate(u32 size) noexcept {
    if (size == 0u || nodes_ == nullptr || used_bins_top_ == 0u || size > size_) {
        return nullopt;
    }

    const u32 min_bin_index = uint_to_float_round_up(size);
    const u32 min_top_bin_index = min_bin_index >> k_top_bins_index_shift;
    const u32 min_leaf_bin_index = min_bin_index & k_leaf_bins_index_mask;

    u32 top_bin_index = min_top_bin_index;
    u32 leaf_bin_index = k_unused;

    if ((used_bins_top_ & (1u << top_bin_index)) != 0u) {
        const u32 leaf_mask = static_cast<u32>(used_bins_[top_bin_index]) & (~0u << min_leaf_bin_index);
        if (leaf_mask != 0u) {
            leaf_bin_index = ctz32(leaf_mask);
        }
    }

    if (leaf_bin_index == k_unused) {
        if (min_top_bin_index + 1u >= k_num_top_bins) {
            return nullopt;
        }
        const u32 top_mask = used_bins_top_ & (~0u << (min_top_bin_index + 1u));
        if (top_mask == 0u) {
            return nullopt;
        }
        top_bin_index = ctz32(top_mask);
        detail::debug_assert(used_bins_[top_bin_index] != 0u);
        leaf_bin_index = ctz32(static_cast<u32>(used_bins_[top_bin_index]));
    }

    const u32 bin_index = (top_bin_index << k_top_bins_index_shift) | leaf_bin_index;
    const u32 node_index = bin_indices_[bin_index];
    detail::debug_assert(node_index != k_unused);
    Node &node = nodes_[node_index];

    // Pop node_index from head of bin_indices_[bin_index].
    bin_indices_[bin_index] = node.bin_list_next;
    if (node.bin_list_next != k_unused) {
        nodes_[node.bin_list_next].bin_list_prev = k_unused;
    } else {
        used_bins_[top_bin_index] &= static_cast<u8>(~(1u << leaf_bin_index));
        if (used_bins_[top_bin_index] == 0u) {
            used_bins_top_ &= ~(1u << top_bin_index);
        }
    }
    node.bin_list_prev = k_unused;
    node.bin_list_next = k_unused;

    const u32 total_size = node.data_size;
    detail::debug_assert(total_size >= size);
    node.used = true;
    free_storage_ -= total_size;

    // Split off the trailing free remainder only when a free node slot is available;
    // otherwise hand out the whole unsplit block so accounting remains exact.
    const u32 remainder = total_size - size;
    if (remainder > 0u && free_count_ > 0u) {
        node.data_size = size;
        const u32 rem_node_index = insert_node_into_bin(remainder, node.data_offset + size);

        const u32 old_next = node.neighbor_next;
        if (old_next != k_unused) {
            nodes_[old_next].neighbor_prev = rem_node_index;
        }
        nodes_[rem_node_index].neighbor_prev = node_index;
        nodes_[rem_node_index].neighbor_next = old_next;
        node.neighbor_next = rem_node_index;
    }

    return OffsetAlloc{node.data_offset, node_index};
}

void OffsetAllocator::free(OffsetAlloc alloc) noexcept {
    detail::debug_assert(nodes_ != nullptr);
    detail::debug_assert(alloc.metadata_ < max_allocs_);
    if (nodes_ == nullptr || alloc.metadata_ >= max_allocs_) {
        return;
    }

    const u32 node_index = alloc.metadata_;
    Node &node = nodes_[node_index];
    detail::debug_assert(node.used);
    detail::debug_assert(node.data_offset == alloc.offset_);
    if (!node.used || node.data_offset != alloc.offset_) {
        return;
    }

    u32 offset = node.data_offset;
    u32 size = node.data_size;
    u32 prev_neighbor = node.neighbor_prev;
    u32 next_neighbor = node.neighbor_next;

    if (prev_neighbor != k_unused && !nodes_[prev_neighbor].used) {
        Node &prev_node = nodes_[prev_neighbor];
        offset = prev_node.data_offset;
        size += prev_node.data_size;
        const u32 prev_prev = prev_node.neighbor_prev;
        remove_node_from_bin(prev_neighbor);
        prev_neighbor = prev_prev;
    }

    if (next_neighbor != k_unused && !nodes_[next_neighbor].used) {
        Node &next_node = nodes_[next_neighbor];
        size += next_node.data_size;
        const u32 next_next = next_node.neighbor_next;
        remove_node_from_bin(next_neighbor);
        next_neighbor = next_next;
    }

    node.used = false;
    node.neighbor_prev = k_unused;
    node.neighbor_next = k_unused;
    detail::debug_assert(free_count_ < max_allocs_);
    free_nodes_[free_count_++] = node_index;

    const u32 combined_index = insert_node_into_bin(size, offset);
    nodes_[combined_index].neighbor_prev = prev_neighbor;
    nodes_[combined_index].neighbor_next = next_neighbor;
    if (prev_neighbor != k_unused) {
        nodes_[prev_neighbor].neighbor_next = combined_index;
    }
    if (next_neighbor != k_unused) {
        nodes_[next_neighbor].neighbor_prev = combined_index;
    }
}

u32 OffsetAllocator::allocation_size(OffsetAlloc alloc) const noexcept {
    detail::debug_assert(nodes_ != nullptr);
    detail::debug_assert(alloc.metadata_ < max_allocs_);
    if (nodes_ == nullptr || alloc.metadata_ >= max_allocs_) {
        return 0u;
    }
    const Node &node = nodes_[alloc.metadata_];
    detail::debug_assert(node.used);
    detail::debug_assert(node.data_offset == alloc.offset_);
    if (!node.used || node.data_offset != alloc.offset_) {
        return 0u;
    }
    return node.data_size;
}

OffsetAllocReport OffsetAllocator::storage_report() const noexcept {
    OffsetAllocReport report{};
    if (nodes_ == nullptr || free_storage_ == 0u || used_bins_top_ == 0u) {
        return report;
    }
    report.total_free_space = free_storage_;
    const u32 top_bin_index = 31u - clz32(used_bins_top_);
    detail::debug_assert(used_bins_[top_bin_index] != 0u);
    const u32 leaf_bin_index = 31u - clz32(static_cast<u32>(used_bins_[top_bin_index]));
    report.largest_free_region = float_to_uint((top_bin_index << k_top_bins_index_shift) | leaf_bin_index);
    return report;
}

OffsetAllocFullReport OffsetAllocator::storage_report_full() const noexcept {
    OffsetAllocFullReport report{};
    for (u32 i = 0; i < k_num_leaf_bins; ++i) {
        u32 count = 0u;
        if (nodes_ != nullptr) {
            u32 node_index = bin_indices_[i];
            while (node_index != k_unused) {
                ++count;
                node_index = nodes_[node_index].bin_list_next;
            }
        }
        report.free_regions[i] = {float_to_uint(i), count};
    }
    return report;
}

u32 OffsetAllocator::insert_node_into_bin(u32 size, u32 data_offset) noexcept {
    const u32 bin_index = uint_to_float_round_down(size);
    const u32 top_bin_index = bin_index >> k_top_bins_index_shift;
    const u32 leaf_bin_index = bin_index & k_leaf_bins_index_mask;

    if (bin_indices_[bin_index] == k_unused) {
        used_bins_[top_bin_index] |= static_cast<u8>(1u << leaf_bin_index);
        used_bins_top_ |= (1u << top_bin_index);
    }

    const u32 top_node_index = bin_indices_[bin_index];
    detail::debug_assert(free_count_ > 0u);
    const u32 node_index = free_nodes_[--free_count_];

    nodes_[node_index] = Node{
        .data_offset = data_offset,
        .data_size = size,
        .bin_list_prev = k_unused,
        .bin_list_next = top_node_index,
        .neighbor_prev = k_unused,
        .neighbor_next = k_unused,
        .used = false,
    };
    if (top_node_index != k_unused) {
        nodes_[top_node_index].bin_list_prev = node_index;
    }
    bin_indices_[bin_index] = node_index;
    free_storage_ += size;
    return node_index;
}

void OffsetAllocator::remove_node_from_bin(u32 node_index) noexcept {
    Node &node = nodes_[node_index];
    if (node.bin_list_prev != k_unused) {
        nodes_[node.bin_list_prev].bin_list_next = node.bin_list_next;
        if (node.bin_list_next != k_unused) {
            nodes_[node.bin_list_next].bin_list_prev = node.bin_list_prev;
        }
    } else {
        const u32 bin_index = uint_to_float_round_down(node.data_size);
        const u32 top_bin_index = bin_index >> k_top_bins_index_shift;
        const u32 leaf_bin_index = bin_index & k_leaf_bins_index_mask;

        bin_indices_[bin_index] = node.bin_list_next;
        if (node.bin_list_next != k_unused) {
            nodes_[node.bin_list_next].bin_list_prev = k_unused;
        } else {
            used_bins_[top_bin_index] &= static_cast<u8>(~(1u << leaf_bin_index));
            if (used_bins_[top_bin_index] == 0u) {
                used_bins_top_ &= ~(1u << top_bin_index);
            }
        }
    }

    node.bin_list_prev = k_unused;
    node.bin_list_next = k_unused;
    node.neighbor_prev = k_unused;
    node.neighbor_next = k_unused;
    free_storage_ -= node.data_size;
    detail::debug_assert(free_count_ < max_allocs_);
    free_nodes_[free_count_++] = node_index;
}

} // namespace loia
