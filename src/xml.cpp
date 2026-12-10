// Port of pugixml 1.15 into idiomatic zero-STL C++23 module loia.xml.
//
// Copyright (c) 2006-2025 Arseny Kapoulkine
//
// Permission is hereby granted, free of charge, to any person
// obtaining a copy of this software and associated documentation
// files (the "Software"), to deal in the Software without
// restriction, including without limitation the rights to use,
// copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the
// Software is furnished to do so, subject to the following
// conditions:
//
// The above copyright notice and this permission notice shall be
// included in all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
// EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
// OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
// NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
// HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
// WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
// FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
// OTHER DEALINGS IN THE SOFTWARE.
//
// Based on pugixml 1.15 (https://pugixml.org/), which is based on
// pugxml (Copyright (C) 2003, Kristen Wegner).

module loia.xml;

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;

namespace loia {

namespace detail {

struct XmlAllocator;
struct XmlMemoryPage;

inline constexpr uptr kXmlMemoryBlockAlignment = sizeof(void *);

// Extra metadata bits in node/attribute header
inline constexpr uptr kXmlPageContentsSharedMask = 64;
inline constexpr uptr kXmlPageNameAllocatedMask = 32;
inline constexpr uptr kXmlPageValueAllocatedMask = 16;
inline constexpr uptr kXmlPageTypeMask = 15;

inline constexpr uptr kXmlPageNameAllocatedOrSharedMask = kXmlPageNameAllocatedMask | kXmlPageContentsSharedMask;
inline constexpr uptr kXmlPageValueAllocatedOrSharedMask = kXmlPageValueAllocatedMask | kXmlPageContentsSharedMask;

inline uptr make_header(void *object, XmlMemoryPage *page, uptr flags) noexcept {
    const uptr offset = static_cast<uptr>(reinterpret_cast<char *>(object) - reinterpret_cast<char *>(page));
    return (offset << 8) | flags;
}

inline XmlMemoryPage *get_page_from_header(const uptr &header) noexcept {
    const void *p = reinterpret_cast<const char *>(&header) - (header >> 8);
    return static_cast<XmlMemoryPage *>(const_cast<void *>(p));
}

struct XmlMemoryPage {
    static XmlMemoryPage *construct(void *memory, usize alloc_size) noexcept {
        auto *result = static_cast<XmlMemoryPage *>(memory);
        result->allocator = nullptr;
        result->prev = nullptr;
        result->next = nullptr;
        result->busy_size = 0;
        result->freed_size = 0;
        result->alloc_size = alloc_size;
        return result;
    }

    XmlAllocator *allocator;
    XmlMemoryPage *prev;
    XmlMemoryPage *next;
    usize busy_size;
    usize freed_size;
    usize alloc_size;
};

inline constexpr usize kXmlMemoryPageSize = 32768 - sizeof(XmlMemoryPage);

struct XmlMemoryStringHeader {
    u16 page_offset; // offset from page data in kXmlMemoryBlockAlignment units
    u16 full_size;   // 0 if string occupies whole page
};

struct XmlAllocator {
    explicit XmlAllocator(XmlMemoryPage *root) noexcept : root_(root), busy_size_(root->busy_size) {}

    XmlMemoryPage *allocate_page(usize data_size) noexcept {
        const usize size = sizeof(XmlMemoryPage) + data_size;
        void *memory = alloc_bytes(size, default_align);
        if (!memory) return nullptr;

        XmlMemoryPage *page = XmlMemoryPage::construct(memory, size);
        debug_assert(this == root_->allocator);
        page->allocator = this;
        return page;
    }

    static void deallocate_page(XmlMemoryPage *page) noexcept { free_bytes(page, page->alloc_size, default_align); }

    [[gnu::noinline]] void *allocate_memory_oob(usize size, XmlMemoryPage *&out_page) noexcept {
        constexpr usize large_allocation_threshold = kXmlMemoryPageSize / 4;

        XmlMemoryPage *page = allocate_page(size <= large_allocation_threshold ? kXmlMemoryPageSize : size);
        out_page = page;
        if (!page) return nullptr;

        if (size <= large_allocation_threshold) {
            root_->busy_size = busy_size_;

            page->prev = root_;
            root_->next = page;
            root_ = page;

            busy_size_ = size;
        } else {
            debug_assert(root_->prev != nullptr);

            page->prev = root_->prev;
            page->next = root_;

            root_->prev->next = page;
            root_->prev = page;

            page->busy_size = size;
        }

        return reinterpret_cast<char *>(page) + sizeof(XmlMemoryPage);
    }

    void *allocate_memory(usize size, XmlMemoryPage *&out_page) noexcept {
        if (busy_size_ + size > kXmlMemoryPageSize) [[unlikely]] {
            return allocate_memory_oob(size, out_page);
        }

        void *buf = reinterpret_cast<char *>(root_) + sizeof(XmlMemoryPage) + busy_size_;
        busy_size_ += size;
        out_page = root_;
        return buf;
    }

    void *allocate_object(usize size, XmlMemoryPage *&out_page) noexcept { return allocate_memory(size, out_page); }

    void deallocate_memory(void *ptr, usize size, XmlMemoryPage *page) noexcept {
        if (page == root_) page->busy_size = busy_size_;

        debug_assert(ptr >= reinterpret_cast<char *>(page) + sizeof(XmlMemoryPage) &&
                     ptr < reinterpret_cast<char *>(page) + sizeof(XmlMemoryPage) + page->busy_size);
        (void) ptr;

        page->freed_size += size;
        debug_assert(page->freed_size <= page->busy_size);

        if (page->freed_size == page->busy_size) {
            if (page->next == nullptr) {
                debug_assert(root_ == page);
                page->busy_size = 0;
                page->freed_size = 0;
                busy_size_ = 0;
            } else {
                debug_assert(root_ != page);
                debug_assert(page->prev != nullptr);

                page->prev->next = page->next;
                page->next->prev = page->prev;

                deallocate_page(page);
            }
        }
    }

    char *allocate_string(usize length) noexcept {
        constexpr usize max_encoded_offset = (usize{1} << 16) * kXmlMemoryBlockAlignment;
        static_assert(kXmlMemoryPageSize <= max_encoded_offset);

        const usize size = sizeof(XmlMemoryStringHeader) + length;
        const usize full_size = (size + (kXmlMemoryBlockAlignment - 1)) & ~(kXmlMemoryBlockAlignment - 1);

        XmlMemoryPage *page = nullptr;
        auto *header = static_cast<XmlMemoryStringHeader *>(allocate_memory(full_size, page));
        if (!header) return nullptr;

        const isize page_offset =
            reinterpret_cast<char *>(header) - reinterpret_cast<char *>(page) - static_cast<isize>(sizeof(XmlMemoryPage));
        debug_assert(page_offset >= 0 && static_cast<usize>(page_offset) % kXmlMemoryBlockAlignment == 0 &&
                     static_cast<usize>(page_offset) < max_encoded_offset);

        header->page_offset = static_cast<u16>(static_cast<usize>(page_offset) / kXmlMemoryBlockAlignment);
        debug_assert(full_size % kXmlMemoryBlockAlignment == 0);
        debug_assert(full_size < max_encoded_offset || (page->busy_size == full_size && page_offset == 0));
        header->full_size = static_cast<u16>(full_size < max_encoded_offset ? full_size / kXmlMemoryBlockAlignment : 0);

        return static_cast<char *>(static_cast<void *>(header + 1));
    }

    void deallocate_string(char *string) noexcept {
        auto *header = static_cast<XmlMemoryStringHeader *>(static_cast<void *>(string)) - 1;
        debug_assert(header != nullptr);

        const usize page_offset = sizeof(XmlMemoryPage) + static_cast<usize>(header->page_offset) * kXmlMemoryBlockAlignment;
        auto *page = static_cast<XmlMemoryPage *>(static_cast<void *>(reinterpret_cast<char *>(header) - page_offset));

        const usize full_size = header->full_size == 0 ? page->busy_size : static_cast<usize>(header->full_size) * kXmlMemoryBlockAlignment;
        deallocate_memory(header, full_size, page);
    }

    XmlMemoryPage *root_;
    usize busy_size_;
};

struct XmlAttributeStruct {
    explicit XmlAttributeStruct(XmlMemoryPage *page) noexcept
        : header(make_header(this, page, 0)), name(nullptr), value(nullptr), prev_attribute_c(nullptr), next_attribute(nullptr) {}

    uptr header;
    char *name;
    char *value;
    XmlAttributeStruct *prev_attribute_c;
    XmlAttributeStruct *next_attribute;
};

struct XmlNodeStruct {
    XmlNodeStruct(XmlMemoryPage *page, XmlNodeType type) noexcept
        : header(make_header(this, page, static_cast<uptr>(type))), name(nullptr), value(nullptr), parent(nullptr), first_child(nullptr),
          prev_sibling_c(nullptr), next_sibling(nullptr), first_attribute(nullptr) {}

    uptr header;
    char *name;
    char *value;
    XmlNodeStruct *parent;
    XmlNodeStruct *first_child;
    XmlNodeStruct *prev_sibling_c;
    XmlNodeStruct *next_sibling;
    XmlAttributeStruct *first_attribute;
};

struct XmlExtraBuffer {
    char *buffer;
    usize alloc_size;
    XmlExtraBuffer *next;
};

struct XmlDocumentStruct : public XmlNodeStruct, public XmlAllocator {
    explicit XmlDocumentStruct(XmlMemoryPage *page) noexcept
        : XmlNodeStruct(page, XmlNodeType::Document), XmlAllocator(page), buffer(nullptr), extra_buffers(nullptr) {}

    const char *buffer;
    XmlExtraBuffer *extra_buffers;
};

static_assert(sizeof(XmlMemoryPage) + sizeof(XmlDocumentStruct) <= 192, "XmlDocument inline sentinel buffer is too small");

} // namespace detail

namespace {

using detail::XmlAllocator;
using detail::XmlAttributeStruct;
using detail::XmlDocumentStruct;
using detail::XmlExtraBuffer;
using detail::XmlMemoryPage;
using detail::XmlNodeStruct;

inline XmlMemoryPage *get_page(const XmlNodeStruct *n) noexcept { return detail::get_page_from_header(n->header); }

inline XmlMemoryPage *get_page(const XmlAttributeStruct *a) noexcept { return detail::get_page_from_header(a->header); }

inline XmlNodeType node_type_of(const XmlNodeStruct *n) noexcept { return static_cast<XmlNodeType>(n->header & detail::kXmlPageTypeMask); }

template <class Object>
inline XmlAllocator &get_allocator(const Object *object) noexcept {
    detail::debug_assert(object != nullptr);
    return *get_page(object)->allocator;
}

template <class Object>
inline XmlDocumentStruct &get_document(const Object *object) noexcept {
    detail::debug_assert(object != nullptr);
    return *static_cast<XmlDocumentStruct *>(get_page(object)->allocator);
}

// String helpers
inline usize strlength(const char *s) noexcept {
    detail::debug_assert(s != nullptr);
    return __builtin_strlen(s);
}

inline bool strview_equal(StrView sv, const char *dst) noexcept {
    detail::debug_assert(dst != nullptr);
    const char *src = sv.data();
    usize srclen = sv.size();
    while (srclen && *dst && *src == *dst) {
        --srclen;
        ++dst;
        ++src;
    }
    return srclen == 0 && *dst == 0;
}

inline bool strequalrange(const char *lhs, const char *rhs, usize count) noexcept {
    for (usize i = 0; i < count; ++i) {
        if (lhs[i] != rhs[i]) return false;
    }
    return lhs[count] == 0;
}

// Low-level DOM operations
inline XmlAttributeStruct *allocate_attribute(XmlAllocator &alloc) noexcept {
    XmlMemoryPage *page = nullptr;
    void *memory = alloc.allocate_object(sizeof(XmlAttributeStruct), page);
    if (!memory) return nullptr;
    return loia::construct_at(static_cast<XmlAttributeStruct *>(memory), page);
}

inline XmlNodeStruct *allocate_node(XmlAllocator &alloc, XmlNodeType type) noexcept {
    XmlMemoryPage *page = nullptr;
    void *memory = alloc.allocate_object(sizeof(XmlNodeStruct), page);
    if (!memory) return nullptr;
    return loia::construct_at(static_cast<XmlNodeStruct *>(memory), page, type);
}

inline void destroy_attribute(XmlAttributeStruct *a, XmlAllocator &alloc) noexcept {
    if (a->header & detail::kXmlPageNameAllocatedMask) alloc.deallocate_string(a->name);
    if (a->header & detail::kXmlPageValueAllocatedMask) alloc.deallocate_string(a->value);
    alloc.deallocate_memory(a, sizeof(XmlAttributeStruct), get_page(a));
}

inline void destroy_node(XmlNodeStruct *n, XmlAllocator &alloc) noexcept {
    if (n->header & detail::kXmlPageNameAllocatedMask) alloc.deallocate_string(n->name);
    if (n->header & detail::kXmlPageValueAllocatedMask) alloc.deallocate_string(n->value);

    for (XmlAttributeStruct *attr = n->first_attribute; attr;) {
        XmlAttributeStruct *next = attr->next_attribute;
        destroy_attribute(attr, alloc);
        attr = next;
    }

    for (XmlNodeStruct *child = n->first_child; child;) {
        XmlNodeStruct *next = child->next_sibling;
        destroy_node(child, alloc);
        child = next;
    }

    alloc.deallocate_memory(n, sizeof(XmlNodeStruct), get_page(n));
}

inline void append_node(XmlNodeStruct *child, XmlNodeStruct *node) noexcept {
    child->parent = node;
    XmlNodeStruct *head = node->first_child;
    if (head) {
        XmlNodeStruct *tail = head->prev_sibling_c;
        tail->next_sibling = child;
        child->prev_sibling_c = tail;
        head->prev_sibling_c = child;
    } else {
        node->first_child = child;
        child->prev_sibling_c = child;
    }
}

inline void prepend_node(XmlNodeStruct *child, XmlNodeStruct *node) noexcept {
    child->parent = node;
    XmlNodeStruct *head = node->first_child;
    if (head) {
        child->prev_sibling_c = head->prev_sibling_c;
        head->prev_sibling_c = child;
    } else {
        child->prev_sibling_c = child;
    }
    child->next_sibling = head;
    node->first_child = child;
}

inline void insert_node_after(XmlNodeStruct *child, XmlNodeStruct *node) noexcept {
    XmlNodeStruct *parent = node->parent;
    child->parent = parent;
    XmlNodeStruct *next = node->next_sibling;
    if (next)
        next->prev_sibling_c = child;
    else
        parent->first_child->prev_sibling_c = child;

    child->next_sibling = next;
    child->prev_sibling_c = node;
    node->next_sibling = child;
}

inline void insert_node_before(XmlNodeStruct *child, XmlNodeStruct *node) noexcept {
    XmlNodeStruct *parent = node->parent;
    child->parent = parent;
    XmlNodeStruct *prev = node->prev_sibling_c;
    if (prev->next_sibling)
        prev->next_sibling = child;
    else
        parent->first_child = child;

    child->prev_sibling_c = prev;
    child->next_sibling = node;
    node->prev_sibling_c = child;
}

inline void remove_node(XmlNodeStruct *node) noexcept {
    XmlNodeStruct *parent = node->parent;
    XmlNodeStruct *next = node->next_sibling;
    XmlNodeStruct *prev = node->prev_sibling_c;

    if (next)
        next->prev_sibling_c = prev;
    else
        parent->first_child->prev_sibling_c = prev;

    if (prev->next_sibling)
        prev->next_sibling = next;
    else
        parent->first_child = next;

    node->parent = nullptr;
    node->prev_sibling_c = nullptr;
    node->next_sibling = nullptr;
}

inline void append_attribute(XmlAttributeStruct *attr, XmlNodeStruct *node) noexcept {
    XmlAttributeStruct *head = node->first_attribute;
    if (head) {
        XmlAttributeStruct *tail = head->prev_attribute_c;
        tail->next_attribute = attr;
        attr->prev_attribute_c = tail;
        head->prev_attribute_c = attr;
    } else {
        node->first_attribute = attr;
        attr->prev_attribute_c = attr;
    }
}

inline void prepend_attribute(XmlAttributeStruct *attr, XmlNodeStruct *node) noexcept {
    XmlAttributeStruct *head = node->first_attribute;
    if (head) {
        attr->prev_attribute_c = head->prev_attribute_c;
        head->prev_attribute_c = attr;
    } else {
        attr->prev_attribute_c = attr;
    }
    attr->next_attribute = head;
    node->first_attribute = attr;
}

inline void insert_attribute_after(XmlAttributeStruct *attr, XmlAttributeStruct *place, XmlNodeStruct *node) noexcept {
    XmlAttributeStruct *next = place->next_attribute;
    if (next)
        next->prev_attribute_c = attr;
    else
        node->first_attribute->prev_attribute_c = attr;

    attr->next_attribute = next;
    attr->prev_attribute_c = place;
    place->next_attribute = attr;
}

inline void insert_attribute_before(XmlAttributeStruct *attr, XmlAttributeStruct *place, XmlNodeStruct *node) noexcept {
    XmlAttributeStruct *prev = place->prev_attribute_c;
    if (prev->next_attribute)
        prev->next_attribute = attr;
    else
        node->first_attribute = attr;

    attr->prev_attribute_c = prev;
    attr->next_attribute = place;
    place->prev_attribute_c = attr;
}

inline void remove_attribute(XmlAttributeStruct *attr, XmlNodeStruct *node) noexcept {
    XmlAttributeStruct *next = attr->next_attribute;
    XmlAttributeStruct *prev = attr->prev_attribute_c;

    if (next)
        next->prev_attribute_c = prev;
    else
        node->first_attribute->prev_attribute_c = prev;

    if (prev->next_attribute)
        prev->next_attribute = next;
    else
        node->first_attribute = next;

    attr->prev_attribute_c = nullptr;
    attr->next_attribute = nullptr;
}

[[gnu::noinline]] XmlNodeStruct *append_new_node(XmlNodeStruct *node, XmlAllocator &alloc,
                                                 XmlNodeType type = XmlNodeType::Element) noexcept {
    XmlNodeStruct *child = allocate_node(alloc, type);
    if (!child) return nullptr;
    append_node(child, node);
    return child;
}

[[gnu::noinline]] XmlAttributeStruct *append_new_attribute(XmlNodeStruct *node, XmlAllocator &alloc) noexcept {
    XmlAttributeStruct *attr = allocate_attribute(alloc);
    if (!attr) return nullptr;
    append_attribute(attr, node);
    return attr;
}

// Unicode helpers
inline u16 endian_swap(u16 value) noexcept { return static_cast<u16>(((value & 0xffu) << 8) | (value >> 8)); }

inline u32 endian_swap(u32 value) noexcept {
    return ((value & 0xffu) << 24) | ((value & 0xff00u) << 8) | ((value & 0xff0000u) >> 8) | (value >> 24);
}

constexpr bool is_little_endian() noexcept { return __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__; }

struct Utf8Counter {
    using value_type = usize;

