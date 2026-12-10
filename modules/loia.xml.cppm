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

export module loia.xml;

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;

export namespace loia {

// Tree node types
enum class XmlNodeType : u8 {
    Null = 0,    // Empty (null) node handle
    Document,    // A document tree's absolute root
    Element,     // Element tag, e.g. <node/>
    Pcdata,      // Plain character data, e.g. text
    Cdata,       // Character data, e.g. <![CDATA[text]]>
    Comment,     // Comment tag, e.g. <!-- text -->
    Pi,          // Processing instruction, e.g. <?name?>
    Declaration, // Document declaration, e.g. <?xml version="1.0"?>
    Doctype,     // Document type declaration, e.g. <!DOCTYPE doc>
};

// Parsing option bitmask flags (values match pugixml 1.15)
namespace xml_parse {

inline constexpr u32 minimal = 0x0000u;
inline constexpr u32 pi = 0x0001u;
inline constexpr u32 comments = 0x0002u;
inline constexpr u32 cdata = 0x0004u;
inline constexpr u32 ws_pcdata = 0x0008u;
inline constexpr u32 escapes = 0x0010u;
inline constexpr u32 eol = 0x0020u;
inline constexpr u32 wconv_attribute = 0x0040u;
inline constexpr u32 wnorm_attribute = 0x0080u;
inline constexpr u32 declaration = 0x0100u;
inline constexpr u32 doctype = 0x0200u;
inline constexpr u32 ws_pcdata_single = 0x0400u;
inline constexpr u32 trim_pcdata = 0x0800u;
inline constexpr u32 fragment = 0x1000u;
inline constexpr u32 embed_pcdata = 0x2000u;
inline constexpr u32 merge_pcdata = 0x4000u;

inline constexpr u32 default_flags = cdata | escapes | wconv_attribute | eol;
inline constexpr u32 full = default_flags | pi | comments | declaration | doctype;

} // namespace xml_parse

// Formatting option bitmask flags (values match pugixml 1.15)
namespace xml_format {

inline constexpr u32 indent = 0x01u;
inline constexpr u32 write_bom = 0x02u;
inline constexpr u32 raw = 0x04u;
inline constexpr u32 no_declaration = 0x08u;
inline constexpr u32 no_escapes = 0x10u;
inline constexpr u32 indent_attributes = 0x40u;
inline constexpr u32 no_empty_element_tags = 0x80u;
inline constexpr u32 skip_control_chars = 0x100u;
inline constexpr u32 attribute_single_quote = 0x200u;

inline constexpr u32 default_flags = indent;

} // namespace xml_format

inline constexpr i32 kXmlDefaultDoublePrecision = 17;
inline constexpr i32 kXmlDefaultFloatPrecision = 9;

// Input/output text encoding
enum class XmlEncoding : u8 {
    Auto = 0, // Auto-detect from BOM, < / <? prefix, or XML declaration; defaults to UTF-8
    Utf8,
    Utf16Le,
    Utf16Be,
    Utf16, // UTF-16 with native endianness
    Utf32Le,
    Utf32Be,
    Utf32, // UTF-32 with native endianness
    Latin1,
};

// Parse status codes
enum class XmlParseStatus : u8 {
    Ok = 0,
    IoError,
    OutOfMemory,
    InternalError,
    UnrecognizedTag,
    BadPi,
    BadComment,
    BadCdata,
    BadDoctype,
    BadPcdata,
    BadStartElement,
    BadAttribute,
    BadEndElement,
    EndElementMismatch,
    AppendInvalidRoot,
    NoDocumentElement,
};

[[nodiscard]] StrView xml_parse_status_message(XmlParseStatus status) noexcept;

struct XmlError {
    XmlParseStatus status = XmlParseStatus::Ok;
    usize offset = 0;
    XmlEncoding encoding = XmlEncoding::Auto;

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return status != XmlParseStatus::Ok; }

    [[nodiscard]] inline StrView message() const noexcept { return xml_parse_status_message(status); }

    friend constexpr bool operator==(const XmlError &, const XmlError &) noexcept = default;
};

[[nodiscard]] String format_xml_error(const XmlError &err, StrView input = {}) noexcept;

namespace detail {
struct XmlAttributeStruct;
struct XmlNodeStruct;
struct XmlDocumentStruct;
} // namespace detail

class XmlNodeIterator;
class XmlAttributeIterator;
class XmlNamedNodeIterator;
class XmlTreeWalker;
class XmlNode;
class XmlText;
class XmlDocument;

// Range helper for range-based for loops
template <class It>
class XmlRange {
public:
    using iterator = It;
    using const_iterator = It;