    static value_type low(value_type result, u32 ch) noexcept {
        if (ch < 0x80u) return result + 1;
        if (ch < 0x800u) return result + 2;
        return result + 3;
    }

    static value_type high(value_type result, u32) noexcept { return result + 4; }
};

struct Utf8Writer {
    using value_type = u8 *;

    static value_type low(value_type result, u32 ch) noexcept {
        if (ch < 0x80u) {
            *result = static_cast<u8>(ch);
            return result + 1;
        }
        if (ch < 0x800u) {
            result[0] = static_cast<u8>(0xC0u | (ch >> 6));
            result[1] = static_cast<u8>(0x80u | (ch & 0x3Fu));
            return result + 2;
        }
        result[0] = static_cast<u8>(0xE0u | (ch >> 12));
        result[1] = static_cast<u8>(0x80u | ((ch >> 6) & 0x3Fu));
        result[2] = static_cast<u8>(0x80u | (ch & 0x3Fu));
        return result + 3;
    }

    static value_type high(value_type result, u32 ch) noexcept {
        result[0] = static_cast<u8>(0xF0u | (ch >> 18));
        result[1] = static_cast<u8>(0x80u | ((ch >> 12) & 0x3Fu));
        result[2] = static_cast<u8>(0x80u | ((ch >> 6) & 0x3Fu));
        result[3] = static_cast<u8>(0x80u | (ch & 0x3Fu));
        return result + 4;
    }

    static value_type any(value_type result, u32 ch) noexcept { return (ch < 0x10000u) ? low(result, ch) : high(result, ch); }
};

struct Utf16Writer {
    using value_type = u16 *;

    static value_type low(value_type result, u32 ch) noexcept {
        *result = static_cast<u16>(ch);
        return result + 1;
    }

    static value_type high(value_type result, u32 ch) noexcept {
        const u32 msh = (ch - 0x10000u) >> 10;
        const u32 lsh = (ch - 0x10000u) & 0x3ffu;
        result[0] = static_cast<u16>(0xD800u + msh);
        result[1] = static_cast<u16>(0xDC00u + lsh);
        return result + 2;
    }
};

struct Utf32Writer {
    using value_type = u32 *;

    static value_type low(value_type result, u32 ch) noexcept {
        *result = ch;
        return result + 1;
    }

    static value_type high(value_type result, u32 ch) noexcept {
        *result = ch;
        return result + 1;
    }
};

struct Latin1Writer {
    using value_type = u8 *;

    static value_type low(value_type result, u32 ch) noexcept {
        *result = static_cast<u8>(ch > 255u ? '?' : ch);
        return result + 1;
    }

    static value_type high(value_type result, u32) noexcept {
        *result = '?';
        return result + 1;
    }
};

struct Utf8Decoder {
    using type = u8;

    template <class Traits>
    static inline typename Traits::value_type process(const u8 *data, usize size, typename Traits::value_type result, Traits) noexcept {
        constexpr u8 utf8_byte_mask = 0x3fu;

        while (size) {
            const u8 lead = *data;
            if (lead < 0x80u) {
                result = Traits::low(result, lead);
                data += 1;
                size -= 1;

                if ((reinterpret_cast<uptr>(data) & 3u) == 0) {
                    while (size >= 4) {
                        u32 word = 0;
                        __builtin_memcpy(&word, data, 4);
                        if ((word & 0x80808080u) != 0) break;
                        result = Traits::low(result, data[0]);
                        result = Traits::low(result, data[1]);
                        result = Traits::low(result, data[2]);
                        result = Traits::low(result, data[3]);
                        data += 4;
                        size -= 4;
                    }
                }
            } else if (static_cast<u32>(lead - 0xC0u) < 0x20u && size >= 2 && (data[1] & 0xc0u) == 0x80u) {
                result = Traits::low(result, ((static_cast<u32>(lead) & ~0xC0u) << 6) | (data[1] & utf8_byte_mask));
                data += 2;
                size -= 2;
            } else if (static_cast<u32>(lead - 0xE0u) < 0x10u && size >= 3 && (data[1] & 0xc0u) == 0x80u && (data[2] & 0xc0u) == 0x80u) {
                result = Traits::low(result, ((static_cast<u32>(lead) & ~0xE0u) << 12) |
                                                 ((static_cast<u32>(data[1] & utf8_byte_mask)) << 6) | (data[2] & utf8_byte_mask));
                data += 3;
                size -= 3;
            } else if (static_cast<u32>(lead - 0xF0u) < 0x08u && size >= 4 && (data[1] & 0xc0u) == 0x80u && (data[2] & 0xc0u) == 0x80u &&
                       (data[3] & 0xc0u) == 0x80u) {
                result =
                    Traits::high(result, ((static_cast<u32>(lead) & ~0xF0u) << 18) | ((static_cast<u32>(data[1] & utf8_byte_mask)) << 12) |
                                             ((static_cast<u32>(data[2] & utf8_byte_mask)) << 6) | (data[3] & utf8_byte_mask));
                data += 4;
                size -= 4;
            } else {
                data += 1;
                size -= 1;
            }
        }
        return result;
    }
};

template <bool OptSwap>
struct Utf16Decoder {
    using type = u16;

    template <class Traits>
    static inline typename Traits::value_type process(const u16 *data, usize size, typename Traits::value_type result, Traits) noexcept {
        while (size) {
            u16 raw = 0;
            __builtin_memcpy(&raw, data, sizeof(u16));
            const u16 lead = OptSwap ? endian_swap(raw) : raw;

            if (lead < 0xD800u) {
                result = Traits::low(result, lead);
                data += 1;
                size -= 1;
            } else if (static_cast<u32>(lead - 0xE000u) < 0x2000u) {
                result = Traits::low(result, lead);
                data += 1;
                size -= 1;
            } else if (static_cast<u32>(lead - 0xD800u) < 0x400u && size >= 2) {
                u16 raw_next = 0;
                __builtin_memcpy(&raw_next, data + 1, sizeof(u16));
                const u16 next = OptSwap ? endian_swap(raw_next) : raw_next;

                if (static_cast<u32>(next - 0xDC00u) < 0x400u) {
                    result = Traits::high(result, 0x10000u + ((static_cast<u32>(lead) & 0x3ffu) << 10) + (next & 0x3ffu));
                    data += 2;
                    size -= 2;
                } else {
                    data += 1;
                    size -= 1;
                }
            } else {
                data += 1;
                size -= 1;
            }
        }
        return result;
    }
};

template <bool OptSwap>
struct Utf32Decoder {
    using type = u32;

    template <class Traits>
    static inline typename Traits::value_type process(const u32 *data, usize size, typename Traits::value_type result, Traits) noexcept {
        while (size) {
            u32 raw = 0;
            __builtin_memcpy(&raw, data, sizeof(u32));
            const u32 lead = OptSwap ? endian_swap(raw) : raw;

            if (lead < 0x10000u) {
                result = Traits::low(result, lead);
            } else {
                result = Traits::high(result, lead);
            }
            data += 1;
            size -= 1;
        }
        return result;
    }
};

struct Latin1Decoder {
    using type = u8;

    template <class Traits>
    static inline typename Traits::value_type process(const u8 *data, usize size, typename Traits::value_type result, Traits) noexcept {
        while (size) {
            result = Traits::low(result, *data);
            data += 1;
            size -= 1;
        }
        return result;
    }
};

// Character classification tables (exact pugixml 1.15 tables)
enum CharType : u8 {
    ct_parse_pcdata = 1,   // \0, &, \r, <
    ct_parse_attr = 2,     // \0, &, \r, ', "
    ct_parse_attr_ws = 4,  // \0, &, \r, ', ", \n, tab
    ct_space = 8,          // \r, \n, space, tab
    ct_parse_cdata = 16,   // \0, ], >, \r
    ct_parse_comment = 32, // \0, -, >, \r
    ct_symbol = 64,        // Any symbol > 127, a-z, A-Z, 0-9, _, :, -, .
    ct_start_symbol = 128, // Any symbol > 127, a-z, A-Z, _, :
};

constexpr u8 kChartypeTable[256] = {
    55,  0,   0,   0,   0,   0,   0,   0,   0,   12,  12,  0,   0,   63,  0,   0,   // 0-15
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   // 16-31
    8,   0,   6,   0,   0,   0,   7,   6,   0,   0,   0,   0,   0,   96,  64,  0,   // 32-47
    64,  64,  64,  64,  64,  64,  64,  64,  64,  64,  192, 0,   1,   0,   48,  0,   // 48-63
    0,   192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, // 64-79
    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 0,   0,   16,  0,   192, // 80-95
    0,   192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, // 96-111
    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 0,   0,   0,   0,   0,   // 112-127

    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, // 128+
    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192,
    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192,
    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192,
    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192,
    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192,
};

enum CharTypeX : u8 {
    ctx_special_pcdata = 1, // Any symbol >= 0 and < 32 (except \t, \r, \n), &, <, >
    ctx_special_attr = 2,   // Any symbol >= 0 and < 32, &, <, ", '
    ctx_start_symbol = 4,   // Any symbol > 127, a-z, A-Z, _
    ctx_digit = 8,          // 0-9
    ctx_symbol = 16,        // Any symbol > 127, a-z, A-Z, 0-9, _, -, .
};

constexpr u8 kChartypexTable[256] = {
    3,  3,  3,  3,  3,  3,  3,  3,  3,  2,  2,  3,  3,  2,  3,  3, // 0-15
    3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3, // 16-31
    0,  0,  2,  0,  0,  0,  3,  2,  0,  0,  0,  0,  0,  16, 16, 0, // 32-47
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 0,  0,  3,  0,  1,  0, // 48-63

    0,  20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, // 64-79
    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 0,  0,  0,  0,  20, // 80-95
    0,  20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, // 96-111
    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 0,  0,  0,  0,  0,  // 112-127

    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, // 128+
    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
};

inline bool is_chartype(char c, u8 ct) noexcept { return (kChartypeTable[static_cast<u8>(c)] & ct) != 0; }

inline bool is_chartype(u8 c, u8 ct) noexcept { return (kChartypeTable[c] & ct) != 0; }

inline bool is_chartypex(char c, u8 ct) noexcept { return (kChartypexTable[static_cast<u8>(c)] & ct) != 0; }

// Encoding detection
bool parse_declaration_encoding(const u8 *data, usize size, const u8 *&out_encoding, usize &out_length) noexcept {
    if (size < 6 ||
        !(data[0] == '<' && data[1] == '?' && data[2] == 'x' && data[3] == 'm' && data[4] == 'l' && is_chartype(data[5], ct_space))) {
        return false;
    }

    for (usize i = 6; i + 1 < size; ++i) {
        if (data[i] == '?') return false;

        if (data[i] == 'e' && data[i + 1] == 'n') {
            usize offset = i;
            auto scanchar = [&](u8 ch) noexcept -> bool {
                if (offset >= size || data[offset] != ch) return false;
                offset++;
                return true;
            };
            auto scan_ct = [&](u8 ct) noexcept {
                while (offset < size && is_chartype(data[offset], ct)) offset++;
            };

            if (!scanchar('e') || !scanchar('n') || !scanchar('c') || !scanchar('o') || !scanchar('d') || !scanchar('i') ||
                !scanchar('n') || !scanchar('g')) {
                return false;
            }

            scan_ct(ct_space);
            if (!scanchar('=')) return false;
            scan_ct(ct_space);

            const u8 delimiter = (offset < size && data[offset] == '"') ? static_cast<u8>('"') : static_cast<u8>('\'');
            if (!scanchar(delimiter)) return false;

            const usize start = offset;
            out_encoding = data + offset;
            scan_ct(ct_symbol);
            out_length = offset - start;

            if (!scanchar(delimiter)) return false;
            return true;
        }
    }
    return false;
}

XmlEncoding guess_buffer_encoding(const u8 *data, usize size) noexcept {
    if (size < 4) return XmlEncoding::Utf8;

    const u8 d0 = data[0], d1 = data[1], d2 = data[2], d3 = data[3];

    // BOM checks
    if (d0 == 0 && d1 == 0 && d2 == 0xfe && d3 == 0xff) return XmlEncoding::Utf32Be;
    if (d0 == 0xff && d1 == 0xfe && d2 == 0 && d3 == 0) return XmlEncoding::Utf32Le;
    if (d0 == 0xfe && d1 == 0xff) return XmlEncoding::Utf16Be;
    if (d0 == 0xff && d1 == 0xfe) return XmlEncoding::Utf16Le;
    if (d0 == 0xef && d1 == 0xbb && d2 == 0xbf) return XmlEncoding::Utf8;

    // Look for <, <?, or <?xm
    if (d0 == 0 && d1 == 0 && d2 == 0 && d3 == 0x3c) return XmlEncoding::Utf32Be;
    if (d0 == 0x3c && d1 == 0 && d2 == 0 && d3 == 0) return XmlEncoding::Utf32Le;
    if (d0 == 0 && d1 == 0x3c && d2 == 0 && d3 == 0x3f) return XmlEncoding::Utf16Be;
    if (d0 == 0x3c && d1 == 0 && d2 == 0x3f && d3 == 0) return XmlEncoding::Utf16Le;

    if (d0 == 0 && d1 == 0x3c) return XmlEncoding::Utf16Be;
    if (d0 == 0x3c && d1 == 0) return XmlEncoding::Utf16Le;

    // Parse XML declaration encoding attribute
    const u8 *enc = nullptr;
    usize enc_length = 0;
    if (d0 == 0x3c && d1 == 0x3f && d2 == 0x78 && d3 == 0x6d && parse_declaration_encoding(data, size, enc, enc_length)) {
        if (enc_length == 10 && (enc[0] | ' ') == 'i' && (enc[1] | ' ') == 's' && (enc[2] | ' ') == 'o' && enc[3] == '-' && enc[4] == '8' &&
            enc[5] == '8' && enc[6] == '5' && enc[7] == '9' && enc[8] == '-' && enc[9] == '1') {
            return XmlEncoding::Latin1;
        }
        if (enc_length == 6 && (enc[0] | ' ') == 'l' && (enc[1] | ' ') == 'a' && (enc[2] | ' ') == 't' && (enc[3] | ' ') == 'i' &&
            (enc[4] | ' ') == 'n' && enc[5] == '1') {
            return XmlEncoding::Latin1;
        }
    }

    return XmlEncoding::Utf8;
}

XmlEncoding get_buffer_encoding(XmlEncoding encoding, const void *contents, usize size) noexcept {
    if (encoding == XmlEncoding::Utf16) return is_little_endian() ? XmlEncoding::Utf16Le : XmlEncoding::Utf16Be;
    if (encoding == XmlEncoding::Utf32) return is_little_endian() ? XmlEncoding::Utf32Le : XmlEncoding::Utf32Be;
    if (encoding != XmlEncoding::Auto) return encoding;
    return guess_buffer_encoding(static_cast<const u8 *>(contents), size);
}

bool get_mutable_buffer(char *&out_buffer, usize &out_length, usize &out_alloc_size, const void *contents, usize size,
                        bool is_mutable) noexcept {
    if (is_mutable) {
        out_buffer = static_cast<char *>(const_cast<void *>(contents));
        out_length = size;
        out_alloc_size = 0;
        return true;
    }

    const usize alloc_size = size + 1;
    auto *buffer = static_cast<char *>(alloc_bytes(alloc_size, default_align));
    if (!buffer) return false;

    if (contents && size > 0) {
        __builtin_memcpy(buffer, contents, size);
    } else {
        detail::debug_assert(size == 0);
    }
    buffer[size] = 0;

    out_buffer = buffer;
    out_length = size + 1;
    out_alloc_size = alloc_size;
    return true;
}

template <class D>
bool convert_buffer_generic(char *&out_buffer, usize &out_length, usize &out_alloc_size, const void *contents, usize size, D) noexcept {
    const auto *data = static_cast<const typename D::type *>(contents);
    const usize data_length = size / sizeof(typename D::type);

    const usize length = D::process(data, data_length, 0, Utf8Counter());
    const usize alloc_size = length + 1;
    auto *buffer = static_cast<char *>(alloc_bytes(alloc_size, default_align));
    if (!buffer) return false;

    auto *obegin = reinterpret_cast<u8 *>(buffer);
    u8 *oend = D::process(data, data_length, obegin, Utf8Writer());
    detail::debug_assert(oend == obegin + length);
    *oend = 0;

    out_buffer = buffer;
    out_length = length + 1;
    out_alloc_size = alloc_size;
    return true;
}

usize get_latin1_7bit_prefix_length(const u8 *data, usize size) noexcept {
    for (usize i = 0; i < size; ++i) {
        if (data[i] > 127u) return i;
    }
    return size;
}

bool convert_buffer_latin1(char *&out_buffer, usize &out_length, usize &out_alloc_size, const void *contents, usize size,
                           bool is_mutable) noexcept {
    const auto *data = static_cast<const u8 *>(contents);
    const usize prefix_length = get_latin1_7bit_prefix_length(data, size);
    detail::debug_assert(prefix_length <= size);

    const u8 *postfix = data + prefix_length;
    const usize postfix_length = size - prefix_length;

    if (postfix_length == 0) {
        return get_mutable_buffer(out_buffer, out_length, out_alloc_size, contents, size, is_mutable);
    }

    const usize length = prefix_length + Latin1Decoder::process(postfix, postfix_length, 0, Utf8Counter());
    const usize alloc_size = length + 1;
    auto *buffer = static_cast<char *>(alloc_bytes(alloc_size, default_align));
    if (!buffer) return false;

    if (prefix_length > 0) __builtin_memcpy(buffer, data, prefix_length);

    auto *obegin = reinterpret_cast<u8 *>(buffer);
    u8 *oend = Latin1Decoder::process(postfix, postfix_length, obegin + prefix_length, Utf8Writer());
    detail::debug_assert(oend == obegin + length);
    *oend = 0;

    out_buffer = buffer;
    out_length = length + 1;
    out_alloc_size = alloc_size;
    return true;
}

bool convert_buffer(char *&out_buffer, usize &out_length, usize &out_alloc_size, XmlEncoding encoding, const void *contents, usize size,
                    bool is_mutable) noexcept {
    if (encoding == XmlEncoding::Utf8) {
        return get_mutable_buffer(out_buffer, out_length, out_alloc_size, contents, size, is_mutable);
    }
    if (encoding == XmlEncoding::Utf16Be || encoding == XmlEncoding::Utf16Le) {
        const XmlEncoding native_enc = is_little_endian() ? XmlEncoding::Utf16Le : XmlEncoding::Utf16Be;
        return (native_enc == encoding) ?
                   convert_buffer_generic(out_buffer, out_length, out_alloc_size, contents, size, Utf16Decoder<false>()) :
                   convert_buffer_generic(out_buffer, out_length, out_alloc_size, contents, size, Utf16Decoder<true>());
    }
    if (encoding == XmlEncoding::Utf32Be || encoding == XmlEncoding::Utf32Le) {
        const XmlEncoding native_enc = is_little_endian() ? XmlEncoding::Utf32Le : XmlEncoding::Utf32Be;
        return (native_enc == encoding) ?
                   convert_buffer_generic(out_buffer, out_length, out_alloc_size, contents, size, Utf32Decoder<false>()) :
                   convert_buffer_generic(out_buffer, out_length, out_alloc_size, contents, size, Utf32Decoder<true>());
    }
    if (encoding == XmlEncoding::Latin1) {
        return convert_buffer_latin1(out_buffer, out_length, out_alloc_size, contents, size, is_mutable);
    }
    detail::debug_assert(false);
    return false;
}

// In-situ string replacement
inline bool strcpy_insitu_allow(usize length, uptr header, uptr header_mask, char *target) noexcept {
    if (header & detail::kXmlPageContentsSharedMask) return false;
    const usize target_length = strlength(target);
    if ((header & header_mask) == 0) return target_length >= length;
    constexpr usize reuse_threshold = 32;
    return target_length >= length && (target_length < reuse_threshold || target_length - length < target_length / 2);
}

bool strcpy_insitu(char *&dest, uptr &header, uptr header_mask, const char *source, usize source_length) noexcept {
    detail::debug_assert((header & header_mask) == 0 || dest != nullptr);

    if (source_length == 0) {
        XmlAllocator *alloc = detail::get_page_from_header(header)->allocator;
        if (header & header_mask) alloc->deallocate_string(dest);
        dest = nullptr;
        header &= ~header_mask;
        return true;
    }

    if (dest && strcpy_insitu_allow(source_length, header, header_mask, dest)) {
        __builtin_memcpy(dest, source, source_length);
        dest[source_length] = 0;
        return true;
    }

    XmlAllocator *alloc = detail::get_page_from_header(header)->allocator;
    char *buf = alloc->allocate_string(source_length + 1);
    if (!buf) return false;

    __builtin_memcpy(buf, source, source_length);
    buf[source_length] = 0;

    if (header & header_mask) alloc->deallocate_string(dest);

    dest = buf;
    header |= header_mask;
    return true;
}

// Gap buffer for in-situ text compaction
struct Gap {
    char *end = nullptr;
    usize size = 0;

    void push(char *&s, usize count) noexcept {
        if (end) {
            detail::debug_assert(s >= end);
            __builtin_memmove(end - size, end, static_cast<usize>(s - end));
        }
        s += count;
        end = s;
        size += count;
    }

    char *flush(char *s) noexcept {
        if (end) {
            detail::debug_assert(s >= end);
            __builtin_memmove(end - size, end, static_cast<usize>(s - end));
            return s - size;
        }
        return s;
    }
};

[[clang::no_sanitize("unsigned-integer-overflow")]] char *strconv_escape(char *s, Gap &g) noexcept {
    char *stre = s + 1;

    switch (*stre) {
        case '#': {
            u32 ucsc = 0;
            if (stre[1] == 'x') {
                stre += 2;
                char ch = *stre;
                if (ch == ';') return stre;
                for (;;) {
                    if (static_cast<u32>(ch - '0') <= 9u)
                        ucsc = 16u * ucsc + static_cast<u32>(ch - '0');
                    else if (static_cast<u32>((ch | ' ') - 'a') <= 5u)
                        ucsc = 16u * ucsc + static_cast<u32>((ch | ' ') - 'a' + 10);
                    else if (ch == ';')
                        break;
                    else
                        return stre;
                    ch = *++stre;
                }
                ++stre;
            } else {
                char ch = *++stre;
                if (ch == ';') return stre;
                for (;;) {
                    if (static_cast<u32>(ch - '0') <= 9u)
                        ucsc = 10u * ucsc + static_cast<u32>(ch - '0');
                    else if (ch == ';')
                        break;
                    else
                        return stre;
                    ch = *++stre;
                }
                ++stre;
            }

            s = reinterpret_cast<char *>(Utf8Writer::any(reinterpret_cast<u8 *>(s), ucsc));
            g.push(s, static_cast<usize>(stre - s));
            return stre;
        }

        case 'a': {
            ++stre;
            if (*stre == 'm') {
                if (*++stre == 'p' && *++stre == ';') {
                    *s++ = '&';
                    ++stre;
                    g.push(s, static_cast<usize>(stre - s));
                    return stre;
                }
            } else if (*stre == 'p') {
                if (*++stre == 'o' && *++stre == 's' && *++stre == ';') {
                    *s++ = '\'';
                    ++stre;
                    g.push(s, static_cast<usize>(stre - s));
                    return stre;
                }
            }
            break;
        }

        case 'g': {
            if (*++stre == 't' && *++stre == ';') {
                *s++ = '>';
                ++stre;
                g.push(s, static_cast<usize>(stre - s));
                return stre;
            }
            break;
        }

        case 'l': {
            if (*++stre == 't' && *++stre == ';') {
                *s++ = '<';
                ++stre;
                g.push(s, static_cast<usize>(stre - s));
                return stre;
            }
            break;
        }

        case 'q': {
            if (*++stre == 'u' && *++stre == 'o' && *++stre == 't' && *++stre == ';') {
                *s++ = '"';
                ++stre;
                g.push(s, static_cast<usize>(stre - s));
                return stre;
            }
            break;
        }

        default: break;
    }

    return stre;
}

// 4x unrolled scanner matching pugixml's inner loop speed
template <class Pred>
inline void scan_while_unroll(char *&s, Pred &&pred) noexcept {
    for (;;) {
        if (!pred(s[0])) [[unlikely]] {
            break;
        }
        if (!pred(s[1])) [[unlikely]] {
            s += 1;
            break;
        }
        if (!pred(s[2])) [[unlikely]] {
            s += 2;
            break;
        }
        if (!pred(s[3])) [[unlikely]] {
            s += 3;
            break;
        }
        s += 4;
    }
}

template <class Pred>
inline void scan_while_unroll(const char *&s, Pred &&pred) noexcept {
    for (;;) {
        if (!pred(s[0])) [[unlikely]] {
            break;
        }
        if (!pred(s[1])) [[unlikely]] {
            s += 1;
            break;
        }
        if (!pred(s[2])) [[unlikely]] {
            s += 2;
            break;
        }
        if (!pred(s[3])) [[unlikely]] {
            s += 3;
            break;
        }
        s += 4;
    }
}

inline bool ends_with(char c, char e, char endch) noexcept { return c == e || (c == 0 && endch == e); }

char *strconv_comment(char *s, char endch) noexcept {
    Gap g;
    while (true) {
        scan_while_unroll(s, [](char ss) noexcept { return !is_chartype(ss, ct_parse_comment); });

        if (*s == '\r') {
            *s++ = '\n';
            if (*s == '\n') g.push(s, 1);
        } else if (s[0] == '-' && s[1] == '-' && ends_with(s[2], '>', endch)) {
            *g.flush(s) = 0;
            return s + (s[2] == '>' ? 3 : 2);
        } else if (*s == 0) {
            return nullptr;
        } else {
            ++s;
        }
    }
}

char *strconv_cdata(char *s, char endch) noexcept {
    Gap g;
    while (true) {
        scan_while_unroll(s, [](char ss) noexcept { return !is_chartype(ss, ct_parse_cdata); });

        if (*s == '\r') {
            *s++ = '\n';
            if (*s == '\n') g.push(s, 1);
        } else if (s[0] == ']' && s[1] == ']' && ends_with(s[2], '>', endch)) {
            *g.flush(s) = 0;
            return s + 1;
        } else if (*s == 0) {
            return nullptr;
        } else {
            ++s;
        }
    }
}

using StrconvPcdataFn = char *(*)(char *) noexcept;

template <bool OptTrim, bool OptEol, bool OptEscape>
struct StrconvPcdataImpl {
    static char *parse(char *s) noexcept {
        Gap g;
        char *begin = s;

        while (true) {
            scan_while_unroll(s, [](char ss) noexcept { return !is_chartype(ss, ct_parse_pcdata); });

            if (*s == '<') {
                char *end = g.flush(s);
                if constexpr (OptTrim) {
                    while (end > begin && is_chartype(end[-1], ct_space)) --end;
                }
                *end = 0;
                return s + 1;
            } else if (OptEol && *s == '\r') {
                *s++ = '\n';
                if (*s == '\n') g.push(s, 1);
            } else if (OptEscape && *s == '&') {
                s = strconv_escape(s, g);
            } else if (*s == 0) {
                char *end = g.flush(s);
                if constexpr (OptTrim) {
                    while (end > begin && is_chartype(end[-1], ct_space)) --end;
                }
                *end = 0;
                return s;
            } else {
                ++s;
            }
        }
    }
};

StrconvPcdataFn get_strconv_pcdata(u32 optmask) noexcept {
    static_assert(xml_parse::escapes == 0x10u && xml_parse::eol == 0x20u && xml_parse::trim_pcdata == 0x0800u);

    switch (((optmask >> 4) & 3u) | ((optmask >> 9) & 4u)) {
        case 0: return StrconvPcdataImpl<false, false, false>::parse;
        case 1: return StrconvPcdataImpl<false, false, true>::parse;
        case 2: return StrconvPcdataImpl<false, true, false>::parse;
        case 3: return StrconvPcdataImpl<false, true, true>::parse;
        case 4: return StrconvPcdataImpl<true, false, false>::parse;
        case 5: return StrconvPcdataImpl<true, false, true>::parse;
        case 6: return StrconvPcdataImpl<true, true, false>::parse;
        case 7: return StrconvPcdataImpl<true, true, true>::parse;
        default: detail::debug_assert(false); return nullptr;
    }
}

using StrconvAttributeFn = char *(*)(char *, char) noexcept;

template <bool OptEscape>
struct StrconvAttributeImpl {
    static char *parse_wnorm(char *s, char end_quote) noexcept {
        Gap g;
        if (is_chartype(*s, ct_space)) {
            char *str = s;
            do ++str;
            while (is_chartype(*str, ct_space));
            g.push(s, static_cast<usize>(str - s));
        }

        while (true) {
            scan_while_unroll(s, [](char ss) noexcept { return !is_chartype(ss, ct_parse_attr_ws | ct_space); });

            if (*s == end_quote) {
                char *str = g.flush(s);
                do *str-- = 0;
                while (is_chartype(*str, ct_space));
                return s + 1;
            } else if (is_chartype(*s, ct_space)) {
                *s++ = ' ';
                if (is_chartype(*s, ct_space)) {
                    char *str = s + 1;
                    while (is_chartype(*str, ct_space)) ++str;
                    g.push(s, static_cast<usize>(str - s));
                }
            } else if (OptEscape && *s == '&') {
                s = strconv_escape(s, g);
            } else if (!*s) {
                return nullptr;
            } else {
                ++s;
            }
        }
    }

    static char *parse_wconv(char *s, char end_quote) noexcept {
        Gap g;
        while (true) {
            scan_while_unroll(s, [](char ss) noexcept { return !is_chartype(ss, ct_parse_attr_ws); });

            if (*s == end_quote) {
                *g.flush(s) = 0;
                return s + 1;
            } else if (is_chartype(*s, ct_space)) {
                if (*s == '\r') {
                    *s++ = ' ';
                    if (*s == '\n') g.push(s, 1);
                } else {
                    *s++ = ' ';
                }
            } else if (OptEscape && *s == '&') {
                s = strconv_escape(s, g);
            } else if (!*s) {
                return nullptr;
            } else {
                ++s;
            }
        }
    }

    static char *parse_eol(char *s, char end_quote) noexcept {
        Gap g;
        while (true) {
            scan_while_unroll(s, [](char ss) noexcept { return !is_chartype(ss, ct_parse_attr); });

            if (*s == end_quote) {
                *g.flush(s) = 0;
                return s + 1;
            } else if (*s == '\r') {
                *s++ = '\n';
                if (*s == '\n') g.push(s, 1);
            } else if (OptEscape && *s == '&') {
                s = strconv_escape(s, g);
            } else if (!*s) {
                return nullptr;
            } else {
                ++s;
            }
        }
    }

    static char *parse_simple(char *s, char end_quote) noexcept {
        Gap g;
        while (true) {
            scan_while_unroll(s, [](char ss) noexcept { return !is_chartype(ss, ct_parse_attr); });

            if (*s == end_quote) {
                *g.flush(s) = 0;
                return s + 1;
            } else if (OptEscape && *s == '&') {
                s = strconv_escape(s, g);
            } else if (!*s) {
                return nullptr;
            } else {
                ++s;
            }
        }
    }
};

StrconvAttributeFn get_strconv_attribute(u32 optmask) noexcept {
    static_assert(xml_parse::escapes == 0x10u && xml_parse::eol == 0x20u && xml_parse::wconv_attribute == 0x40u &&
                  xml_parse::wnorm_attribute == 0x80u);

    switch ((optmask >> 4) & 15u) {
        case 0: return StrconvAttributeImpl<false>::parse_simple;
        case 1: return StrconvAttributeImpl<true>::parse_simple;
        case 2: return StrconvAttributeImpl<false>::parse_eol;
        case 3: return StrconvAttributeImpl<true>::parse_eol;
        case 4: return StrconvAttributeImpl<false>::parse_wconv;
        case 5: return StrconvAttributeImpl<true>::parse_wconv;
        case 6: return StrconvAttributeImpl<false>::parse_wconv;
        case 7: return StrconvAttributeImpl<true>::parse_wconv;
        case 8: return StrconvAttributeImpl<false>::parse_wnorm;
        case 9: return StrconvAttributeImpl<true>::parse_wnorm;
        case 10: return StrconvAttributeImpl<false>::parse_wnorm;
        case 11: return StrconvAttributeImpl<true>::parse_wnorm;
        case 12: return StrconvAttributeImpl<false>::parse_wnorm;
        case 13: return StrconvAttributeImpl<true>::parse_wnorm;
        case 14: return StrconvAttributeImpl<false>::parse_wnorm;
        case 15: return StrconvAttributeImpl<true>::parse_wnorm;
        default: detail::debug_assert(false); return nullptr;
    }
}

struct XmlParser {
    XmlAllocator *alloc;
    char *error_offset = nullptr;
    XmlParseStatus error_status = XmlParseStatus::Ok;

    explicit XmlParser(XmlAllocator *alloc_) noexcept : alloc(alloc_) {}

    char *fail(XmlParseStatus err, char *m) noexcept {
        error_offset = m;
        error_status = err;
        return nullptr;
    }

    char *parse_doctype_primitive(char *s) noexcept {
        if (*s == '"' || *s == '\'') {
            const char ch = *s++;
            while (*s != 0 && *s != ch) ++s;
            if (!*s) return fail(XmlParseStatus::BadDoctype, s);
            s++;
        } else if (s[0] == '<' && s[1] == '?') {
            s += 2;
            while (*s != 0 && !(s[0] == '?' && s[1] == '>')) ++s;
            if (!*s) return fail(XmlParseStatus::BadDoctype, s);
            s += 2;
        } else if (s[0] == '<' && s[1] == '!' && s[2] == '-' && s[3] == '-') {
            s += 4;
            while (*s != 0 && !(s[0] == '-' && s[1] == '-' && s[2] == '>')) ++s;
            if (!*s) return fail(XmlParseStatus::BadDoctype, s);
            s += 3;
        } else {
            return fail(XmlParseStatus::BadDoctype, s);
        }
        return s;
    }

    char *parse_doctype_ignore(char *s) noexcept {
        usize depth = 0;
        detail::debug_assert(s[0] == '<' && s[1] == '!' && s[2] == '[');
        s += 3;

        while (*s) {
            if (s[0] == '<' && s[1] == '!' && s[2] == '[') {
                s += 3;
                depth++;
            } else if (s[0] == ']' && s[1] == ']' && s[2] == '>') {
                s += 3;
                if (depth == 0) return s;
                depth--;
            } else {
                s++;
            }
        }
        return fail(XmlParseStatus::BadDoctype, s);
    }

    char *parse_doctype_group(char *s, char endch) noexcept {
        usize depth = 0;
        detail::debug_assert((s[0] == '<' || s[0] == 0) && s[1] == '!');
        s += 2;

        while (*s) {
            if (s[0] == '<' && s[1] == '!' && s[2] != '-') {
                if (s[2] == '[') {
                    s = parse_doctype_ignore(s);
                    if (!s) return nullptr;
                } else {
                    s += 2;
                    depth++;
                }
            } else if (s[0] == '<' || s[0] == '"' || s[0] == '\'') {
                s = parse_doctype_primitive(s);
                if (!s) return nullptr;
            } else if (*s == '>') {
                if (depth == 0) return s;
                depth--;
                s++;
            } else {
                s++;
            }
        }

        if (depth != 0 || endch != '>') return fail(XmlParseStatus::BadDoctype, s);
        return s;
    }