    constexpr XmlRange(It b, It e) noexcept : begin_(b), end_(e) {}

    [[nodiscard]] constexpr It begin() const noexcept { return begin_; }

    [[nodiscard]] constexpr It end() const noexcept { return end_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return begin_ == end_; }

private:
    It begin_;
    It end_;
};

// Streaming writer interface for node/document serialization
class XmlWriter {
public:
    virtual ~XmlWriter() noexcept = default;
    virtual void write(Span<const u8> data) noexcept = 0;
};

// Writer implementation appending directly into a loia::StrBuf
class XmlStrBufWriter final : public XmlWriter {
public:
    inline explicit XmlStrBufWriter(StrBuf &out) noexcept : out_(out) {}

    void write(Span<const u8> data) noexcept override {
        if (!data.empty()) {
            out_.append(reinterpret_cast<const char *>(data.data()), data.size());
        }
    }

private:
    StrBuf &out_;
};

// Light-weight handle to an XML attribute in a DOM tree
class XmlAttribute {
    friend class XmlAttributeIterator;
    friend class XmlNode;

private:
    detail::XmlAttributeStruct *attr_ = nullptr;

public:
    constexpr XmlAttribute() noexcept = default;

    explicit constexpr XmlAttribute(detail::XmlAttributeStruct *attr) noexcept : attr_(attr) {}

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return attr_ != nullptr; }

    [[nodiscard]] constexpr bool empty() const noexcept { return attr_ == nullptr; }

    [[nodiscard]] friend constexpr bool operator==(const XmlAttribute &a, const XmlAttribute &b) noexcept { return a.attr_ == b.attr_; }

    [[nodiscard]] friend constexpr bool operator!=(const XmlAttribute &a, const XmlAttribute &b) noexcept { return a.attr_ != b.attr_; }

    [[nodiscard]] friend constexpr bool operator<(const XmlAttribute &a, const XmlAttribute &b) noexcept { return a.attr_ < b.attr_; }

    [[nodiscard]] friend constexpr bool operator>(const XmlAttribute &a, const XmlAttribute &b) noexcept { return a.attr_ > b.attr_; }

    [[nodiscard]] friend constexpr bool operator<=(const XmlAttribute &a, const XmlAttribute &b) noexcept { return a.attr_ <= b.attr_; }

    [[nodiscard]] friend constexpr bool operator>=(const XmlAttribute &a, const XmlAttribute &b) noexcept { return a.attr_ >= b.attr_; }

    // Name/value views (empty if handle is null or unset; underlying storage is always null-terminated)
    [[nodiscard]] StrView name() const noexcept;
    [[nodiscard]] StrView value() const noexcept;
    [[nodiscard]] const char *name_cstr() const noexcept;
    [[nodiscard]] const char *value_cstr() const noexcept;

    // Typed getters (return default value if attribute is empty or has no value)
    [[nodiscard]] StrView as_string(StrView def = {}) const noexcept;
    [[nodiscard]] i32 as_int(i32 def = 0) const noexcept;
    [[nodiscard]] u32 as_uint(u32 def = 0) const noexcept;
    [[nodiscard]] i64 as_i64(i64 def = 0) const noexcept;
    [[nodiscard]] u64 as_u64(u64 def = 0) const noexcept;
    [[nodiscard]] f64 as_double(f64 def = 0.0) const noexcept;
    [[nodiscard]] f32 as_float(f32 def = 0.0f) const noexcept;
    [[nodiscard]] bool as_bool(bool def = false) const noexcept;

    // Mutators (return false if handle is empty or allocation fails)
    bool set_name(StrView rhs) noexcept;
    bool set_value(StrView rhs) noexcept;

    inline bool set_value(const char *rhs) noexcept { return set_value(rhs ? StrView(rhs) : StrView()); }

    bool set_value(i32 rhs) noexcept;
    bool set_value(u32 rhs) noexcept;
    bool set_value(i64 rhs) noexcept;
    bool set_value(u64 rhs) noexcept;
    bool set_value(f64 rhs) noexcept;
    bool set_value(f64 rhs, i32 precision) noexcept;
    bool set_value(f32 rhs) noexcept;
    bool set_value(f32 rhs, i32 precision) noexcept;
    bool set_value(bool rhs) noexcept;

    template <class T>
        requires(SameAs<T, long> && !SameAs<long, i32> && !SameAs<long, i64>)
    inline bool set_value(T rhs) noexcept {
        return set_value(static_cast<i64>(rhs));
    }

    template <class T>
        requires(SameAs<T, unsigned long> && !SameAs<unsigned long, u32> && !SameAs<unsigned long, u64>)
    inline bool set_value(T rhs) noexcept {
        return set_value(static_cast<u64>(rhs));
    }

    inline XmlAttribute &operator=(StrView rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    inline XmlAttribute &operator=(const char *rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    XmlAttribute &operator=(nullptr_t) = delete;

    inline XmlAttribute &operator=(i32 rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    inline XmlAttribute &operator=(u32 rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    inline XmlAttribute &operator=(i64 rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    inline XmlAttribute &operator=(u64 rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    inline XmlAttribute &operator=(f64 rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    inline XmlAttribute &operator=(f32 rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    inline XmlAttribute &operator=(bool rhs) noexcept {
        set_value(rhs);
        return *this;
    }

    template <class T>
        requires(SameAs<T, long> && !SameAs<long, i32> && !SameAs<long, i64>)
    inline XmlAttribute &operator=(T rhs) noexcept {
        set_value(static_cast<i64>(rhs));
        return *this;
    }

    template <class T>
        requires(SameAs<T, unsigned long> && !SameAs<unsigned long, u32> && !SameAs<unsigned long, u64>)
    inline XmlAttribute &operator=(T rhs) noexcept {
        set_value(static_cast<u64>(rhs));
        return *this;
    }

    [[nodiscard]] XmlAttribute next_attribute() const noexcept;
    [[nodiscard]] XmlAttribute previous_attribute() const noexcept;

    [[nodiscard]] usize hash_value() const noexcept;

    [[nodiscard]] constexpr detail::XmlAttributeStruct *internal_object() const noexcept { return attr_; }
};

// Helper for working with text inside PCDATA/CDATA nodes
class XmlText {
    friend class XmlNode;

private:
    detail::XmlNodeStruct *root_ = nullptr;

    explicit constexpr XmlText(detail::XmlNodeStruct *root) noexcept : root_(root) {}

    detail::XmlNodeStruct *data_node() const noexcept;
    detail::XmlNodeStruct *data_node_new() noexcept;

public:
    constexpr XmlText() noexcept = default;

    [[nodiscard]] inline explicit operator bool() const noexcept { return data_node() != nullptr; }

    [[nodiscard]] inline bool empty() const noexcept { return data_node() == nullptr; }

    [[nodiscard]] StrView get() const noexcept;
    [[nodiscard]] const char *get_cstr() const noexcept;

    [[nodiscard]] StrView as_string(StrView def = {}) const noexcept;
    [[nodiscard]] i32 as_int(i32 def = 0) const noexcept;
    [[nodiscard]] u32 as_uint(u32 def = 0) const noexcept;
    [[nodiscard]] i64 as_i64(i64 def = 0) const noexcept;
    [[nodiscard]] u64 as_u64(u64 def = 0) const noexcept;
    [[nodiscard]] f64 as_double(f64 def = 0.0) const noexcept;
    [[nodiscard]] f32 as_float(f32 def = 0.0f) const noexcept;
    [[nodiscard]] bool as_bool(bool def = false) const noexcept;

    bool set(StrView rhs) noexcept;

    inline bool set(const char *rhs) noexcept { return set(rhs ? StrView(rhs) : StrView()); }

    bool set(i32 rhs) noexcept;
    bool set(u32 rhs) noexcept;
    bool set(i64 rhs) noexcept;
    bool set(u64 rhs) noexcept;
    bool set(f64 rhs) noexcept;
    bool set(f64 rhs, i32 precision) noexcept;
    bool set(f32 rhs) noexcept;
    bool set(f32 rhs, i32 precision) noexcept;
    bool set(bool rhs) noexcept;

    template <class T>
        requires(SameAs<T, long> && !SameAs<long, i32> && !SameAs<long, i64>)
    inline bool set(T rhs) noexcept {
        return set(static_cast<i64>(rhs));
    }

    template <class T>
        requires(SameAs<T, unsigned long> && !SameAs<unsigned long, u32> && !SameAs<unsigned long, u64>)
    inline bool set(T rhs) noexcept {
        return set(static_cast<u64>(rhs));
    }

    inline XmlText &operator=(StrView rhs) noexcept {
        set(rhs);
        return *this;
    }

    inline XmlText &operator=(const char *rhs) noexcept {
        set(rhs);
        return *this;
    }

    XmlText &operator=(nullptr_t) = delete;

    inline XmlText &operator=(i32 rhs) noexcept {
        set(rhs);
        return *this;
    }

    inline XmlText &operator=(u32 rhs) noexcept {
        set(rhs);
        return *this;
    }

    inline XmlText &operator=(i64 rhs) noexcept {
        set(rhs);
        return *this;
    }

    inline XmlText &operator=(u64 rhs) noexcept {
        set(rhs);
        return *this;
    }

    inline XmlText &operator=(f64 rhs) noexcept {
        set(rhs);
        return *this;
    }

    inline XmlText &operator=(f32 rhs) noexcept {
        set(rhs);
        return *this;
    }

    inline XmlText &operator=(bool rhs) noexcept {
        set(rhs);
        return *this;
    }

    template <class T>
        requires(SameAs<T, long> && !SameAs<long, i32> && !SameAs<long, i64>)
    inline XmlText &operator=(T rhs) noexcept {
        set(static_cast<i64>(rhs));
        return *this;
    }

    template <class T>
        requires(SameAs<T, unsigned long> && !SameAs<unsigned long, u32> && !SameAs<unsigned long, u64>)
    inline XmlText &operator=(T rhs) noexcept {
        set(static_cast<u64>(rhs));
        return *this;
    }

    [[nodiscard]] XmlNode data() const noexcept;
};

// Light-weight handle to an XML node in a DOM tree
class XmlNode {
    friend class XmlAttributeIterator;
    friend class XmlNodeIterator;
    friend class XmlNamedNodeIterator;

protected:
    detail::XmlNodeStruct *root_ = nullptr;

public:
    using iterator = XmlNodeIterator;
    using attribute_iterator = XmlAttributeIterator;

    constexpr XmlNode() noexcept = default;

    explicit constexpr XmlNode(detail::XmlNodeStruct *p) noexcept : root_(p) {}

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return root_ != nullptr; }

    [[nodiscard]] constexpr bool empty() const noexcept { return root_ == nullptr; }

    [[nodiscard]] friend constexpr bool operator==(const XmlNode &a, const XmlNode &b) noexcept { return a.root_ == b.root_; }

    [[nodiscard]] friend constexpr bool operator!=(const XmlNode &a, const XmlNode &b) noexcept { return a.root_ != b.root_; }

    [[nodiscard]] friend constexpr bool operator<(const XmlNode &a, const XmlNode &b) noexcept { return a.root_ < b.root_; }

    [[nodiscard]] friend constexpr bool operator>(const XmlNode &a, const XmlNode &b) noexcept { return a.root_ > b.root_; }

    [[nodiscard]] friend constexpr bool operator<=(const XmlNode &a, const XmlNode &b) noexcept { return a.root_ <= b.root_; }

    [[nodiscard]] friend constexpr bool operator>=(const XmlNode &a, const XmlNode &b) noexcept { return a.root_ >= b.root_; }

    [[nodiscard]] XmlNodeType type() const noexcept;

    [[nodiscard]] StrView name() const noexcept;
    [[nodiscard]] StrView value() const noexcept;
    [[nodiscard]] const char *name_cstr() const noexcept;
    [[nodiscard]] const char *value_cstr() const noexcept;

    [[nodiscard]] XmlAttribute first_attribute() const noexcept;
    [[nodiscard]] XmlAttribute last_attribute() const noexcept;

    [[nodiscard]] XmlNode first_child() const noexcept;
    [[nodiscard]] XmlNode last_child() const noexcept;

    [[nodiscard]] XmlNode next_sibling() const noexcept;
    [[nodiscard]] XmlNode previous_sibling() const noexcept;

    [[nodiscard]] XmlNode parent() const noexcept;
    [[nodiscard]] XmlNode root() const noexcept;

    [[nodiscard]] inline XmlText text() const noexcept { return XmlText(root_); }

    [[nodiscard]] XmlNode child(StrView name) const noexcept;
    [[nodiscard]] XmlAttribute attribute(StrView name) const noexcept;
    [[nodiscard]] XmlAttribute attribute(StrView name, XmlAttribute &hint) const noexcept;
    [[nodiscard]] XmlNode next_sibling(StrView name) const noexcept;
    [[nodiscard]] XmlNode previous_sibling(StrView name) const noexcept;

    [[nodiscard]] StrView child_value() const noexcept;
    [[nodiscard]] StrView child_value(StrView name) const noexcept;

    bool set_name(StrView rhs) noexcept;
    bool set_value(StrView rhs) noexcept;

    XmlAttribute append_attribute(StrView name) noexcept;
    XmlAttribute prepend_attribute(StrView name) noexcept;
    XmlAttribute insert_attribute_after(StrView name, XmlAttribute attr) noexcept;
    XmlAttribute insert_attribute_before(StrView name, XmlAttribute attr) noexcept;

    XmlAttribute append_copy(XmlAttribute proto) noexcept;
    XmlAttribute prepend_copy(XmlAttribute proto) noexcept;
    XmlAttribute insert_copy_after(XmlAttribute proto, XmlAttribute attr) noexcept;
    XmlAttribute insert_copy_before(XmlAttribute proto, XmlAttribute attr) noexcept;

    XmlNode append_child(XmlNodeType type = XmlNodeType::Element) noexcept;
    XmlNode prepend_child(XmlNodeType type = XmlNodeType::Element) noexcept;
    XmlNode insert_child_after(XmlNodeType type, XmlNode node) noexcept;
    XmlNode insert_child_before(XmlNodeType type, XmlNode node) noexcept;

    XmlNode append_child(StrView name) noexcept;
    XmlNode prepend_child(StrView name) noexcept;
    XmlNode insert_child_after(StrView name, XmlNode node) noexcept;
    XmlNode insert_child_before(StrView name, XmlNode node) noexcept;

    XmlNode append_copy(XmlNode proto) noexcept;
    XmlNode prepend_copy(XmlNode proto) noexcept;
    XmlNode insert_copy_after(XmlNode proto, XmlNode node) noexcept;
    XmlNode insert_copy_before(XmlNode proto, XmlNode node) noexcept;

    XmlNode append_move(XmlNode moved) noexcept;
    XmlNode prepend_move(XmlNode moved) noexcept;
    XmlNode insert_move_after(XmlNode moved, XmlNode node) noexcept;
    XmlNode insert_move_before(XmlNode moved, XmlNode node) noexcept;

    bool remove_attribute(XmlAttribute a) noexcept;
    bool remove_attribute(StrView name) noexcept;
    bool remove_attributes() noexcept;

    bool remove_child(XmlNode n) noexcept;
    bool remove_child(StrView name) noexcept;
    bool remove_children() noexcept;

    [[nodiscard]] Expected<XmlEncoding, XmlError> append_buffer(Span<const u8> input, u32 options = xml_parse::default_flags,
                                                                XmlEncoding encoding = XmlEncoding::Auto) noexcept;

    [[nodiscard]] inline Expected<XmlEncoding, XmlError> append_buffer(StrView input, u32 options = xml_parse::default_flags,
                                                                       XmlEncoding encoding = XmlEncoding::Auto) noexcept {
        return append_buffer(Span<const u8>(reinterpret_cast<const u8 *>(input.data()), input.size()), options, encoding);
    }

    // Predicate queries
    template <class Pred>
    [[nodiscard]] inline XmlAttribute find_attribute(Pred &&pred) const {
        if (!root_) return XmlAttribute();
        for (XmlAttribute attr = first_attribute(); attr; attr = attr.next_attribute()) {
            if (static_cast<bool>(pred(attr))) return attr;
        }
        return XmlAttribute();
    }

    template <class Pred>
    [[nodiscard]] inline XmlNode find_child(Pred &&pred) const {
        if (!root_) return XmlNode();
        for (XmlNode node = first_child(); node; node = node.next_sibling()) {
            if (static_cast<bool>(pred(node))) return node;
        }
        return XmlNode();
    }

    template <class Pred>
    [[nodiscard]] inline XmlNode find_node(Pred &&pred) const {
        if (!root_) return XmlNode();
        XmlNode cur = first_child();
        while (cur.root_ && cur.root_ != root_) {
            if (static_cast<bool>(pred(cur))) return cur;
            if (XmlNode fc = cur.first_child()) {
                cur = fc;
            } else if (XmlNode ns = cur.next_sibling()) {
                cur = ns;
            } else {
                while (!cur.next_sibling() && cur.root_ != root_) cur = cur.parent();
                if (cur.root_ != root_) cur = cur.next_sibling();
            }
        }
        return XmlNode();
    }

    template <class Pred>
    [[nodiscard]] inline Vec<XmlNode> find_nodes(Pred &&pred) const {
        Vec<XmlNode> out;
        if (!root_) return out;
        XmlNode cur = first_child();
        while (cur.root_ && cur.root_ != root_) {
            if (static_cast<bool>(pred(cur))) out.push_back(cur);
            if (XmlNode fc = cur.first_child()) {
                cur = fc;
            } else if (XmlNode ns = cur.next_sibling()) {
                cur = ns;
            } else {
                while (!cur.next_sibling() && cur.root_ != root_) cur = cur.parent();
                if (cur.root_ != root_) cur = cur.next_sibling();
            }
        }
        return out;
    }

    template <class Fn>
    inline bool for_each_descendant(Fn &&fn) const {
        if (!root_) return true;
        XmlNode cur = first_child();
        while (cur.root_ && cur.root_ != root_) {
            if (!static_cast<bool>(fn(cur))) return false;
            if (XmlNode fc = cur.first_child()) {
                cur = fc;
            } else if (XmlNode ns = cur.next_sibling()) {
                cur = ns;
            } else {
                while (!cur.next_sibling() && cur.root_ != root_) cur = cur.parent();
                if (cur.root_ != root_) cur = cur.next_sibling();
            }
        }
        return true;
    }

    [[nodiscard]] XmlNode find_descendant(StrView name) const noexcept;
    [[nodiscard]] Vec<XmlNode> find_descendants(StrView name) const noexcept;

    [[nodiscard]] XmlNode find_child_by_attribute(StrView name, StrView attr_name, StrView attr_value) const noexcept;
    [[nodiscard]] XmlNode find_child_by_attribute(StrView attr_name, StrView attr_value) const noexcept;

    [[nodiscard]] String path(char delimiter = '/') const noexcept;
    [[nodiscard]] XmlNode first_element_by_path(StrView path, char delimiter = '/') const noexcept;

    bool traverse(XmlTreeWalker &walker) const;

    // Serialization
    void print(XmlWriter &writer, StrView indent = "\t", u32 flags = xml_format::default_flags, XmlEncoding encoding = XmlEncoding::Auto,
               u32 depth = 0) const noexcept;
    void print(FnRef<void(Span<const u8>)> sink, StrView indent = "\t", u32 flags = xml_format::default_flags,
               XmlEncoding encoding = XmlEncoding::Auto, u32 depth = 0) const;
    void print_to(StrBuf &out, StrView indent = "\t", u32 flags = xml_format::default_flags, XmlEncoding encoding = XmlEncoding::Auto,
                  u32 depth = 0) const noexcept;
    [[nodiscard]] String to_string(StrView indent = "\t", u32 flags = xml_format::default_flags, XmlEncoding encoding = XmlEncoding::Auto,
                                   u32 depth = 0) const noexcept;

    // Iterators and ranges
    [[nodiscard]] XmlNodeIterator begin() const noexcept;
    [[nodiscard]] XmlNodeIterator end() const noexcept;

    [[nodiscard]] XmlAttributeIterator attributes_begin() const noexcept;
    [[nodiscard]] XmlAttributeIterator attributes_end() const noexcept;

    [[nodiscard]] XmlRange<XmlNodeIterator> children() const noexcept;
    [[nodiscard]] XmlRange<XmlAttributeIterator> attributes() const noexcept;
    [[nodiscard]] XmlRange<XmlNamedNodeIterator> children(StrView name) const noexcept;

    [[nodiscard]] isize offset_debug() const noexcept;
    [[nodiscard]] usize hash_value() const noexcept;

    [[nodiscard]] constexpr detail::XmlNodeStruct *internal_object() const noexcept { return root_; }
};

inline XmlNode XmlText::data() const noexcept { return XmlNode(data_node()); }

// Child node bidirectional iterator
class XmlNodeIterator {
    friend class XmlNode;

private:
    mutable XmlNode wrap_{};
    XmlNode parent_{};

    constexpr XmlNodeIterator(detail::XmlNodeStruct *ref, detail::XmlNodeStruct *parent) noexcept : wrap_(ref), parent_(parent) {}

public:
    using difference_type = isize;
    using value_type = XmlNode;
    using pointer = XmlNode *;
    using reference = XmlNode &;

    constexpr XmlNodeIterator() noexcept = default;

    inline explicit XmlNodeIterator(XmlNode node) noexcept : wrap_(node), parent_(node.parent()) {}

    [[nodiscard]] friend constexpr bool operator==(const XmlNodeIterator &a, const XmlNodeIterator &b) noexcept {
        return a.wrap_ == b.wrap_ && a.parent_ == b.parent_;
    }

    [[nodiscard]] friend constexpr bool operator!=(const XmlNodeIterator &a, const XmlNodeIterator &b) noexcept { return !(a == b); }

    [[nodiscard]] inline XmlNode &operator*() const noexcept {
        detail::debug_assert(!wrap_.empty());
        return wrap_;
    }

    [[nodiscard]] inline XmlNode *operator->() const noexcept {
        detail::debug_assert(!wrap_.empty());
        return &wrap_;
    }

    XmlNodeIterator &operator++() noexcept;
    XmlNodeIterator operator++(int) noexcept;
    XmlNodeIterator &operator--() noexcept;
    XmlNodeIterator operator--(int) noexcept;
};

// Attribute bidirectional iterator
class XmlAttributeIterator {
    friend class XmlNode;

private:
    mutable XmlAttribute wrap_{};
    XmlNode parent_{};

    constexpr XmlAttributeIterator(detail::XmlAttributeStruct *ref, detail::XmlNodeStruct *parent) noexcept : wrap_(ref), parent_(parent) {}

public:
    using difference_type = isize;
    using value_type = XmlAttribute;
    using pointer = XmlAttribute *;
    using reference = XmlAttribute &;

    constexpr XmlAttributeIterator() noexcept = default;

    constexpr XmlAttributeIterator(XmlAttribute attr, XmlNode parent) noexcept : wrap_(attr), parent_(parent) {}

    [[nodiscard]] friend constexpr bool operator==(const XmlAttributeIterator &a, const XmlAttributeIterator &b) noexcept {
        return a.wrap_ == b.wrap_ && a.parent_ == b.parent_;
    }

    [[nodiscard]] friend constexpr bool operator!=(const XmlAttributeIterator &a, const XmlAttributeIterator &b) noexcept {
        return !(a == b);
    }

    [[nodiscard]] inline XmlAttribute &operator*() const noexcept {
        detail::debug_assert(!wrap_.empty());
        return wrap_;
    }

    [[nodiscard]] inline XmlAttribute *operator->() const noexcept {
        detail::debug_assert(!wrap_.empty());
        return &wrap_;
    }

    XmlAttributeIterator &operator++() noexcept;
    XmlAttributeIterator operator++(int) noexcept;
    XmlAttributeIterator &operator--() noexcept;
    XmlAttributeIterator operator--(int) noexcept;
};

// Named child node bidirectional iterator
class XmlNamedNodeIterator {
    friend class XmlNode;

private:
    mutable XmlNode wrap_{};
    XmlNode parent_{};
    StrView name_{};

    constexpr XmlNamedNodeIterator(detail::XmlNodeStruct *ref, detail::XmlNodeStruct *parent, StrView name) noexcept
        : wrap_(ref), parent_(parent), name_(name) {}

public:
    using difference_type = isize;
    using value_type = XmlNode;
    using pointer = XmlNode *;
    using reference = XmlNode &;

    constexpr XmlNamedNodeIterator() noexcept = default;

    inline XmlNamedNodeIterator(XmlNode node, StrView name) noexcept : wrap_(node), parent_(node.parent()), name_(name) {}

    [[nodiscard]] friend constexpr bool operator==(const XmlNamedNodeIterator &a, const XmlNamedNodeIterator &b) noexcept {
        return a.wrap_ == b.wrap_ && a.parent_ == b.parent_;
    }

    [[nodiscard]] friend constexpr bool operator!=(const XmlNamedNodeIterator &a, const XmlNamedNodeIterator &b) noexcept {
        return !(a == b);
    }

    [[nodiscard]] inline XmlNode &operator*() const noexcept {
        detail::debug_assert(!wrap_.empty());
        return wrap_;
    }

    [[nodiscard]] inline XmlNode *operator->() const noexcept {
        detail::debug_assert(!wrap_.empty());
        return &wrap_;
    }

    XmlNamedNodeIterator &operator++() noexcept;
    XmlNamedNodeIterator operator++(int) noexcept;
    XmlNamedNodeIterator &operator--() noexcept;
    XmlNamedNodeIterator operator--(int) noexcept;
};

// Abstract tree walker for XmlNode::traverse
class XmlTreeWalker {
    friend class XmlNode;

private:
    i32 depth_ = 0;

protected:
    [[nodiscard]] inline i32 depth() const noexcept { return depth_; }

public:
    XmlTreeWalker() noexcept = default;
    virtual ~XmlTreeWalker() noexcept = default;

    virtual bool begin(XmlNode &) { return true; }

    virtual bool for_each(XmlNode &node) = 0;

    virtual bool end(XmlNode &) { return true; }
};

// Owning DOM document root
class XmlDocument : public XmlNode {
private:
    char *buffer_ = nullptr;
    usize buffer_alloc_size_ = 0;
    alignas(default_align) char memory_[192]{};

    void create_root() noexcept;
    void destroy_root() noexcept;
    void move_from(XmlDocument &rhs) noexcept;

public:
    XmlDocument() noexcept;
    ~XmlDocument() noexcept;

    XmlDocument(const XmlDocument &) = delete;
    XmlDocument &operator=(const XmlDocument &) = delete;

    XmlDocument(XmlDocument &&rhs) noexcept;
    XmlDocument &operator=(XmlDocument &&rhs) noexcept;

    // Removes all nodes, leaving an empty document
    void reset() noexcept;

    // Removes all nodes, then deep-copies proto
    void reset(const XmlDocument &proto) noexcept;

    // Parse from read-only buffer (copies/converts buffer; source need not outlive document)
    [[nodiscard]] Expected<XmlEncoding, XmlError> load(Span<const u8> input, u32 options = xml_parse::default_flags,
                                                       XmlEncoding encoding = XmlEncoding::Auto) noexcept;

    [[nodiscard]] inline Expected<XmlEncoding, XmlError> load(StrView input, u32 options = xml_parse::default_flags,
                                                              XmlEncoding encoding = XmlEncoding::Auto) noexcept {
        return load(Span<const u8>(reinterpret_cast<const u8 *>(input.data()), input.size()), options, encoding);
    }

    // Parse in-situ using caller-owned mutable buffer (buffer is mutated and must outlive document if UTF-8)
    [[nodiscard]] Expected<XmlEncoding, XmlError> load_in_place(Span<char> mutable_buffer, u32 options = xml_parse::default_flags,
                                                                XmlEncoding encoding = XmlEncoding::Auto) noexcept;

    [[nodiscard]] inline Expected<XmlEncoding, XmlError> load_in_place(Span<u8> mutable_buffer, u32 options = xml_parse::default_flags,
                                                                       XmlEncoding encoding = XmlEncoding::Auto) noexcept {
        return load_in_place(Span<char>(reinterpret_cast<char *>(mutable_buffer.data()), mutable_buffer.size()), options, encoding);
    }

    // Serialize document (emits default XML declaration unless format_no_declaration is set or document already has one)
    void save(XmlWriter &writer, StrView indent = "\t", u32 flags = xml_format::default_flags,
              XmlEncoding encoding = XmlEncoding::Auto) const noexcept;
    void save(FnRef<void(Span<const u8>)> sink, StrView indent = "\t", u32 flags = xml_format::default_flags,
              XmlEncoding encoding = XmlEncoding::Auto) const;
    void save_to(StrBuf &out, StrView indent = "\t", u32 flags = xml_format::default_flags,
                 XmlEncoding encoding = XmlEncoding::Auto) const noexcept;
    [[nodiscard]] String to_string(StrView indent = "\t", u32 flags = xml_format::default_flags,
                                   XmlEncoding encoding = XmlEncoding::Auto) const noexcept;

    [[nodiscard]] XmlNode document_element() const noexcept;
};

// XmlDocument stores a self-referential pointer (root_) into its inline sentinel page memory_.
template <>
struct IsTriviallyRelocatable<XmlDocument> : false_type {};

[[nodiscard]] Expected<XmlDocument, XmlError> parse_xml(Span<const u8> input, u32 options = xml_parse::default_flags,
                                                        XmlEncoding encoding = XmlEncoding::Auto) noexcept;

[[nodiscard]] inline Expected<XmlDocument, XmlError> parse_xml(StrView input, u32 options = xml_parse::default_flags,
                                                               XmlEncoding encoding = XmlEncoding::Auto) noexcept {
    return parse_xml(Span<const u8>(reinterpret_cast<const u8 *>(input.data()), input.size()), options, encoding);
}

[[nodiscard]] Expected<XmlDocument, XmlError> parse_xml_in_place(Span<char> mutable_buffer, u32 options = xml_parse::default_flags,
                                                                 XmlEncoding encoding = XmlEncoding::Auto) noexcept;

[[nodiscard]] inline Expected<XmlDocument, XmlError> parse_xml_in_place(Span<u8> mutable_buffer, u32 options = xml_parse::default_flags,
                                                                        XmlEncoding encoding = XmlEncoding::Auto) noexcept {
    return parse_xml_in_place(Span<char>(reinterpret_cast<char *>(mutable_buffer.data()), mutable_buffer.size()), options, encoding);
}

[[nodiscard]] inline String dump_xml(const XmlDocument &doc, StrView indent = "\t", u32 flags = xml_format::default_flags,
                                     XmlEncoding encoding = XmlEncoding::Auto) noexcept {
    return doc.to_string(indent, flags, encoding);
}

[[nodiscard]] inline String dump_xml(XmlNode node, StrView indent = "\t", u32 flags = xml_format::default_flags,
                                     XmlEncoding encoding = XmlEncoding::Auto) noexcept {
    return node.to_string(indent, flags, encoding);
}

} // namespace loia