    char *parse_exclamation(char *s, XmlNodeStruct *cursor, u32 optmsk, char endch) noexcept {
        ++s;

        if (*s == '-') {
            ++s;
            if (*s == '-') {
                ++s;
                if (optmsk & xml_parse::comments) {
                    cursor = append_new_node(cursor, *alloc, XmlNodeType::Comment);
                    if (!cursor) return fail(XmlParseStatus::OutOfMemory, s);
                    cursor->value = s;
                }

                if ((optmsk & xml_parse::eol) && (optmsk & xml_parse::comments)) {
                    s = strconv_comment(s, endch);
                    if (!s) return fail(XmlParseStatus::BadComment, cursor->value);
                } else {
                    while (*s != 0 && !(s[0] == '-' && s[1] == '-' && ends_with(s[2], '>', endch))) ++s;
                    if (*s == 0) return fail(XmlParseStatus::BadComment, s);

                    if (optmsk & xml_parse::comments) *s = 0;
                    s += (s[2] == '>' ? 3 : 2);
                }
            } else {
                return fail(XmlParseStatus::BadComment, s);
            }
        } else if (*s == '[') {
            if (*++s == 'C' && *++s == 'D' && *++s == 'A' && *++s == 'T' && *++s == 'A' && *++s == '[') {
                ++s;
                if (optmsk & xml_parse::cdata) {
                    cursor = append_new_node(cursor, *alloc, XmlNodeType::Cdata);
                    if (!cursor) return fail(XmlParseStatus::OutOfMemory, s);
                    cursor->value = s;

                    if (optmsk & xml_parse::eol) {
                        s = strconv_cdata(s, endch);
                        if (!s) return fail(XmlParseStatus::BadCdata, cursor->value);
                    } else {
                        while (*s != 0 && !(s[0] == ']' && s[1] == ']' && ends_with(s[2], '>', endch))) ++s;
                        if (*s == 0) return fail(XmlParseStatus::BadCdata, s);
                        *s++ = 0;
                    }
                } else {
                    while (*s != 0 && !(s[0] == ']' && s[1] == ']' && ends_with(s[2], '>', endch))) ++s;
                    if (*s == 0) return fail(XmlParseStatus::BadCdata, s);
                    ++s;
                }
                s += (s[1] == '>' ? 2 : 1);
            } else {
                return fail(XmlParseStatus::BadCdata, s);
            }
        } else if (s[0] == 'D' && s[1] == 'O' && s[2] == 'C' && s[3] == 'T' && s[4] == 'Y' && s[5] == 'P' && ends_with(s[6], 'E', endch)) {
            s -= 2;
            if (cursor->parent) return fail(XmlParseStatus::BadDoctype, s);

            char *mark = s + 9;
            s = parse_doctype_group(s, endch);
            if (!s) return nullptr;

            detail::debug_assert((*s == 0 && endch == '>') || *s == '>');
            if (*s) *s++ = 0;

            if (optmsk & xml_parse::doctype) {
                while (is_chartype(*mark, ct_space)) ++mark;
                cursor = append_new_node(cursor, *alloc, XmlNodeType::Doctype);
                if (!cursor) return fail(XmlParseStatus::OutOfMemory, s);
                cursor->value = mark;
            }
        } else if (*s == 0 && endch == '-') {
            return fail(XmlParseStatus::BadComment, s);
        } else if (*s == 0 && endch == '[') {
            return fail(XmlParseStatus::BadCdata, s);
        } else {
            return fail(XmlParseStatus::UnrecognizedTag, s);
        }

        return s;
    }

    char *parse_question(char *s, XmlNodeStruct *&ref_cursor, u32 optmsk, char endch) noexcept {
        XmlNodeStruct *cursor = ref_cursor;
        char ch = 0;
        ++s;

        char *target = s;
        if (!is_chartype(*s, ct_start_symbol)) return fail(XmlParseStatus::BadPi, s);

        while (is_chartype(*s, ct_symbol)) ++s;
        if (*s == 0) return fail(XmlParseStatus::BadPi, s);

        const bool declaration = (target[0] | ' ') == 'x' && (target[1] | ' ') == 'm' && (target[2] | ' ') == 'l' && target + 3 == s;

        if (declaration ? ((optmsk & xml_parse::declaration) != 0) : ((optmsk & xml_parse::pi) != 0)) {
            if (declaration) {
                if (cursor->parent) return fail(XmlParseStatus::BadPi, s);
                cursor = append_new_node(cursor, *alloc, XmlNodeType::Declaration);
                if (!cursor) return fail(XmlParseStatus::OutOfMemory, s);
            } else {
                cursor = append_new_node(cursor, *alloc, XmlNodeType::Pi);
                if (!cursor) return fail(XmlParseStatus::OutOfMemory, s);
            }

            cursor->name = target;

            ch = *s;
            *s = 0;
            ++s;

            if (ch == '?') {
                if (!ends_with(*s, '>', endch)) return fail(XmlParseStatus::BadPi, s);
                s += (*s == '>');
                cursor = cursor->parent;
            } else if (is_chartype(ch, ct_space)) {
                while (is_chartype(*s, ct_space)) ++s;
                char *value = s;

                while (*s != 0 && !(s[0] == '?' && ends_with(s[1], '>', endch))) ++s;
                if (*s == 0) return fail(XmlParseStatus::BadPi, s);

                if (declaration) {
                    *s = '/';
                    s = value;
                } else {
                    cursor->value = value;
                    cursor = cursor->parent;

                    ch = *s;
                    *s = 0;
                    ++s;

                    s += (*s == '>');
                }
            } else {
                return fail(XmlParseStatus::BadPi, s);
            }
        } else {
            while (*s != 0 && !(s[0] == '?' && ends_with(s[1], '>', endch))) ++s;
            if (*s == 0) return fail(XmlParseStatus::BadPi, s);
            s += (s[1] == '>' ? 2 : 1);
        }

        ref_cursor = cursor;
        return s;
    }

    char *parse_tree(char *s, XmlNodeStruct *root, u32 optmsk, char endch) noexcept {
        StrconvAttributeFn strconv_attribute = get_strconv_attribute(optmsk);
        StrconvPcdataFn strconv_pcdata = get_strconv_pcdata(optmsk);

        char ch = 0;
        XmlNodeStruct *cursor = root;
        char *mark = s;
        char *merged_pcdata = s;

        while (*s != 0) {
            if (*s == '<') {
                ++s;

            LOC_TAG:
                if (is_chartype(*s, ct_start_symbol)) {
                    cursor = append_new_node(cursor, *alloc, XmlNodeType::Element);
                    if (!cursor) return fail(XmlParseStatus::OutOfMemory, s);

                    cursor->name = s;

                    scan_while_unroll(s, [](char ss) noexcept { return is_chartype(ss, ct_symbol); });
                    ch = *s;
                    *s = 0;
                    ++s;

                    if (ch == '>') {
                        // end of tag
                    } else if (is_chartype(ch, ct_space)) {
                    LOC_ATTRIBUTES:
                        while (true) {
                            while (is_chartype(*s, ct_space)) ++s;

                            if (is_chartype(*s, ct_start_symbol)) {
                                XmlAttributeStruct *a = append_new_attribute(cursor, *alloc);
                                if (!a) return fail(XmlParseStatus::OutOfMemory, s);

                                a->name = s;

                                scan_while_unroll(s, [](char ss) noexcept { return is_chartype(ss, ct_symbol); });
                                ch = *s;
                                *s = 0;
                                ++s;

                                if (is_chartype(ch, ct_space)) {
                                    while (is_chartype(*s, ct_space)) ++s;
                                    ch = *s;
                                    ++s;
                                }

                                if (ch == '=') {
                                    while (is_chartype(*s, ct_space)) ++s;
                                    if (*s == '"' || *s == '\'') {
                                        ch = *s;
                                        ++s;
                                        a->value = s;

                                        s = strconv_attribute(s, ch);
                                        if (!s) return fail(XmlParseStatus::BadAttribute, a->value);

                                        if (is_chartype(*s, ct_start_symbol)) return fail(XmlParseStatus::BadAttribute, s);
                                    } else {
                                        return fail(XmlParseStatus::BadAttribute, s);
                                    }
                                } else {
                                    return fail(XmlParseStatus::BadAttribute, s);
                                }
                            } else if (*s == '/') {
                                ++s;
                                if (*s == '>') {
                                    cursor = cursor->parent;
                                    s++;
                                    break;
                                } else if (*s == 0 && endch == '>') {
                                    cursor = cursor->parent;
                                    break;
                                } else {
                                    return fail(XmlParseStatus::BadStartElement, s);
                                }
                            } else if (*s == '>') {
                                ++s;
                                break;
                            } else if (*s == 0 && endch == '>') {
                                break;
                            } else {
                                return fail(XmlParseStatus::BadStartElement, s);
                            }
                        }
                    } else if (ch == '/') {
                        if (!ends_with(*s, '>', endch)) return fail(XmlParseStatus::BadStartElement, s);
                        cursor = cursor->parent;
                        s += (*s == '>');
                    } else if (ch == 0) {
                        --s;
                        if (endch != '>') return fail(XmlParseStatus::BadStartElement, s);
                    } else {
                        return fail(XmlParseStatus::BadStartElement, s);
                    }
                } else if (*s == '/') {
                    ++s;
                    mark = s;

                    char *name = cursor->name;
                    if (!name) return fail(XmlParseStatus::EndElementMismatch, mark);

                    while (is_chartype(*s, ct_symbol)) {
                        if (*s++ != *name++) return fail(XmlParseStatus::EndElementMismatch, mark);
                    }

                    if (*name) {
                        if (*s == 0 && name[0] == endch && name[1] == 0)
                            return fail(XmlParseStatus::BadEndElement, s);
                        else
                            return fail(XmlParseStatus::EndElementMismatch, mark);
                    }

                    cursor = cursor->parent;
                    while (is_chartype(*s, ct_space)) ++s;

                    if (*s == 0) {
                        if (endch != '>') return fail(XmlParseStatus::BadEndElement, s);
                    } else {
                        if (*s != '>') return fail(XmlParseStatus::BadEndElement, s);
                        ++s;
                    }
                } else if (*s == '?') {
                    s = parse_question(s, cursor, optmsk, endch);
                    if (!s) return nullptr;
                    detail::debug_assert(cursor != nullptr);
                    if (node_type_of(cursor) == XmlNodeType::Declaration) goto LOC_ATTRIBUTES;
                } else if (*s == '!') {
                    s = parse_exclamation(s, cursor, optmsk, endch);
                    if (!s) return nullptr;
                } else if (*s == 0 && endch == '?') {
                    return fail(XmlParseStatus::BadPi, s);
                } else {
                    return fail(XmlParseStatus::UnrecognizedTag, s);
                }
            } else {
                mark = s;
                while (is_chartype(*s, ct_space)) ++s;

                if (*s == '<' || !*s) {
                    detail::debug_assert(mark != s);
                    if (!(optmsk & (xml_parse::ws_pcdata | xml_parse::ws_pcdata_single)) || (optmsk & xml_parse::trim_pcdata)) {
                        continue;
                    } else if (optmsk & xml_parse::ws_pcdata_single) {
                        if (s[0] != '<' || s[1] != '/' || cursor->first_child) continue;
                    }
                }

                if (!(optmsk & xml_parse::trim_pcdata)) s = mark;

                if (cursor->parent || (optmsk & xml_parse::fragment)) {
                    char *parsed_pcdata = s;
                    s = strconv_pcdata(s);

                    if ((optmsk & xml_parse::embed_pcdata) && cursor->parent && !cursor->first_child && !cursor->value) {
                        cursor->value = parsed_pcdata;
                    } else if ((optmsk & xml_parse::merge_pcdata) && cursor->first_child &&
                               node_type_of(cursor->first_child->prev_sibling_c) == XmlNodeType::Pcdata) {
                        detail::debug_assert(merged_pcdata >= cursor->first_child->prev_sibling_c->value);
                        merged_pcdata += strlength(merged_pcdata);
                        const usize length = strlength(parsed_pcdata);
                        __builtin_memmove(merged_pcdata, parsed_pcdata, length + 1);
                        merged_pcdata += length;
                    } else {
                        XmlNodeStruct *prev_cursor = cursor;
                        cursor = append_new_node(cursor, *alloc, XmlNodeType::Pcdata);
                        if (!cursor) return fail(XmlParseStatus::OutOfMemory, s);
                        cursor->value = parsed_pcdata;
                        merged_pcdata = parsed_pcdata;
                        cursor = prev_cursor;
                    }

                    if (!*s) break;
                } else {
                    while (*s != 0 && *s != '<') ++s;
                    if (!*s) break;
                    ++s;
                }

                goto LOC_TAG;
            }
        }

        if (cursor != root) return fail(XmlParseStatus::EndElementMismatch, s);
        return s;
    }

    static char *parse_skip_bom(char *s) noexcept {
        return (static_cast<u8>(s[0]) == 0xefu && static_cast<u8>(s[1]) == 0xbbu && static_cast<u8>(s[2]) == 0xbfu) ? s + 3 : s;
    }

    static bool has_element_node_siblings(XmlNodeStruct *node) noexcept {
        while (node) {
            if (node_type_of(node) == XmlNodeType::Element) return true;
            node = node->next_sibling;
        }
        return false;
    }

    static XmlError parse(char *buffer, usize length, XmlDocumentStruct *xmldoc, XmlNodeStruct *root, u32 optmsk) noexcept {
        if (length == 0) {
            return XmlError{(optmsk & xml_parse::fragment) ? XmlParseStatus::Ok : XmlParseStatus::NoDocumentElement, 0, XmlEncoding::Auto};
        }

        XmlNodeStruct *last_root_child = root->first_child ? root->first_child->prev_sibling_c : nullptr;

        XmlParser parser(static_cast<XmlAllocator *>(xmldoc));

        const char endch = buffer[length - 1];
        buffer[length - 1] = 0;

        char *buffer_data = parse_skip_bom(buffer);
        parser.parse_tree(buffer_data, root, optmsk, endch);

        XmlError result{parser.error_status, parser.error_offset ? static_cast<usize>(parser.error_offset - buffer) : 0u,
                        XmlEncoding::Auto};
        detail::debug_assert(result.offset <= length);

        if (result.status == XmlParseStatus::Ok) {
            if (endch == '<') {
                return XmlError{XmlParseStatus::UnrecognizedTag, length - 1, XmlEncoding::Auto};
            }

            XmlNodeStruct *first_root_child_parsed = last_root_child ? last_root_child->next_sibling : root->first_child;
            if (!(optmsk & xml_parse::fragment) && !has_element_node_siblings(first_root_child_parsed)) {
                return XmlError{XmlParseStatus::NoDocumentElement, length - 1, XmlEncoding::Auto};
            }
        } else {
            if (result.offset > 0 && result.offset == length - 1 && endch == 0) {
                result.offset--;
            }
        }

        return result;
    }
};

// Output encoding and buffered writer
XmlEncoding get_write_encoding(XmlEncoding encoding) noexcept {
    if (encoding == XmlEncoding::Utf16) return is_little_endian() ? XmlEncoding::Utf16Le : XmlEncoding::Utf16Be;
    if (encoding == XmlEncoding::Utf32) return is_little_endian() ? XmlEncoding::Utf32Le : XmlEncoding::Utf32Be;
    if (encoding != XmlEncoding::Auto) return encoding;
    return XmlEncoding::Utf8;
}

template <class D, class T>
usize convert_buffer_output_generic(typename T::value_type dest, const char *data, usize length, D, T) noexcept {
    typename T::value_type end = D::process(reinterpret_cast<const typename D::type *>(data), length, dest, T());
    return static_cast<usize>(end - dest) * sizeof(*dest);
}

template <class D, class T>
usize convert_buffer_output_generic(typename T::value_type dest, const char *data, usize length, D, T, bool opt_swap) noexcept {
    typename T::value_type end = D::process(reinterpret_cast<const typename D::type *>(data), length, dest, T());
    if (opt_swap) {
        for (typename T::value_type i = dest; i != end; ++i) *i = endian_swap(*i);
    }
    return static_cast<usize>(end - dest) * sizeof(*dest);
}

usize get_valid_length(const char *data, usize length) noexcept {
    if (length < 5) return 0;
    for (usize i = 1; i <= 4; ++i) {
        const u8 ch = static_cast<u8>(data[length - i]);
        if ((ch & 0xc0u) != 0x80u) return length - i;
    }
    return length;
}

usize convert_buffer_output(u8 *r_u8, u16 *r_u16, u32 *r_u32, const char *data, usize length, XmlEncoding encoding) noexcept {
    if (encoding == XmlEncoding::Utf16Be || encoding == XmlEncoding::Utf16Le) {
        const XmlEncoding native_enc = is_little_endian() ? XmlEncoding::Utf16Le : XmlEncoding::Utf16Be;
        return convert_buffer_output_generic(r_u16, data, length, Utf8Decoder(), Utf16Writer(), native_enc != encoding);
    }
    if (encoding == XmlEncoding::Utf32Be || encoding == XmlEncoding::Utf32Le) {
        const XmlEncoding native_enc = is_little_endian() ? XmlEncoding::Utf32Le : XmlEncoding::Utf32Be;
        return convert_buffer_output_generic(r_u32, data, length, Utf8Decoder(), Utf32Writer(), native_enc != encoding);
    }
    if (encoding == XmlEncoding::Latin1) {
        return convert_buffer_output_generic(r_u8, data, length, Utf8Decoder(), Latin1Writer());
    }
    detail::debug_assert(false);
    return 0;
}

struct XmlWriterSink {
    XmlWriter &writer;

    void write(const void *data, usize size) const noexcept { writer.write(Span<const u8>(static_cast<const u8 *>(data), size)); }
};

struct FnRefSink {
    FnRef<void(Span<const u8>)> sink;

    void write(const void *data, usize size) const { sink(Span<const u8>(static_cast<const u8 *>(data), size)); }
};

struct StrBufSink {
    StrBuf &out;

    void write(const void *data, usize size) const noexcept { out.append(static_cast<const char *>(data), size); }
};

template <class Sink>
class XmlBufferedWriter {
public:
    static constexpr usize kBufCapacityBytes = 10240;
    static constexpr usize kBufCapacity = kBufCapacityBytes / (sizeof(char) + 4);
    static_assert(kBufCapacity >= 8);

    XmlBufferedWriter(Sink sink_, XmlEncoding user_encoding) noexcept
        : sink(sink_), bufsize(0), encoding(get_write_encoding(user_encoding)) {}

    XmlBufferedWriter(const XmlBufferedWriter &) = delete;
    XmlBufferedWriter &operator=(const XmlBufferedWriter &) = delete;

    usize flush() {
        flush(buffer, bufsize);
        bufsize = 0;
        return 0;
    }

    void flush(const char *data, usize size) {
        if (size == 0) return;

        if (encoding == XmlEncoding::Utf8) {
            sink.write(data, size);
        } else {
            const usize result = convert_buffer_output(scratch.data_u8, scratch.data_u16, scratch.data_u32, data, size, encoding);
            detail::debug_assert(result <= sizeof(scratch));
            sink.write(scratch.data_u8, result);
        }
    }

    void write_direct(const char *data, usize length) {
        flush();

        if (length > kBufCapacity) {
            if (encoding == XmlEncoding::Utf8) {
                sink.write(data, length);
                return;
            }
            while (length > kBufCapacity) {
                const usize chunk_size = get_valid_length(data, kBufCapacity);
                detail::debug_assert(chunk_size > 0);
                flush(data, chunk_size);
                data += chunk_size;
                length -= chunk_size;
            }
            bufsize = 0;
        }

        if (length > 0) __builtin_memcpy(buffer + bufsize, data, length);
        bufsize += length;
    }

    void write_buffer(const char *data, usize length) {
        const usize offset = bufsize;
        if (offset + length <= kBufCapacity) {
            if (length > 0) __builtin_memcpy(buffer + offset, data, length);
            bufsize = offset + length;
        } else {
            write_direct(data, length);
        }
    }

    void write_string(const char *data) {
        usize offset = bufsize;
        while (*data && offset < kBufCapacity) buffer[offset++] = *data++;

        if (offset < kBufCapacity) {
            bufsize = offset;
        } else {
            const usize length = offset - bufsize;
            const usize extra = length - get_valid_length(data - length, length);
            bufsize = offset - extra;
            write_direct(data - extra, strlength(data) + extra);
        }
    }

    void write(char d0) {
        usize offset = bufsize;
        if (offset > kBufCapacity - 1) offset = flush();
        buffer[offset] = d0;
        bufsize = offset + 1;
    }

    void write(char d0, char d1) {
        usize offset = bufsize;
        if (offset > kBufCapacity - 2) offset = flush();
        buffer[offset + 0] = d0;
        buffer[offset + 1] = d1;
        bufsize = offset + 2;
    }

    void write(char d0, char d1, char d2) {
        usize offset = bufsize;
        if (offset > kBufCapacity - 3) offset = flush();
        buffer[offset + 0] = d0;
        buffer[offset + 1] = d1;
        buffer[offset + 2] = d2;
        bufsize = offset + 3;
    }

    void write(char d0, char d1, char d2, char d3) {
        usize offset = bufsize;
        if (offset > kBufCapacity - 4) offset = flush();
        buffer[offset + 0] = d0;
        buffer[offset + 1] = d1;
        buffer[offset + 2] = d2;
        buffer[offset + 3] = d3;
        bufsize = offset + 4;
    }

    void write(char d0, char d1, char d2, char d3, char d4) {
        usize offset = bufsize;
        if (offset > kBufCapacity - 5) offset = flush();
        buffer[offset + 0] = d0;
        buffer[offset + 1] = d1;
        buffer[offset + 2] = d2;
        buffer[offset + 3] = d3;
        buffer[offset + 4] = d4;
        bufsize = offset + 5;
    }

    void write(char d0, char d1, char d2, char d3, char d4, char d5) {
        usize offset = bufsize;
        if (offset > kBufCapacity - 6) offset = flush();
        buffer[offset + 0] = d0;
        buffer[offset + 1] = d1;
        buffer[offset + 2] = d2;
        buffer[offset + 3] = d3;
        buffer[offset + 4] = d4;
        buffer[offset + 5] = d5;
        bufsize = offset + 6;
    }

    char buffer[kBufCapacity];

    union {
        u8 data_u8[4 * kBufCapacity];
        u16 data_u16[2 * kBufCapacity];
        u32 data_u32[kBufCapacity];
    } scratch;

    Sink sink;
    usize bufsize;
    XmlEncoding encoding;
};

template <class Sink>
void text_output_escaped(XmlBufferedWriter<Sink> &writer, const char *s, u8 type, u32 flags) {
    while (*s) {
        const char *prev = s;
        scan_while_unroll(s, [type](char ss) noexcept { return !is_chartypex(ss, type); });
        writer.write_buffer(prev, static_cast<usize>(s - prev));

        switch (*s) {
            case 0: break;
            case '&':
                writer.write('&', 'a', 'm', 'p', ';');
                ++s;
                break;
            case '<':
                writer.write('&', 'l', 't', ';');
                ++s;
                break;
            case '>':
                writer.write('&', 'g', 't', ';');
                ++s;
                break;
            case '"':
                if (flags & xml_format::attribute_single_quote)
                    writer.write('"');
                else
                    writer.write('&', 'q', 'u', 'o', 't', ';');
                ++s;
                break;
            case '\'':
                if (flags & xml_format::attribute_single_quote)
                    writer.write('&', 'a', 'p', 'o', 's', ';');
                else
                    writer.write('\'');
                ++s;
                break;
            default: {
                const u32 ch = static_cast<u8>(*s++);
                detail::debug_assert(ch < 32u);
                if (!(flags & xml_format::skip_control_chars)) {
                    writer.write('&', '#', static_cast<char>((ch / 10u) + '0'), static_cast<char>((ch % 10u) + '0'), ';');
                }
                break;
            }
        }
    }
}

template <class Sink>
void text_output(XmlBufferedWriter<Sink> &writer, const char *s, u8 type, u32 flags) {
    if (flags & xml_format::no_escapes)
        writer.write_string(s);
    else
        text_output_escaped(writer, s, type, flags);
}

template <class Sink>
void text_output_cdata(XmlBufferedWriter<Sink> &writer, const char *s) {
    do {
        writer.write('<', '!', '[', 'C', 'D');
        writer.write('A', 'T', 'A', '[');

        const char *prev = s;
        while (*s && !(s[0] == ']' && s[1] == ']' && s[2] == '>')) ++s;
        if (*s) s += 2;

        writer.write_buffer(prev, static_cast<usize>(s - prev));
        writer.write(']', ']', '>');
    } while (*s);
}

template <class Sink>
void text_output_indent(XmlBufferedWriter<Sink> &writer, const char *indent, usize indent_length, u32 depth) {
    switch (indent_length) {
        case 1:
            for (u32 i = 0; i < depth; ++i) writer.write(indent[0]);
            break;
        case 2:
            for (u32 i = 0; i < depth; ++i) writer.write(indent[0], indent[1]);
            break;
        case 3:
            for (u32 i = 0; i < depth; ++i) writer.write(indent[0], indent[1], indent[2]);
            break;
        case 4:
            for (u32 i = 0; i < depth; ++i) writer.write(indent[0], indent[1], indent[2], indent[3]);
            break;
        default:
            for (u32 i = 0; i < depth; ++i) writer.write_buffer(indent, indent_length);
            break;
    }
}

template <class Sink>
void node_output_comment(XmlBufferedWriter<Sink> &writer, const char *s) {
    writer.write('<', '!', '-', '-');
    while (*s) {
        const char *prev = s;
        while (*s && !(s[0] == '-' && (s[1] == '-' || s[1] == 0))) ++s;
        writer.write_buffer(prev, static_cast<usize>(s - prev));
        if (*s) {
            detail::debug_assert(*s == '-');
            writer.write('-', ' ');
            ++s;
        }
    }
    writer.write('-', '-', '>');
}

template <class Sink>
void node_output_pi_value(XmlBufferedWriter<Sink> &writer, const char *s) {
    while (*s) {
        const char *prev = s;
        while (*s && !(s[0] == '?' && s[1] == '>')) ++s;
        writer.write_buffer(prev, static_cast<usize>(s - prev));
        if (*s) {
            detail::debug_assert(s[0] == '?' && s[1] == '>');
            writer.write('?', ' ', '>');
            s += 2;
        }
    }
}

template <class Sink>
void node_output_attributes(XmlBufferedWriter<Sink> &writer, XmlNodeStruct *node, const char *indent, usize indent_length, u32 flags,
                            u32 depth) {
    constexpr const char *default_name = ":anonymous";
    const char enquotation_char = (flags & xml_format::attribute_single_quote) ? '\'' : '"';

    for (XmlAttributeStruct *a = node->first_attribute; a; a = a->next_attribute) {
        if ((flags & (xml_format::indent_attributes | xml_format::raw)) == xml_format::indent_attributes) {
            writer.write('\n');
            text_output_indent(writer, indent, indent_length, depth + 1);
        } else {
            writer.write(' ');
        }

        writer.write_string(a->name ? a->name : default_name);
        writer.write('=', enquotation_char);
        if (a->value) text_output(writer, a->value, ctx_special_attr, flags);
        writer.write(enquotation_char);
    }
}

template <class Sink>
bool node_output_start(XmlBufferedWriter<Sink> &writer, XmlNodeStruct *node, const char *indent, usize indent_length, u32 flags,
                       u32 depth) {
    constexpr const char *default_name = ":anonymous";
    const char *name = node->name ? node->name : default_name;

    writer.write('<');
    writer.write_string(name);

    if (node->first_attribute) node_output_attributes(writer, node, indent, indent_length, flags, depth);

    if (!node->value) {
        if (!node->first_child) {
            if (flags & xml_format::no_empty_element_tags) {
                writer.write('>', '<', '/');
                writer.write_string(name);
                writer.write('>');
                return false;
            }
            if ((flags & xml_format::raw) == 0) writer.write(' ');
            writer.write('/', '>');
            return false;
        }
        writer.write('>');
        return true;
    }

    writer.write('>');
    text_output(writer, node->value, ctx_special_pcdata, flags);

    if (!node->first_child) {
        writer.write('<', '/');
        writer.write_string(name);
        writer.write('>');
        return false;
    }
    return true;
}

template <class Sink>
void node_output_end(XmlBufferedWriter<Sink> &writer, XmlNodeStruct *node) {
    constexpr const char *default_name = ":anonymous";
    const char *name = node->name ? node->name : default_name;

    writer.write('<', '/');
    writer.write_string(name);
    writer.write('>');
}

template <class Sink>
void node_output_simple(XmlBufferedWriter<Sink> &writer, XmlNodeStruct *node, u32 flags) {
    constexpr const char *default_name = ":anonymous";

    switch (node_type_of(node)) {
        case XmlNodeType::Pcdata: text_output(writer, node->value ? node->value : "", ctx_special_pcdata, flags); break;

        case XmlNodeType::Cdata: text_output_cdata(writer, node->value ? node->value : ""); break;

        case XmlNodeType::Comment: node_output_comment(writer, node->value ? node->value : ""); break;

        case XmlNodeType::Pi:
            writer.write('<', '?');
            writer.write_string(node->name ? node->name : default_name);
            if (node->value) {
                writer.write(' ');
                node_output_pi_value(writer, node->value);
            }
            writer.write('?', '>');
            break;

        case XmlNodeType::Declaration:
            writer.write('<', '?');
            writer.write_string(node->name ? node->name : default_name);
            node_output_attributes(writer, node, "", 0, flags | xml_format::raw, 0);
            writer.write('?', '>');
            break;

        case XmlNodeType::Doctype:
            writer.write('<', '!', 'D', 'O', 'C');
            writer.write('T', 'Y', 'P', 'E');
            if (node->value) {
                writer.write(' ');
                writer.write_string(node->value);
            }
            writer.write('>');
            break;

        default: detail::debug_assert(false); break;
    }
}

enum IndentFlags : u32 {
    indent_newline = 1,
    indent_indent = 2,
};

template <class Sink>
void node_output(XmlBufferedWriter<Sink> &writer, XmlNodeStruct *root, StrView indent, u32 flags, u32 depth) {
    const usize indent_length =
        ((flags & (xml_format::indent | xml_format::indent_attributes)) && (flags & xml_format::raw) == 0) ? indent.size() : 0u;
    const char *indent_ptr = indent.data();
    u32 indent_flags = indent_indent;

    XmlNodeStruct *node = root;

    do {
        detail::debug_assert(node != nullptr);

        if (node_type_of(node) == XmlNodeType::Pcdata || node_type_of(node) == XmlNodeType::Cdata) {
            node_output_simple(writer, node, flags);
            indent_flags = 0;
        } else {
            if ((indent_flags & indent_newline) && (flags & xml_format::raw) == 0) writer.write('\n');
            if ((indent_flags & indent_indent) && indent_length) text_output_indent(writer, indent_ptr, indent_length, depth);

            if (node_type_of(node) == XmlNodeType::Element) {
                indent_flags = indent_newline | indent_indent;
                if (node_output_start(writer, node, indent_ptr, indent_length, flags, depth)) {
                    if (node->value) indent_flags = 0;
                    node = node->first_child;
                    depth++;
                    continue;
                }
            } else if (node_type_of(node) == XmlNodeType::Document) {
                indent_flags = indent_indent;
                if (node->first_child) {
                    node = node->first_child;
                    continue;
                }
            } else {
                node_output_simple(writer, node, flags);
                indent_flags = indent_newline | indent_indent;
            }
        }

        while (node != root) {
            if (node->next_sibling) {
                node = node->next_sibling;
                break;
            }

            node = node->parent;

            if (node_type_of(node) == XmlNodeType::Element) {
                depth--;
                if ((indent_flags & indent_newline) && (flags & xml_format::raw) == 0) writer.write('\n');
                if ((indent_flags & indent_indent) && indent_length) text_output_indent(writer, indent_ptr, indent_length, depth);
                node_output_end(writer, node);
                indent_flags = indent_newline | indent_indent;
            }
        }
    } while (node != root);

    if ((indent_flags & indent_newline) && (flags & xml_format::raw) == 0) writer.write('\n');
}

bool has_declaration(XmlNodeStruct *node) noexcept {
    for (XmlNodeStruct *child = node->first_child; child; child = child->next_sibling) {
        const XmlNodeType t = node_type_of(child);
        if (t == XmlNodeType::Declaration) return true;
        if (t == XmlNodeType::Element) return false;
    }
    return false;
}

template <class Sink>
void save_document_impl(Sink sink, XmlNodeStruct *root, StrView indent, u32 flags, XmlEncoding encoding) {
    XmlBufferedWriter<Sink> buffered_writer(sink, encoding);

    if ((flags & xml_format::write_bom) && buffered_writer.encoding != XmlEncoding::Latin1) {
        buffered_writer.write('\xef', '\xbb', '\xbf');
    }

    if (!(flags & xml_format::no_declaration) && !has_declaration(root)) {
        buffered_writer.write_string("<?xml version=\"1.0\"");
        if (buffered_writer.encoding == XmlEncoding::Latin1) buffered_writer.write_string(" encoding=\"ISO-8859-1\"");
        buffered_writer.write('?', '>');
        if (!(flags & xml_format::raw)) buffered_writer.write('\n');
    }

    node_output(buffered_writer, root, indent, flags, 0);
    buffered_writer.flush();
}

template <class Sink>
void print_node_impl(Sink sink, XmlNodeStruct *root, StrView indent, u32 flags, XmlEncoding encoding, u32 depth) {
    if (!root) return;
    XmlBufferedWriter<Sink> buffered_writer(sink, encoding);
    node_output(buffered_writer, root, indent, flags, depth);
    buffered_writer.flush();
}

// Validation and copy helpers
bool is_attribute_of(XmlAttributeStruct *attr, XmlNodeStruct *node) noexcept {
    for (XmlAttributeStruct *a = node->first_attribute; a; a = a->next_attribute) {
        if (a == attr) return true;
    }
    return false;
}

bool allow_insert_attribute(XmlNodeType parent) noexcept { return parent == XmlNodeType::Element || parent == XmlNodeType::Declaration; }

bool allow_insert_child(XmlNodeType parent, XmlNodeType child) noexcept {
    if (parent != XmlNodeType::Document && parent != XmlNodeType::Element) return false;
    if (child == XmlNodeType::Document || child == XmlNodeType::Null) return false;
    if (parent != XmlNodeType::Document && (child == XmlNodeType::Declaration || child == XmlNodeType::Doctype)) return false;
    return true;
}

bool allow_move(XmlNode parent, XmlNode child) noexcept {
    if (!allow_insert_child(parent.type(), child.type())) return false;
    if (parent.root() != child.root()) return false;
    XmlNode cur = parent;
    while (cur) {
        if (cur == child) return false;
        cur = cur.parent();
    }
    return true;
}

void node_copy_string(char *&dest, uptr &header, uptr header_mask, char *source, uptr &source_header, XmlAllocator *alloc) noexcept {
    detail::debug_assert(!dest && (header & header_mask) == 0);
    if (source) {
        if (alloc && (source_header & header_mask) == 0) {
            dest = source;
            header |= detail::kXmlPageContentsSharedMask;
            source_header |= detail::kXmlPageContentsSharedMask;
        } else {
            strcpy_insitu(dest, header, header_mask, source, strlength(source));
        }
    }
}

void node_copy_contents(XmlNodeStruct *dn, XmlNodeStruct *sn, XmlAllocator *shared_alloc) noexcept {
    node_copy_string(dn->name, dn->header, detail::kXmlPageNameAllocatedMask, sn->name, sn->header, shared_alloc);
    node_copy_string(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, sn->value, sn->header, shared_alloc);

    for (XmlAttributeStruct *sa = sn->first_attribute; sa; sa = sa->next_attribute) {
        XmlAttributeStruct *da = append_new_attribute(dn, get_allocator(dn));
        if (da) {
            node_copy_string(da->name, da->header, detail::kXmlPageNameAllocatedMask, sa->name, sa->header, shared_alloc);
            node_copy_string(da->value, da->header, detail::kXmlPageValueAllocatedMask, sa->value, sa->header, shared_alloc);
        }
    }
}

void node_copy_tree(XmlNodeStruct *dn, XmlNodeStruct *sn) noexcept {
    XmlAllocator &alloc = get_allocator(dn);
    XmlAllocator *shared_alloc = (&alloc == &get_allocator(sn)) ? &alloc : nullptr;

    node_copy_contents(dn, sn, shared_alloc);

    XmlNodeStruct *dit = dn;
    XmlNodeStruct *sit = sn->first_child;

    while (sit && sit != sn) {
        detail::debug_assert(dit != nullptr);

        if (sit != dn) {
            XmlNodeStruct *copy = append_new_node(dit, alloc, node_type_of(sit));
            if (copy) {
                node_copy_contents(copy, sit, shared_alloc);
                if (sit->first_child) {
                    dit = copy;
                    sit = sit->first_child;
                    continue;
                }
            }
        }

        do {
            if (sit->next_sibling) {
                sit = sit->next_sibling;
                break;
            }
            sit = sit->parent;
            dit = dit->parent;
            detail::debug_assert(sit == sn || dit != nullptr);
        } while (sit != sn);
    }

    detail::debug_assert(!sit || dit == dn->parent);
}

void node_copy_attribute(XmlAttributeStruct *da, XmlAttributeStruct *sa) noexcept {
    XmlAllocator &alloc = get_allocator(da);
    XmlAllocator *shared_alloc = (&alloc == &get_allocator(sa)) ? &alloc : nullptr;

    node_copy_string(da->name, da->header, detail::kXmlPageNameAllocatedMask, sa->name, sa->header, shared_alloc);
    node_copy_string(da->value, da->header, detail::kXmlPageValueAllocatedMask, sa->value, sa->header, shared_alloc);
}

inline bool is_text_node(const XmlNodeStruct *node) noexcept {
    const XmlNodeType t = node_type_of(node);
    return t == XmlNodeType::Pcdata || t == XmlNodeType::Cdata;
}

// Value parsing/formatting (zero-STL, locale-independent)
template <class U>
[[clang::no_sanitize("unsigned-integer-overflow")]] U string_to_integer(const char *value, U minv, U maxv) noexcept {
    U result = 0;
    const char *s = value;

    while (is_chartype(*s, ct_space)) s++;

    const bool negative = (*s == '-');
    s += (*s == '+' || *s == '-');

    bool overflow = false;

    if (s[0] == '0' && (s[1] | ' ') == 'x') {
        s += 2;
        while (*s == '0') s++;
        const char *start = s;

        for (;;) {
            if (static_cast<u32>(*s - '0') < 10u)
                result = result * 16u + static_cast<U>(*s - '0');
            else if (static_cast<u32>((*s | ' ') - 'a') < 6u)
                result = result * 16u + static_cast<U>((*s | ' ') - 'a' + 10);
            else
                break;
            s++;
        }

        const usize digits = static_cast<usize>(s - start);
        overflow = digits > sizeof(U) * 2;
    } else {
        while (*s == '0') s++;
        const char *start = s;

        for (;;) {
            if (static_cast<u32>(*s - '0') < 10u)
                result = result * 10u + static_cast<U>(*s - '0');
            else
                break;
            s++;
        }

        const usize digits = static_cast<usize>(s - start);
        static_assert(sizeof(U) == 8 || sizeof(U) == 4);

        constexpr usize max_digits10 = sizeof(U) == 8 ? 20 : 10;
        constexpr char max_lead = sizeof(U) == 8 ? '1' : '4';
        constexpr usize high_bit = sizeof(U) * 8 - 1;

        overflow =
            digits >= max_digits10 && !(digits == max_digits10 && (*start < max_lead || (*start == max_lead && (result >> high_bit))));
    }

    if (negative) {
        return (overflow || result > static_cast<U>(0) - minv) ? minv : static_cast<U>(0) - result;
    }
    return (overflow || result > maxv) ? maxv : result;
}

i32 get_value_int(const char *value) noexcept {
    constexpr u32 kMin = static_cast<u32>(Limits<i32>::min());
    constexpr u32 kMax = static_cast<u32>(Limits<i32>::max());
    return static_cast<i32>(string_to_integer<u32>(value, kMin, kMax));
}

u32 get_value_uint(const char *value) noexcept { return string_to_integer<u32>(value, 0u, Limits<u32>::max()); }

i64 get_value_i64(const char *value) noexcept {
    constexpr u64 kMin = static_cast<u64>(Limits<i64>::min());
    constexpr u64 kMax = static_cast<u64>(Limits<i64>::max());
    return static_cast<i64>(string_to_integer<u64>(value, kMin, kMax));
}

u64 get_value_u64(const char *value) noexcept { return string_to_integer<u64>(value, 0u, Limits<u64>::max()); }

f64 get_value_double(const char *value) noexcept {
    const char *s = value;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || *s == '\v' || *s == '\f') ++s;

    bool neg = false;
    if (*s == '-') {
        neg = true;
        ++s;
    } else if (*s == '+') {
        ++s;
    }

    // Handle inf / infinity / nan (matching strtod)
    if ((s[0] | ' ') == 'i' && (s[1] | ' ') == 'n' && (s[2] | ' ') == 'f') {
        const f64 inf = __builtin_huge_val();
        return neg ? -inf : inf;
    }
    if ((s[0] | ' ') == 'n' && (s[1] | ' ') == 'a' && (s[2] | ' ') == 'n') {
        const f64 nan_v = __builtin_nan("");
        return neg ? -nan_v : nan_v;
    }

    // Handle 0x hex float
    if (s[0] == '0' && (s[1] | ' ') == 'x') {
        const StrView hex_sv(s + 2);
        auto res = from_chars_hex_prefix<f64>(hex_sv);
        if (res) return neg ? -res->value : res->value;
        if (res.error() == ParseNumError::Overflow) return neg ? -__builtin_huge_val() : __builtin_huge_val();
        if (res.error() == ParseNumError::Underflow) return neg ? -0.0 : 0.0;
        // Fallback: "0x" with non-hex after it parses as 0.0 in strtod
        return neg ? -0.0 : 0.0;
    }

    const StrView sv(s);
    auto res = from_chars_prefix<f64>(sv);
    if (res) return neg ? -res->value : res->value;
    if (res.error() == ParseNumError::Overflow) return neg ? -__builtin_huge_val() : __builtin_huge_val();
    if (res.error() == ParseNumError::Underflow) return neg ? -0.0 : 0.0;
    return 0.0;
}

f32 get_value_float(const char *value) noexcept { return static_cast<f32>(get_value_double(value)); }

bool get_value_bool(const char *value) noexcept {
    const char first = *value;
    return first == '1' || first == 't' || first == 'T' || first == 'y' || first == 'Y';
}

template <class U>
[[clang::no_sanitize("unsigned-integer-overflow")]] char *integer_to_string(char *begin, char *end, U value, bool negative) noexcept {
    char *result = end - 1;
    U rest = negative ? static_cast<U>(0) - value : value;
    do {
        *result-- = static_cast<char>('0' + (rest % 10u));
        rest /= 10u;
    } while (rest);

    detail::debug_assert(result >= begin);
    (void) begin;
    *result = '-';
    return result + !negative;
}

template <class U>
bool set_value_integer(char *&dest, uptr &header, uptr header_mask, U value, bool negative) noexcept {
    char buf[64];
    char *end = buf + sizeof(buf);
    char *begin = integer_to_string(buf, end, value, negative);
    return strcpy_insitu(dest, header, header_mask, begin, static_cast<usize>(end - begin));
}

bool set_value_float(char *&dest, uptr &header, uptr header_mask, f64 value, i32 precision) noexcept {
    const i32 prec = precision < 0 ? 6 : precision;
    char buf[128];
    if (auto formatted = to_chars(Span<char>(buf, sizeof(buf)), value, FloatFormat::General, prec)) {
        return strcpy_insitu(dest, header, header_mask, formatted->data(), formatted->size());
    }
    StrBuf sb;
    detail::append_chars_f64_fmt(sb, value, FloatFormat::General, prec);
    const StrView sv = sb.view();
    return strcpy_insitu(dest, header, header_mask, sv.data(), sv.size());
}

bool set_value_bool(char *&dest, uptr &header, uptr header_mask, bool value) noexcept {
    return strcpy_insitu(dest, header, header_mask, value ? "true" : "false", value ? 4u : 5u);
}

Expected<XmlEncoding, XmlError> load_buffer_impl(XmlDocumentStruct *doc, XmlNodeStruct *root, void *contents, usize size, u32 options,
                                                 XmlEncoding encoding, bool is_mutable, char **out_buffer, usize *out_alloc_size) noexcept {
    if (!contents && size) {
        return Unexpected(XmlError{XmlParseStatus::IoError, 0, XmlEncoding::Auto});
    }

    const XmlEncoding buffer_encoding = get_buffer_encoding(encoding, contents, size);

    char *buffer = nullptr;
    usize length = 0;
    usize alloc_size = 0;

    if (!convert_buffer(buffer, length, alloc_size, buffer_encoding, contents, size, is_mutable)) {
        return Unexpected(XmlError{XmlParseStatus::OutOfMemory, 0, buffer_encoding});
    }

    if (buffer != contents) {
        *out_buffer = buffer;
        *out_alloc_size = alloc_size;
    }

    doc->buffer = buffer;

    XmlError res = XmlParser::parse(buffer, length, doc, root, options);
    res.encoding = buffer_encoding;

    if (res.status != XmlParseStatus::Ok) {
        return Unexpected(res);
    }
    return buffer_encoding;
}

struct NameNullSentry {
    XmlNodeStruct *node;
    char *name;

    explicit NameNullSentry(XmlNodeStruct *node_) noexcept : node(node_), name(node_->name) { node->name = nullptr; }

    ~NameNullSentry() noexcept { node->name = name; }
};

} // namespace

// ---------------------------------------------------------------------------
// Public API implementations
// ---------------------------------------------------------------------------

StrView xml_parse_status_message(XmlParseStatus status) noexcept {
    switch (status) {
        case XmlParseStatus::Ok: return "No error";
        case XmlParseStatus::IoError: return "Error reading from buffer";
        case XmlParseStatus::OutOfMemory: return "Could not allocate memory";
        case XmlParseStatus::InternalError: return "Internal error occurred";
        case XmlParseStatus::UnrecognizedTag: return "Could not determine tag type";
        case XmlParseStatus::BadPi: return "Error parsing document declaration/processing instruction";
        case XmlParseStatus::BadComment: return "Error parsing comment";
        case XmlParseStatus::BadCdata: return "Error parsing CDATA section";
        case XmlParseStatus::BadDoctype: return "Error parsing document type declaration";
        case XmlParseStatus::BadPcdata: return "Error parsing PCDATA section";
        case XmlParseStatus::BadStartElement: return "Error parsing start element tag";
        case XmlParseStatus::BadAttribute: return "Error parsing element attribute";
        case XmlParseStatus::BadEndElement: return "Error parsing end element tag";
        case XmlParseStatus::EndElementMismatch: return "Start-end tags mismatch";
        case XmlParseStatus::AppendInvalidRoot: return "Unable to append nodes: root is not an element or document";
        case XmlParseStatus::NoDocumentElement: return "No document element found";
    }
    return "Unknown error";
}

String format_xml_error(const XmlError &err, StrView input) noexcept {
    if (err.status == XmlParseStatus::Ok) return String("No error");
    if (input.empty()) {
        return loia::format("xml error at byte {}: {}", err.offset, err.message());
    }
    const usize limit = err.offset < input.size() ? err.offset : input.size();
    usize line = 1;
    usize col = 1;
    for (usize i = 0; i < limit; ++i) {
        if (input[i] == '\n') {
            ++line;
            col = 1;
        } else {
            ++col;
        }
    }
    return loia::format("xml error at byte {} (line {}, col {}): {}", err.offset, line, col, err.message());
}

// --- XmlAttribute ---

const char *XmlAttribute::name_cstr() const noexcept {
    if (!attr_) return "";
    return attr_->name ? attr_->name : "";
}

const char *XmlAttribute::value_cstr() const noexcept {
    if (!attr_) return "";
    return attr_->value ? attr_->value : "";
}

StrView XmlAttribute::name() const noexcept {
    if (!attr_ || !attr_->name) return {};
    return StrView(attr_->name);
}

StrView XmlAttribute::value() const noexcept {
    if (!attr_ || !attr_->value) return {};
    return StrView(attr_->value);
}

StrView XmlAttribute::as_string(StrView def) const noexcept {
    if (!attr_ || !attr_->value) return def;
    return StrView(attr_->value);
}

i32 XmlAttribute::as_int(i32 def) const noexcept {
    if (!attr_ || !attr_->value) return def;
    return get_value_int(attr_->value);
}

u32 XmlAttribute::as_uint(u32 def) const noexcept {
    if (!attr_ || !attr_->value) return def;
    return get_value_uint(attr_->value);
}

i64 XmlAttribute::as_i64(i64 def) const noexcept {
    if (!attr_ || !attr_->value) return def;
    return get_value_i64(attr_->value);
}

u64 XmlAttribute::as_u64(u64 def) const noexcept {
    if (!attr_ || !attr_->value) return def;
    return get_value_u64(attr_->value);
}

f64 XmlAttribute::as_double(f64 def) const noexcept {
    if (!attr_ || !attr_->value) return def;
    return get_value_double(attr_->value);
}

f32 XmlAttribute::as_float(f32 def) const noexcept {
    if (!attr_ || !attr_->value) return def;
    return get_value_float(attr_->value);
}

bool XmlAttribute::as_bool(bool def) const noexcept {
    if (!attr_ || !attr_->value) return def;
    return get_value_bool(attr_->value);
}

bool XmlAttribute::set_name(StrView rhs) noexcept {
    if (!attr_) return false;
    return strcpy_insitu(attr_->name, attr_->header, detail::kXmlPageNameAllocatedMask, rhs.data(), rhs.size());
}

bool XmlAttribute::set_value(StrView rhs) noexcept {
    if (!attr_) return false;
    return strcpy_insitu(attr_->value, attr_->header, detail::kXmlPageValueAllocatedMask, rhs.data(), rhs.size());
}

bool XmlAttribute::set_value(i32 rhs) noexcept {
    if (!attr_) return false;
    return set_value_integer<u32>(attr_->value, attr_->header, detail::kXmlPageValueAllocatedMask, static_cast<u32>(rhs), rhs < 0);
}

bool XmlAttribute::set_value(u32 rhs) noexcept {
    if (!attr_) return false;
    return set_value_integer<u32>(attr_->value, attr_->header, detail::kXmlPageValueAllocatedMask, rhs, false);
}

bool XmlAttribute::set_value(i64 rhs) noexcept {
    if (!attr_) return false;
    return set_value_integer<u64>(attr_->value, attr_->header, detail::kXmlPageValueAllocatedMask, static_cast<u64>(rhs), rhs < 0);
}

bool XmlAttribute::set_value(u64 rhs) noexcept {
    if (!attr_) return false;
    return set_value_integer<u64>(attr_->value, attr_->header, detail::kXmlPageValueAllocatedMask, rhs, false);
}

bool XmlAttribute::set_value(f64 rhs) noexcept { return set_value(rhs, kXmlDefaultDoublePrecision); }

bool XmlAttribute::set_value(f64 rhs, i32 precision) noexcept {
    if (!attr_) return false;
    return set_value_float(attr_->value, attr_->header, detail::kXmlPageValueAllocatedMask, rhs, precision);
}

bool XmlAttribute::set_value(f32 rhs) noexcept { return set_value(rhs, kXmlDefaultFloatPrecision); }

bool XmlAttribute::set_value(f32 rhs, i32 precision) noexcept {
    if (!attr_) return false;
    return set_value_float(attr_->value, attr_->header, detail::kXmlPageValueAllocatedMask, static_cast<f64>(rhs), precision);
}

bool XmlAttribute::set_value(bool rhs) noexcept {
    if (!attr_) return false;
    return set_value_bool(attr_->value, attr_->header, detail::kXmlPageValueAllocatedMask, rhs);
}

XmlAttribute XmlAttribute::next_attribute() const noexcept { return attr_ ? XmlAttribute(attr_->next_attribute) : XmlAttribute(); }

XmlAttribute XmlAttribute::previous_attribute() const noexcept {
    if (!attr_) return XmlAttribute();
    XmlAttributeStruct *prev = attr_->prev_attribute_c;
    return prev->next_attribute ? XmlAttribute(prev) : XmlAttribute();
}

usize XmlAttribute::hash_value() const noexcept { return reinterpret_cast<uptr>(attr_) / sizeof(XmlAttributeStruct); }

// --- XmlText ---

XmlNodeStruct *XmlText::data_node() const noexcept {
    if (!root_ || is_text_node(root_)) return root_;
    if (node_type_of(root_) == XmlNodeType::Element && root_->value) return root_;
    for (XmlNodeStruct *node = root_->first_child; node; node = node->next_sibling) {
        if (is_text_node(node)) return node;
    }
    return nullptr;
}

XmlNodeStruct *XmlText::data_node_new() noexcept {
    if (XmlNodeStruct *d = data_node()) return d;
    return XmlNode(root_).append_child(XmlNodeType::Pcdata).internal_object();
}

const char *XmlText::get_cstr() const noexcept {
    XmlNodeStruct *d = data_node();
    if (!d || !d->value) return "";
    return d->value;
}

StrView XmlText::get() const noexcept {
    XmlNodeStruct *d = data_node();
    if (!d || !d->value) return {};
    return StrView(d->value);
}

StrView XmlText::as_string(StrView def) const noexcept {
    XmlNodeStruct *d = data_node();
    if (!d || !d->value) return def;
    return StrView(d->value);
}

i32 XmlText::as_int(i32 def) const noexcept {
    XmlNodeStruct *d = data_node();
    return (d && d->value) ? get_value_int(d->value) : def;
}

u32 XmlText::as_uint(u32 def) const noexcept {
    XmlNodeStruct *d = data_node();
    return (d && d->value) ? get_value_uint(d->value) : def;
}

i64 XmlText::as_i64(i64 def) const noexcept {
    XmlNodeStruct *d = data_node();
    return (d && d->value) ? get_value_i64(d->value) : def;
}

u64 XmlText::as_u64(u64 def) const noexcept {
    XmlNodeStruct *d = data_node();
    return (d && d->value) ? get_value_u64(d->value) : def;
}

f64 XmlText::as_double(f64 def) const noexcept {
    XmlNodeStruct *d = data_node();
    return (d && d->value) ? get_value_double(d->value) : def;
}

f32 XmlText::as_float(f32 def) const noexcept {
    XmlNodeStruct *d = data_node();
    return (d && d->value) ? get_value_float(d->value) : def;
}

bool XmlText::as_bool(bool def) const noexcept {
    XmlNodeStruct *d = data_node();
    return (d && d->value) ? get_value_bool(d->value) : def;
}

bool XmlText::set(StrView rhs) noexcept {
    XmlNodeStruct *dn = data_node_new();
    return dn ? strcpy_insitu(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, rhs.data(), rhs.size()) : false;
}

bool XmlText::set(i32 rhs) noexcept {
    XmlNodeStruct *dn = data_node_new();
    return dn ? set_value_integer<u32>(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, static_cast<u32>(rhs), rhs < 0) : false;
}

bool XmlText::set(u32 rhs) noexcept {
    XmlNodeStruct *dn = data_node_new();
    return dn ? set_value_integer<u32>(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, rhs, false) : false;
}

bool XmlText::set(i64 rhs) noexcept {
    XmlNodeStruct *dn = data_node_new();
    return dn ? set_value_integer<u64>(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, static_cast<u64>(rhs), rhs < 0) : false;
}

bool XmlText::set(u64 rhs) noexcept {
    XmlNodeStruct *dn = data_node_new();
    return dn ? set_value_integer<u64>(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, rhs, false) : false;
}

bool XmlText::set(f64 rhs) noexcept { return set(rhs, kXmlDefaultDoublePrecision); }

bool XmlText::set(f64 rhs, i32 precision) noexcept {
    XmlNodeStruct *dn = data_node_new();
    return dn ? set_value_float(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, rhs, precision) : false;
}

bool XmlText::set(f32 rhs) noexcept { return set(rhs, kXmlDefaultFloatPrecision); }

bool XmlText::set(f32 rhs, i32 precision) noexcept {
    XmlNodeStruct *dn = data_node_new();
    return dn ? set_value_float(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, static_cast<f64>(rhs), precision) : false;
}

bool XmlText::set(bool rhs) noexcept {
    XmlNodeStruct *dn = data_node_new();
    return dn ? set_value_bool(dn->value, dn->header, detail::kXmlPageValueAllocatedMask, rhs) : false;
}

// --- XmlNode ---

XmlNodeType XmlNode::type() const noexcept { return root_ ? node_type_of(root_) : XmlNodeType::Null; }

const char *XmlNode::name_cstr() const noexcept {
    if (!root_) return "";
    return root_->name ? root_->name : "";
}

const char *XmlNode::value_cstr() const noexcept {
    if (!root_) return "";
    return root_->value ? root_->value : "";
}

StrView XmlNode::name() const noexcept {
    if (!root_ || !root_->name) return {};
    return StrView(root_->name);
}

StrView XmlNode::value() const noexcept {
    if (!root_ || !root_->value) return {};
    return StrView(root_->value);
}

XmlAttribute XmlNode::first_attribute() const noexcept { return root_ ? XmlAttribute(root_->first_attribute) : XmlAttribute(); }

XmlAttribute XmlNode::last_attribute() const noexcept {
    if (!root_) return XmlAttribute();
    XmlAttributeStruct *first = root_->first_attribute;
    return first ? XmlAttribute(first->prev_attribute_c) : XmlAttribute();
}

XmlNode XmlNode::first_child() const noexcept { return root_ ? XmlNode(root_->first_child) : XmlNode(); }

XmlNode XmlNode::last_child() const noexcept {
    if (!root_) return XmlNode();
    XmlNodeStruct *first = root_->first_child;
    return first ? XmlNode(first->prev_sibling_c) : XmlNode();
}

XmlNode XmlNode::next_sibling() const noexcept { return root_ ? XmlNode(root_->next_sibling) : XmlNode(); }

XmlNode XmlNode::previous_sibling() const noexcept {
    if (!root_) return XmlNode();
    XmlNodeStruct *prev = root_->prev_sibling_c;
    return prev->next_sibling ? XmlNode(prev) : XmlNode();
}

XmlNode XmlNode::parent() const noexcept { return root_ ? XmlNode(root_->parent) : XmlNode(); }

XmlNode XmlNode::root() const noexcept { return root_ ? XmlNode(&get_document(root_)) : XmlNode(); }

XmlNode XmlNode::child(StrView name_) const noexcept {
    if (!root_) return XmlNode();
    for (XmlNodeStruct *i = root_->first_child; i; i = i->next_sibling) {
        if (i->name && strview_equal(name_, i->name)) return XmlNode(i);
    }
    return XmlNode();
}

XmlAttribute XmlNode::attribute(StrView name_) const noexcept {
    if (!root_) return XmlAttribute();
    for (XmlAttributeStruct *i = root_->first_attribute; i; i = i->next_attribute) {
        if (i->name && strview_equal(name_, i->name)) return XmlAttribute(i);
    }
    return XmlAttribute();
}

XmlAttribute XmlNode::attribute(StrView name_, XmlAttribute &hint_) const noexcept {
    XmlAttributeStruct *hint = hint_.attr_;
    detail::debug_assert(!hint || (root_ && is_attribute_of(hint, root_)));
    if (!root_) return XmlAttribute();

    for (XmlAttributeStruct *i = hint; i; i = i->next_attribute) {
        if (i->name && strview_equal(name_, i->name)) {
            hint_.attr_ = i->next_attribute;
            return XmlAttribute(i);
        }
    }

    for (XmlAttributeStruct *j = root_->first_attribute; j && j != hint; j = j->next_attribute) {
        if (j->name && strview_equal(name_, j->name)) {
            hint_.attr_ = j->next_attribute;
            return XmlAttribute(j);
        }
    }

    return XmlAttribute();
}

XmlNode XmlNode::next_sibling(StrView name_) const noexcept {
    if (!root_) return XmlNode();
    for (XmlNodeStruct *i = root_->next_sibling; i; i = i->next_sibling) {
        if (i->name && strview_equal(name_, i->name)) return XmlNode(i);
    }
    return XmlNode();
}

XmlNode XmlNode::previous_sibling(StrView name_) const noexcept {
    if (!root_) return XmlNode();
    for (XmlNodeStruct *i = root_->prev_sibling_c; i->next_sibling; i = i->prev_sibling_c) {
        if (i->name && strview_equal(name_, i->name)) return XmlNode(i);
    }
    return XmlNode();
}

StrView XmlNode::child_value() const noexcept {
    if (!root_) return {};
    if (node_type_of(root_) == XmlNodeType::Element && root_->value) return StrView(root_->value);
    for (XmlNodeStruct *i = root_->first_child; i; i = i->next_sibling) {
        if (is_text_node(i) && i->value) return StrView(i->value);
    }
    return {};
}

StrView XmlNode::child_value(StrView name_) const noexcept { return child(name_).child_value(); }

bool XmlNode::set_name(StrView rhs) noexcept {
    const XmlNodeType t = type();
    if (t != XmlNodeType::Element && t != XmlNodeType::Pi && t != XmlNodeType::Declaration) return false;
    return strcpy_insitu(root_->name, root_->header, detail::kXmlPageNameAllocatedMask, rhs.data(), rhs.size());
}

bool XmlNode::set_value(StrView rhs) noexcept {
    const XmlNodeType t = type();
    if (t != XmlNodeType::Pcdata && t != XmlNodeType::Cdata && t != XmlNodeType::Comment && t != XmlNodeType::Pi &&
        t != XmlNodeType::Doctype) {
        return false;
    }
    return strcpy_insitu(root_->value, root_->header, detail::kXmlPageValueAllocatedMask, rhs.data(), rhs.size());
}

XmlAttribute XmlNode::append_attribute(StrView name_) noexcept {
    if (!allow_insert_attribute(type())) return XmlAttribute();
    XmlAttribute a(allocate_attribute(get_allocator(root_)));
    if (!a) return XmlAttribute();
    loia::append_attribute(a.attr_, root_);
    a.set_name(name_);
    return a;
}

XmlAttribute XmlNode::prepend_attribute(StrView name_) noexcept {
    if (!allow_insert_attribute(type())) return XmlAttribute();
    XmlAttribute a(allocate_attribute(get_allocator(root_)));
    if (!a) return XmlAttribute();
    loia::prepend_attribute(a.attr_, root_);
    a.set_name(name_);
    return a;
}

XmlAttribute XmlNode::insert_attribute_after(StrView name_, XmlAttribute attr) noexcept {
    if (!allow_insert_attribute(type())) return XmlAttribute();
    if (!attr || !is_attribute_of(attr.attr_, root_)) return XmlAttribute();
    XmlAttribute a(allocate_attribute(get_allocator(root_)));
    if (!a) return XmlAttribute();
    loia::insert_attribute_after(a.attr_, attr.attr_, root_);
    a.set_name(name_);
    return a;
}

XmlAttribute XmlNode::insert_attribute_before(StrView name_, XmlAttribute attr) noexcept {
    if (!allow_insert_attribute(type())) return XmlAttribute();
    if (!attr || !is_attribute_of(attr.attr_, root_)) return XmlAttribute();
    XmlAttribute a(allocate_attribute(get_allocator(root_)));
    if (!a) return XmlAttribute();
    loia::insert_attribute_before(a.attr_, attr.attr_, root_);
    a.set_name(name_);
    return a;
}

XmlAttribute XmlNode::append_copy(XmlAttribute proto) noexcept {
    if (!proto || !allow_insert_attribute(type())) return XmlAttribute();
    XmlAttribute a(allocate_attribute(get_allocator(root_)));
    if (!a) return XmlAttribute();
    loia::append_attribute(a.attr_, root_);
    node_copy_attribute(a.attr_, proto.attr_);
    return a;
}

XmlAttribute XmlNode::prepend_copy(XmlAttribute proto) noexcept {
    if (!proto || !allow_insert_attribute(type())) return XmlAttribute();
    XmlAttribute a(allocate_attribute(get_allocator(root_)));
    if (!a) return XmlAttribute();
    loia::prepend_attribute(a.attr_, root_);
    node_copy_attribute(a.attr_, proto.attr_);
    return a;
}

XmlAttribute XmlNode::insert_copy_after(XmlAttribute proto, XmlAttribute attr) noexcept {
    if (!proto || !allow_insert_attribute(type())) return XmlAttribute();
    if (!attr || !is_attribute_of(attr.attr_, root_)) return XmlAttribute();
    XmlAttribute a(allocate_attribute(get_allocator(root_)));
    if (!a) return XmlAttribute();
    loia::insert_attribute_after(a.attr_, attr.attr_, root_);
    node_copy_attribute(a.attr_, proto.attr_);
    return a;
}

XmlAttribute XmlNode::insert_copy_before(XmlAttribute proto, XmlAttribute attr) noexcept {
    if (!proto || !allow_insert_attribute(type())) return XmlAttribute();
    if (!attr || !is_attribute_of(attr.attr_, root_)) return XmlAttribute();
    XmlAttribute a(allocate_attribute(get_allocator(root_)));
    if (!a) return XmlAttribute();
    loia::insert_attribute_before(a.attr_, attr.attr_, root_);
    node_copy_attribute(a.attr_, proto.attr_);
    return a;
}

XmlNode XmlNode::append_child(XmlNodeType type_) noexcept {
    if (!allow_insert_child(type(), type_)) return XmlNode();
    XmlNode n(allocate_node(get_allocator(root_), type_));
    if (!n) return XmlNode();
    loia::append_node(n.root_, root_);
    if (type_ == XmlNodeType::Declaration) n.set_name("xml");
    return n;
}

XmlNode XmlNode::prepend_child(XmlNodeType type_) noexcept {
    if (!allow_insert_child(type(), type_)) return XmlNode();
    XmlNode n(allocate_node(get_allocator(root_), type_));
    if (!n) return XmlNode();
    loia::prepend_node(n.root_, root_);
    if (type_ == XmlNodeType::Declaration) n.set_name("xml");
    return n;
}

XmlNode XmlNode::insert_child_before(XmlNodeType type_, XmlNode node) noexcept {
    if (!allow_insert_child(type(), type_)) return XmlNode();
    if (!node.root_ || node.root_->parent != root_) return XmlNode();
    XmlNode n(allocate_node(get_allocator(root_), type_));
    if (!n) return XmlNode();
    loia::insert_node_before(n.root_, node.root_);
    if (type_ == XmlNodeType::Declaration) n.set_name("xml");
    return n;
}

XmlNode XmlNode::insert_child_after(XmlNodeType type_, XmlNode node) noexcept {
    if (!allow_insert_child(type(), type_)) return XmlNode();
    if (!node.root_ || node.root_->parent != root_) return XmlNode();
    XmlNode n(allocate_node(get_allocator(root_), type_));
    if (!n) return XmlNode();
    loia::insert_node_after(n.root_, node.root_);
    if (type_ == XmlNodeType::Declaration) n.set_name("xml");
    return n;
}

XmlNode XmlNode::append_child(StrView name_) noexcept {
    XmlNode result = append_child(XmlNodeType::Element);
    result.set_name(name_);
    return result;
}

XmlNode XmlNode::prepend_child(StrView name_) noexcept {
    XmlNode result = prepend_child(XmlNodeType::Element);
    result.set_name(name_);
    return result;
}

XmlNode XmlNode::insert_child_after(StrView name_, XmlNode node) noexcept {
    XmlNode result = insert_child_after(XmlNodeType::Element, node);
    result.set_name(name_);
    return result;
}

XmlNode XmlNode::insert_child_before(StrView name_, XmlNode node) noexcept {
    XmlNode result = insert_child_before(XmlNodeType::Element, node);
    result.set_name(name_);
    return result;
}

XmlNode XmlNode::append_copy(XmlNode proto) noexcept {
    const XmlNodeType type_ = proto.type();
    if (!allow_insert_child(type(), type_)) return XmlNode();
    XmlNode n(allocate_node(get_allocator(root_), type_));
    if (!n) return XmlNode();
    loia::append_node(n.root_, root_);
    node_copy_tree(n.root_, proto.root_);
    return n;
}

XmlNode XmlNode::prepend_copy(XmlNode proto) noexcept {
    const XmlNodeType type_ = proto.type();
    if (!allow_insert_child(type(), type_)) return XmlNode();
    XmlNode n(allocate_node(get_allocator(root_), type_));
    if (!n) return XmlNode();
    loia::prepend_node(n.root_, root_);
    node_copy_tree(n.root_, proto.root_);
    return n;
}

XmlNode XmlNode::insert_copy_after(XmlNode proto, XmlNode node) noexcept {
    const XmlNodeType type_ = proto.type();
    if (!allow_insert_child(type(), type_)) return XmlNode();
    if (!node.root_ || node.root_->parent != root_) return XmlNode();
    XmlNode n(allocate_node(get_allocator(root_), type_));
    if (!n) return XmlNode();
    loia::insert_node_after(n.root_, node.root_);
    node_copy_tree(n.root_, proto.root_);
    return n;
}

XmlNode XmlNode::insert_copy_before(XmlNode proto, XmlNode node) noexcept {
    const XmlNodeType type_ = proto.type();
    if (!allow_insert_child(type(), type_)) return XmlNode();
    if (!node.root_ || node.root_->parent != root_) return XmlNode();
    XmlNode n(allocate_node(get_allocator(root_), type_));
    if (!n) return XmlNode();
    loia::insert_node_before(n.root_, node.root_);
    node_copy_tree(n.root_, proto.root_);
    return n;
}

XmlNode XmlNode::append_move(XmlNode moved) noexcept {
    if (!allow_move(*this, moved)) return XmlNode();
    get_document(root_).header |= detail::kXmlPageContentsSharedMask;
    loia::remove_node(moved.root_);
    loia::append_node(moved.root_, root_);
    return moved;
}

XmlNode XmlNode::prepend_move(XmlNode moved) noexcept {
    if (!allow_move(*this, moved)) return XmlNode();
    get_document(root_).header |= detail::kXmlPageContentsSharedMask;
    loia::remove_node(moved.root_);
    loia::prepend_node(moved.root_, root_);
    return moved;
}

XmlNode XmlNode::insert_move_after(XmlNode moved, XmlNode node) noexcept {
    if (!allow_move(*this, moved)) return XmlNode();
    if (!node.root_ || node.root_->parent != root_) return XmlNode();
    if (moved.root_ == node.root_) return XmlNode();
    get_document(root_).header |= detail::kXmlPageContentsSharedMask;
    loia::remove_node(moved.root_);
    loia::insert_node_after(moved.root_, node.root_);
    return moved;
}

XmlNode XmlNode::insert_move_before(XmlNode moved, XmlNode node) noexcept {
    if (!allow_move(*this, moved)) return XmlNode();
    if (!node.root_ || node.root_->parent != root_) return XmlNode();
    if (moved.root_ == node.root_) return XmlNode();
    get_document(root_).header |= detail::kXmlPageContentsSharedMask;
    loia::remove_node(moved.root_);
    loia::insert_node_before(moved.root_, node.root_);
    return moved;
}

bool XmlNode::remove_attribute(StrView name_) noexcept { return remove_attribute(attribute(name_)); }

bool XmlNode::remove_attribute(XmlAttribute a) noexcept {
    if (!root_ || !a.attr_ || !is_attribute_of(a.attr_, root_)) return false;
    XmlAllocator &alloc = get_allocator(root_);
    loia::remove_attribute(a.attr_, root_);
    destroy_attribute(a.attr_, alloc);
    return true;
}

bool XmlNode::remove_attributes() noexcept {
    if (!root_) return false;
    XmlAllocator &alloc = get_allocator(root_);
    for (XmlAttributeStruct *attr = root_->first_attribute; attr;) {
        XmlAttributeStruct *next = attr->next_attribute;
        destroy_attribute(attr, alloc);
        attr = next;
    }
    root_->first_attribute = nullptr;
    return true;
}

bool XmlNode::remove_child(StrView name_) noexcept { return remove_child(child(name_)); }

bool XmlNode::remove_child(XmlNode n) noexcept {
    if (!root_ || !n.root_ || n.root_->parent != root_) return false;
    XmlAllocator &alloc = get_allocator(root_);
    loia::remove_node(n.root_);
    destroy_node(n.root_, alloc);
    return true;
}

bool XmlNode::remove_children() noexcept {
    if (!root_) return false;
    XmlAllocator &alloc = get_allocator(root_);
    for (XmlNodeStruct *cur = root_->first_child; cur;) {
        XmlNodeStruct *next = cur->next_sibling;
        destroy_node(cur, alloc);
        cur = next;
    }
    root_->first_child = nullptr;
    return true;
}

Expected<XmlEncoding, XmlError> XmlNode::append_buffer(Span<const u8> input, u32 options, XmlEncoding encoding) noexcept {
    if (!allow_insert_child(type(), XmlNodeType::Element)) {
        return Unexpected(XmlError{XmlParseStatus::AppendInvalidRoot, 0, XmlEncoding::Auto});
    }
    if ((options & xml_parse::merge_pcdata) != 0 && last_child().type() == XmlNodeType::Pcdata) {
        return Unexpected(XmlError{XmlParseStatus::AppendInvalidRoot, 0, XmlEncoding::Auto});
    }

    XmlDocumentStruct *doc = &get_document(root_);
    doc->header |= detail::kXmlPageContentsSharedMask;

    XmlMemoryPage *page = nullptr;
    auto *extra = static_cast<XmlExtraBuffer *>(doc->allocate_memory(sizeof(XmlExtraBuffer), page));
    (void) page;
    if (!extra) return Unexpected(XmlError{XmlParseStatus::OutOfMemory, 0, XmlEncoding::Auto});

    extra->buffer = nullptr;
    extra->alloc_size = 0;
    extra->next = doc->extra_buffers;
    doc->extra_buffers = extra;

    NameNullSentry sentry(root_);
    return load_buffer_impl(doc, root_, const_cast<u8 *>(input.data()), input.size(), options, encoding, false, &extra->buffer,
                            &extra->alloc_size);
}

XmlNode XmlNode::find_descendant(StrView name_) const noexcept {
    return find_node([name_](XmlNode n) noexcept { return n.name() == name_; });
}

Vec<XmlNode> XmlNode::find_descendants(StrView name_) const noexcept {
    return find_nodes([name_](XmlNode n) noexcept { return n.name() == name_; });
}

XmlNode XmlNode::find_child_by_attribute(StrView name_, StrView attr_name, StrView attr_value) const noexcept {
    if (!root_) return XmlNode();
    for (XmlNodeStruct *i = root_->first_child; i; i = i->next_sibling) {
        if (i->name && strview_equal(name_, i->name)) {
            for (XmlAttributeStruct *a = i->first_attribute; a; a = a->next_attribute) {
                if (a->name && strview_equal(attr_name, a->name)) {
                    if (strview_equal(attr_value, a->value ? a->value : "")) return XmlNode(i);
                }
            }
        }
    }
    return XmlNode();
}

XmlNode XmlNode::find_child_by_attribute(StrView attr_name, StrView attr_value) const noexcept {
    if (!root_) return XmlNode();
    for (XmlNodeStruct *i = root_->first_child; i; i = i->next_sibling) {
        for (XmlAttributeStruct *a = i->first_attribute; a; a = a->next_attribute) {
            if (a->name && strview_equal(attr_name, a->name)) {
                if (strview_equal(attr_value, a->value ? a->value : "")) return XmlNode(i);
            }
        }
    }
    return XmlNode();
}

String XmlNode::path(char delimiter) const noexcept {
    if (!root_) return {};

    usize offset = 0;
    for (XmlNodeStruct *i = root_; i; i = i->parent) {
        offset += (i != root_) ? 1u : 0u;
        offset += i->name ? strlength(i->name) : 0u;
    }

    String result = String::repeated('\0', offset);
    char *buf = result.data();

    for (XmlNodeStruct *j = root_; j; j = j->parent) {
        if (j != root_) buf[--offset] = delimiter;
        if (j->name) {
            const usize len = strlength(j->name);
            offset -= len;
            __builtin_memcpy(buf + offset, j->name, len);
        }
    }

    detail::debug_assert(offset == 0);
    return result;
}

XmlNode XmlNode::first_element_by_path(StrView path_, char delimiter) const noexcept {
    XmlNode context = (!path_.empty() && path_[0] == delimiter) ? root() : *this;
    if (!context.root_) return XmlNode();

    usize pos = 0;
    while (pos < path_.size() && path_[pos] == delimiter) ++pos;

    const usize seg_start = pos;
    while (pos < path_.size() && path_[pos] != delimiter) ++pos;
    const usize seg_len = pos - seg_start;

    if (seg_len == 0) return context;

    while (pos < path_.size() && path_[pos] == delimiter) ++pos;
    const StrView next_segment = path_.substr(pos);

    if (seg_len == 1 && path_[seg_start] == '.') {
        return context.first_element_by_path(next_segment, delimiter);
    }
    if (seg_len == 2 && path_[seg_start] == '.' && path_[seg_start + 1] == '.') {
        return context.parent().first_element_by_path(next_segment, delimiter);
    }

    const char *seg_ptr = path_.data() + seg_start;
    for (XmlNodeStruct *j = context.root_->first_child; j; j = j->next_sibling) {
        if (j->name && strequalrange(j->name, seg_ptr, seg_len)) {
            XmlNode subsearch = XmlNode(j).first_element_by_path(next_segment, delimiter);
            if (subsearch) return subsearch;
        }
    }
    return XmlNode();
}

bool XmlNode::traverse(XmlTreeWalker &walker) const {
    walker.depth_ = -1;

    XmlNode arg_begin(root_);
    if (!walker.begin(arg_begin)) return false;

    XmlNodeStruct *cur = root_ ? root_->first_child : nullptr;
    if (cur) {
        ++walker.depth_;
        do {
            XmlNode arg_for_each(cur);
            if (!walker.for_each(arg_for_each)) return false;

            if (cur->first_child) {
                ++walker.depth_;
                cur = cur->first_child;
            } else if (cur->next_sibling) {
                cur = cur->next_sibling;
            } else {
                while (!cur->next_sibling && cur != root_ && cur->parent) {
                    --walker.depth_;
                    cur = cur->parent;
                }
                if (cur != root_) cur = cur->next_sibling;
            }
        } while (cur && cur != root_);
    }

    detail::debug_assert(walker.depth_ == -1);
    XmlNode arg_end(root_);
    return walker.end(arg_end);
}

void XmlNode::print(XmlWriter &writer, StrView indent, u32 flags, XmlEncoding encoding, u32 depth) const noexcept {
    print_node_impl(XmlWriterSink{writer}, root_, indent, flags, encoding, depth);
}

void XmlNode::print(FnRef<void(Span<const u8>)> sink, StrView indent, u32 flags, XmlEncoding encoding, u32 depth) const {
    print_node_impl(FnRefSink{sink}, root_, indent, flags, encoding, depth);
}

void XmlNode::print_to(StrBuf &out, StrView indent, u32 flags, XmlEncoding encoding, u32 depth) const noexcept {
    print_node_impl(StrBufSink{out}, root_, indent, flags, encoding, depth);
}

String XmlNode::to_string(StrView indent, u32 flags, XmlEncoding encoding, u32 depth) const noexcept {
    StrBuf out;
    print_to(out, indent, flags, encoding, depth);
    return out.take();
}

XmlNodeIterator XmlNode::begin() const noexcept { return XmlNodeIterator(root_ ? root_->first_child : nullptr, root_); }

XmlNodeIterator XmlNode::end() const noexcept { return XmlNodeIterator(nullptr, root_); }

XmlAttributeIterator XmlNode::attributes_begin() const noexcept {
    return XmlAttributeIterator(root_ ? root_->first_attribute : nullptr, root_);
}

XmlAttributeIterator XmlNode::attributes_end() const noexcept { return XmlAttributeIterator(nullptr, root_); }

XmlRange<XmlNodeIterator> XmlNode::children() const noexcept { return XmlRange<XmlNodeIterator>(begin(), end()); }

XmlRange<XmlAttributeIterator> XmlNode::attributes() const noexcept {
    return XmlRange<XmlAttributeIterator>(attributes_begin(), attributes_end());
}

XmlRange<XmlNamedNodeIterator> XmlNode::children(StrView name_) const noexcept {
    return XmlRange<XmlNamedNodeIterator>(XmlNamedNodeIterator(child(name_).root_, root_, name_),
                                          XmlNamedNodeIterator(nullptr, root_, name_));
}

isize XmlNode::offset_debug() const noexcept {
    if (!root_) return -1;
    XmlDocumentStruct &doc = get_document(root_);
    if (!doc.buffer || doc.extra_buffers) return -1;

    switch (type()) {
        case XmlNodeType::Document: return 0;

        case XmlNodeType::Element:
        case XmlNodeType::Declaration:
        case XmlNodeType::Pi:
            return (root_->name && (root_->header & detail::kXmlPageNameAllocatedOrSharedMask) == 0) ?
                       static_cast<isize>(root_->name - doc.buffer) :
                       -1;

        case XmlNodeType::Pcdata:
        case XmlNodeType::Cdata:
        case XmlNodeType::Comment:
        case XmlNodeType::Doctype:
            return (root_->value && (root_->header & detail::kXmlPageValueAllocatedOrSharedMask) == 0) ?
                       static_cast<isize>(root_->value - doc.buffer) :
                       -1;

        default: detail::debug_assert(false); return -1;
    }
}

usize XmlNode::hash_value() const noexcept { return reinterpret_cast<uptr>(root_) / sizeof(XmlNodeStruct); }

// --- Iterators ---

XmlNodeIterator &XmlNodeIterator::operator++() noexcept {
    detail::debug_assert(wrap_.root_ != nullptr);
    wrap_.root_ = wrap_.root_->next_sibling;
    return *this;
}

XmlNodeIterator XmlNodeIterator::operator++(int) noexcept {
    XmlNodeIterator temp = *this;
    ++*this;
    return temp;
}

XmlNodeIterator &XmlNodeIterator::operator--() noexcept {
    wrap_ = wrap_.root_ ? wrap_.previous_sibling() : parent_.last_child();
    return *this;
}

XmlNodeIterator XmlNodeIterator::operator--(int) noexcept {
    XmlNodeIterator temp = *this;
    --*this;
    return temp;
}

XmlAttributeIterator &XmlAttributeIterator::operator++() noexcept {
    detail::debug_assert(wrap_.attr_ != nullptr);
    wrap_.attr_ = wrap_.attr_->next_attribute;
    return *this;
}

XmlAttributeIterator XmlAttributeIterator::operator++(int) noexcept {
    XmlAttributeIterator temp = *this;
    ++*this;
    return temp;
}

XmlAttributeIterator &XmlAttributeIterator::operator--() noexcept {
    wrap_ = wrap_.attr_ ? wrap_.previous_attribute() : parent_.last_attribute();
    return *this;
}

XmlAttributeIterator XmlAttributeIterator::operator--(int) noexcept {
    XmlAttributeIterator temp = *this;
    --*this;
    return temp;
}

XmlNamedNodeIterator &XmlNamedNodeIterator::operator++() noexcept {
    detail::debug_assert(wrap_.root_ != nullptr);
    wrap_ = wrap_.next_sibling(name_);
    return *this;
}

XmlNamedNodeIterator XmlNamedNodeIterator::operator++(int) noexcept {
    XmlNamedNodeIterator temp = *this;
    ++*this;
    return temp;
}

XmlNamedNodeIterator &XmlNamedNodeIterator::operator--() noexcept {
    if (wrap_.root_) {
        wrap_ = wrap_.previous_sibling(name_);
    } else {
        wrap_ = parent_.last_child();
        if (wrap_ && wrap_.name() != name_) wrap_ = wrap_.previous_sibling(name_);
    }
    return *this;
}

XmlNamedNodeIterator XmlNamedNodeIterator::operator--(int) noexcept {
    XmlNamedNodeIterator temp = *this;
    --*this;
    return temp;
}

// --- XmlDocument ---

XmlDocument::XmlDocument() noexcept { create_root(); }

XmlDocument::~XmlDocument() noexcept { destroy_root(); }

XmlDocument::XmlDocument(XmlDocument &&rhs) noexcept {
    create_root();
    move_from(rhs);
}

XmlDocument &XmlDocument::operator=(XmlDocument &&rhs) noexcept {
    if (this == &rhs) return *this;
    destroy_root();
    create_root();
    move_from(rhs);
    return *this;
}

void XmlDocument::create_root() noexcept {
    detail::debug_assert(root_ == nullptr);

    static_assert(sizeof(XmlMemoryPage) + sizeof(XmlDocumentStruct) <= sizeof(memory_));

    XmlMemoryPage *page = XmlMemoryPage::construct(memory_, 0);
    page->busy_size = detail::kXmlMemoryPageSize;

    auto *doc_mem = static_cast<XmlDocumentStruct *>(static_cast<void *>(reinterpret_cast<char *>(page) + sizeof(XmlMemoryPage)));
    root_ = loia::construct_at(doc_mem, page);
    root_->prev_sibling_c = root_;

    page->allocator = static_cast<XmlDocumentStruct *>(root_);

    detail::debug_assert(reinterpret_cast<char *>(root_) + sizeof(XmlDocumentStruct) <= memory_ + sizeof(memory_));
}

void XmlDocument::destroy_root() noexcept {
    detail::debug_assert(root_ != nullptr);

    if (buffer_) {
        free_bytes(buffer_, buffer_alloc_size_, default_align);
        buffer_ = nullptr;
        buffer_alloc_size_ = 0;
    }

    for (XmlExtraBuffer *extra = static_cast<XmlDocumentStruct *>(root_)->extra_buffers; extra; extra = extra->next) {
        if (extra->buffer) free_bytes(extra->buffer, extra->alloc_size, default_align);
    }

    XmlMemoryPage *root_page = get_page(root_);
    detail::debug_assert(root_page && !root_page->prev);
    detail::debug_assert(reinterpret_cast<char *>(root_page) >= memory_ && reinterpret_cast<char *>(root_page) < memory_ + sizeof(memory_));

    for (XmlMemoryPage *page = root_page->next; page;) {
        XmlMemoryPage *next = page->next;
        XmlAllocator::deallocate_page(page);
        page = next;
    }

    root_ = nullptr;
}

void XmlDocument::move_from(XmlDocument &rhs) noexcept {
    auto *doc = static_cast<XmlDocumentStruct *>(root_);
    auto *other = static_cast<XmlDocumentStruct *>(rhs.root_);

    XmlNodeStruct *other_first_child = other->first_child;

    if (other->root_ != get_page(other)) {
        doc->root_ = other->root_;
        doc->busy_size_ = other->busy_size_;
    }

    doc->buffer = other->buffer;
    doc->extra_buffers = other->extra_buffers;
    buffer_ = rhs.buffer_;
    buffer_alloc_size_ = rhs.buffer_alloc_size_;

    XmlMemoryPage *doc_page = get_page(doc);
    detail::debug_assert(doc_page && !doc_page->prev && !doc_page->next);

    XmlMemoryPage *other_page = get_page(other);
    detail::debug_assert(other_page && !other_page->prev);

    if (XmlMemoryPage *page = other_page->next) {
        detail::debug_assert(page->prev == other_page);
        page->prev = doc_page;
        doc_page->next = page;
        other_page->next = nullptr;
    }

    for (XmlMemoryPage *page = doc_page->next; page; page = page->next) {
        detail::debug_assert(page->allocator == other);
        page->allocator = doc;
    }

    detail::debug_assert(!doc->first_child);
    doc->first_child = other_first_child;

    for (XmlNodeStruct *node = other_first_child; node; node = node->next_sibling) {
        detail::debug_assert(node->parent == other);
        node->parent = doc;
    }

    loia::construct_at(other, other_page);
    other->prev_sibling_c = other;
    rhs.buffer_ = nullptr;
    rhs.buffer_alloc_size_ = 0;
}

void XmlDocument::reset() noexcept {
    destroy_root();
    create_root();
}

void XmlDocument::reset(const XmlDocument &proto) noexcept {
    reset();
    node_copy_tree(root_, proto.root_);
}

Expected<XmlEncoding, XmlError> XmlDocument::load(Span<const u8> input, u32 options, XmlEncoding encoding) noexcept {
    reset();
    return load_buffer_impl(static_cast<XmlDocumentStruct *>(root_), root_, const_cast<u8 *>(input.data()), input.size(), options, encoding,
                            false, &buffer_, &buffer_alloc_size_);
}

Expected<XmlEncoding, XmlError> XmlDocument::load_in_place(Span<char> mutable_buffer, u32 options, XmlEncoding encoding) noexcept {
    reset();
    return load_buffer_impl(static_cast<XmlDocumentStruct *>(root_), root_, mutable_buffer.data(), mutable_buffer.size(), options, encoding,
                            true, &buffer_, &buffer_alloc_size_);
}

void XmlDocument::save(XmlWriter &writer, StrView indent, u32 flags, XmlEncoding encoding) const noexcept {
    save_document_impl(XmlWriterSink{writer}, root_, indent, flags, encoding);
}

void XmlDocument::save(FnRef<void(Span<const u8>)> sink, StrView indent, u32 flags, XmlEncoding encoding) const {
    save_document_impl(FnRefSink{sink}, root_, indent, flags, encoding);
}

void XmlDocument::save_to(StrBuf &out, StrView indent, u32 flags, XmlEncoding encoding) const noexcept {
    save_document_impl(StrBufSink{out}, root_, indent, flags, encoding);
}

String XmlDocument::to_string(StrView indent, u32 flags, XmlEncoding encoding) const noexcept {
    StrBuf out;
    save_to(out, indent, flags, encoding);
    return out.take();
}

XmlNode XmlDocument::document_element() const noexcept {
    detail::debug_assert(root_ != nullptr);
    for (XmlNodeStruct *i = root_->first_child; i; i = i->next_sibling) {
        if (node_type_of(i) == XmlNodeType::Element) return XmlNode(i);
    }
    return XmlNode();
}

Expected<XmlDocument, XmlError> parse_xml(Span<const u8> input, u32 options, XmlEncoding encoding) noexcept {
    XmlDocument doc;
    auto res = doc.load(input, options, encoding);
    if (!res) return Unexpected(res.error());
    return doc;
}

Expected<XmlDocument, XmlError> parse_xml_in_place(Span<char> mutable_buffer, u32 options, XmlEncoding encoding) noexcept {
    XmlDocument doc;
    auto res = doc.load_in_place(mutable_buffer, options, encoding);
    if (!res) return Unexpected(res.error());
    return doc;
}

} // namespace loia
