#pragma once

#include "loia/alloc.h"
#include "loia/optional.h"
#include "loia/span.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

namespace detail {
[[nodiscard]] bool vec_reallocate_trivial(void *&data, usize &cap, usize new_cap, usize elem_size, usize elem_align) noexcept;
[[nodiscard]] usize vec_grow_capacity(usize cap, usize min_cap, usize max_sz, usize init_cap) noexcept;
} // namespace detail

template <class T>
struct Vec {
    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    constexpr Vec() noexcept = default;

    explicit Vec(usize count)
        requires(is_default_constructible_v<T>)
    {
        if (count == 0) return;
        reserve_exact(count);
        auto free_guard = loia::make_defer([this]() noexcept {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            data_ = nullptr;
            cap_ = 0;
        });
        default_construct_range(data_, count);
        size_ = count;
        free_guard.dismiss();
    }

    Vec(const T *first, const T *last)
        requires(is_copy_constructible_v<T>)
    {
        detail::debug_assert(first <= last);
        const usize n = static_cast<usize>(last - first);
        if (n == 0) return;
        reserve_exact(n);
        auto free_guard = loia::make_defer([this]() noexcept {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            data_ = nullptr;
            cap_ = 0;
        });
        copy_construct_range(data_, first, n);
        size_ = n;
        free_guard.dismiss();
    }

    explicit Vec(Span<const T> s)
        requires(is_copy_constructible_v<T>)
        : Vec(s.data(), s.data() + s.size()) {}

    Vec(const Vec &other)
        requires(is_copy_constructible_v<T>)
    {
        if (other.size_ == 0) return;
        reserve_exact(other.size_);
        auto free_guard = loia::make_defer([this]() noexcept {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            data_ = nullptr;
            cap_ = 0;
        });
        copy_construct_range(data_, other.data_, other.size_);
        size_ = other.size_;
        free_guard.dismiss();
    }

    Vec &operator=(const Vec &other)
        requires(is_copy_constructible_v<T>)
    {
        if (this == &other) return *this;
        assign(other.as_span());
        return *this;
    }

    Vec(Vec &&other) noexcept
        : data_(loia::exchange(other.data_, nullptr)), size_(loia::exchange(other.size_, 0)), cap_(loia::exchange(other.cap_, 0)) {}

    Vec &operator=(Vec &&other) noexcept {
        if (this == &other) return *this;
        // Detach incoming storage before destroying old storage: other may live inside *this.
        T *new_data = loia::exchange(other.data_, nullptr);
        const usize new_size = loia::exchange(other.size_, 0);
        const usize new_cap = loia::exchange(other.cap_, 0);
        if (data_) {
            loia::destroy_n(data_, size_);
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        size_ = new_size;
        cap_ = new_cap;
        return *this;
    }

    constexpr ~Vec() noexcept {
        static_assert(NothrowRelocatable<T>, "loia::Vec requires nothrow-movable, nothrow-destructible element types");
        if (data_) {
            destroy_nonempty();
        }
    }

    [[nodiscard]] static Vec with_capacity(usize cap) noexcept {
        Vec v;
        if (cap > 0) v.reserve_exact(cap);
        return v;
    }

    [[nodiscard]] static Vec filled(usize count, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        Vec v;
        if (count == 0) return v;
        v.reserve_exact(count);
        auto free_guard = loia::make_defer([&v]() noexcept {
            loia::free_bytes(v.data_, v.cap_ * sizeof(T), alignof(T));
            v.data_ = nullptr;
            v.cap_ = 0;
        });
        fill_construct_range(v.data_, count, val);
        v.size_ = count;
        free_guard.dismiss();
        return v;
    }

    [[nodiscard]] static Vec from_span(Span<const T> s)
        requires(is_copy_constructible_v<T>)
    {
        return Vec(s);
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&> && ...)
    [[nodiscard]] static Vec of(Args &&...args) {
        Vec v;
        if constexpr (sizeof...(Args) > 0) {
            v.reserve_exact(sizeof...(Args));
            (v.emplace_back_unchecked(loia::forward<Args>(args)), ...);
        }
        return v;
    }

    [[nodiscard]] static constexpr usize max_size() noexcept { return static_cast<usize>(-1) / sizeof(T); }

    [[nodiscard]] constexpr T *data() noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr const T *data() const noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize capacity() const noexcept { return cap_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr T *begin() noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr const T *begin() const noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr T *end() noexcept [[clang::lifetimebound]] { return data_ + size_; }

    [[nodiscard]] constexpr const T *end() const noexcept [[clang::lifetimebound]] { return data_ + size_; }

    [[nodiscard]] constexpr const T *cbegin() const noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr const T *cend() const noexcept [[clang::lifetimebound]] { return data_ + size_; }

    [[nodiscard]] constexpr Span<T> as_span() noexcept [[clang::lifetimebound]] { return Span<T>(data_, size_); }

    [[nodiscard]] constexpr Span<const T> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T>(data_, size_); }

    [[nodiscard]] constexpr Span<T> span() noexcept [[clang::lifetimebound]] { return Span<T>(data_, size_); }

    [[nodiscard]] constexpr Span<const T> span() const noexcept [[clang::lifetimebound]] { return Span<const T>(data_, size_); }

    constexpr operator Span<T>() noexcept [[clang::lifetimebound]] { return Span<T>(data_, size_); }

    constexpr operator Span<const T>() const noexcept [[clang::lifetimebound]] { return Span<const T>(data_, size_); }

    [[nodiscard]] T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data_[i];
    }

    [[nodiscard]] const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data_[i];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data_[i];
    }

    [[nodiscard]] constexpr Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data_[i];
    }

    [[nodiscard]] T &front() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[0];
    }

    [[nodiscard]] const T &front() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[0];
    }

    [[nodiscard]] T &back() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[size_ - 1];
    }

    [[nodiscard]] const T &back() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[size_ - 1];
    }

    [[nodiscard]] bool try_reserve_exact(usize new_cap) noexcept {
        if (new_cap <= cap_) return true;
        if (new_cap > max_size()) return false;
        return reallocate_to(new_cap);
    }

    [[nodiscard]] bool try_reserve(usize min_cap) noexcept {
        if (min_cap <= cap_) return true;
        const usize new_cap = grow_capacity(min_cap);
        if (new_cap == 0) return false;
        return reallocate_to(new_cap);
    }

    void reserve_exact(usize new_cap) noexcept {
        if (!try_reserve_exact(new_cap)) loia::oom_abort();
    }

    void reserve(usize min_cap) noexcept {
        if (!try_reserve(min_cap)) loia::oom_abort();
    }

    void shrink_to_fit() noexcept {
        if (size_ == cap_) return;
        if (size_ == 0) {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            data_ = nullptr;
            cap_ = 0;
            return;
        }
        loia::ignore = reallocate_to(size_);
    }

    void clear() noexcept {
        if (size_ > 0) {
            loia::destroy_n(data_, size_);
            size_ = 0;
        }
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    [[nodiscard]] T *try_emplace_back(Args &&...args) [[clang::lifetimebound]] {
        if (size_ < cap_) {
            return emplace_back_unchecked(loia::forward<Args>(args)...);
        }
        return try_emplace_back_slow(loia::forward<Args>(args)...);
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    T &emplace_back(Args &&...args) [[clang::lifetimebound]] {
        T *p = try_emplace_back(loia::forward<Args>(args)...);
        if (!p) loia::oom_abort();
        return *p;
    }

    [[nodiscard]] T *try_push_back(const T &val)
        [[clang::lifetimebound]] requires(is_copy_constructible_v<T>) { return try_emplace_back(val); }

    [[nodiscard]] T *try_push_back(T &&val) noexcept
        [[clang::lifetimebound]] requires(is_move_constructible_v<T>) { return try_emplace_back(loia::move(val)); }

    void push_back(const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (!try_push_back(val)) loia::oom_abort();
    }

    void push_back(T &&val) noexcept
        requires(is_move_constructible_v<T>)
    {
        if (!try_push_back(loia::move(val))) loia::oom_abort();
    }

    void pop_back() noexcept {
        detail::debug_assert(size_ > 0);
        --size_;
        loia::destroy_at(data_ + size_);
    }

    void swap_remove(usize i) noexcept {
        detail::debug_assert(i < size_);
        const usize last = size_ - 1;
        loia::destroy_at(data_ + i);
        if (i != last) {
            loia::relocate_at(data_ + last, data_ + i);
        }
        size_ = last;
    }

    [[nodiscard]] bool try_resize(usize n)
        requires(is_default_constructible_v<T>)
    {
        if (n < size_) {
            loia::destroy_n(data_ + n, size_ - n);
            size_ = n;
            return true;
        }
        if (n == size_) return true;
        if (!try_reserve(n)) return false;
        default_construct_range(data_ + size_, n - size_);
        size_ = n;
        return true;
    }

    [[nodiscard]] bool try_resize(usize n, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (n < size_) {
            loia::destroy_n(data_ + n, size_ - n);
            size_ = n;
            return true;
        }
        if (n == size_) return true;
        const bool aliases = aliases_range(loia::addressof(val), data_, data_ + size_);
        const usize byte_off = aliases ? (reinterpret_cast<uptr>(loia::addressof(val)) - reinterpret_cast<uptr>(data_)) : 0;
        if (!try_reserve(n)) return false;
        const T *src = aliases ? reinterpret_cast<const T *>(reinterpret_cast<uptr>(data_) + byte_off) : loia::addressof(val);
        fill_construct_range(data_ + size_, n - size_, *src);
        size_ = n;
        return true;
    }

    void resize(usize n)
        requires(is_default_constructible_v<T>)
    {
        if (!try_resize(n)) loia::oom_abort();
    }

    void resize(usize n, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (!try_resize(n, val)) loia::oom_abort();
    }

    void resize_for_overwrite(usize n)
        requires(is_trivially_default_constructible_v<T>)
    {
        if (n < size_) {
            loia::destroy_n(data_ + n, size_ - n);
            size_ = n;
            return;
        }
        if (n > cap_) reserve(n);
        size_ = n;
    }

    void append_range(Span<const T> src)
        requires(is_copy_constructible_v<T>)
    {
        const usize n = src.size();
        if (n == 0) return;
        if (n > max_size() - size_) loia::oom_abort();
        const bool aliases = aliases_range(src.data(), data_, data_ + size_);
        const usize off = aliases ? static_cast<usize>(src.data() - data_) : 0;
        reserve(size_ + n);
        const T *s = aliases ? (data_ + off) : src.data();
        copy_construct_range(data_ + size_, s, n);
        size_ += n;
    }

    void assign(const T *first, const T *last)
        requires(is_copy_constructible_v<T>)
    {
        detail::debug_assert(first <= last);
        assign(Span<const T>(first, static_cast<usize>(last - first)));
    }

    void assign(Span<const T> src)
        requires(is_copy_constructible_v<T>)
    {
        const usize n = src.size();
        if (n == 0) {
            clear();
            return;
        }
        if (aliases_range(src.data(), data_, data_ + size_)) {
            if (src.data() == data_) {
                if (n < size_) {
                    loia::destroy_n(data_ + n, size_ - n);
                    size_ = n;
                }
                return;
            }
            Vec tmp = Vec::from_span(src);
            *this = loia::move(tmp);
            return;
        }
        clear();
        reserve(n);
        copy_construct_range(data_, src.data(), n);
        size_ = n;
    }

    T *insert(const T *pos, const T &val) [[clang::lifetimebound]] requires(is_copy_constructible_v<T>) { return insert_impl(pos, val); }

    T *insert(const T *pos, T &&val)
        [[clang::lifetimebound]] requires(is_move_constructible_v<T>) { return insert_impl(pos, loia::move(val)); }

    T *erase(const T *pos) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(pos >= data_ && pos < data_ + size_);
        const usize idx = static_cast<usize>(pos - data_);
        loia::destroy_at(data_ + idx);
        const usize tail = size_ - idx - 1;
        if (tail > 0) {
            loia::relocate_n(data_ + idx + 1, tail, data_ + idx);
        }
        --size_;
        return data_ + idx;
    }

    T *erase(const T *first, const T *last) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(first >= data_ && first <= last && last <= data_ + size_);
        const usize idx = static_cast<usize>(first - data_);
        const usize count = static_cast<usize>(last - first);
        if (count == 0) return data_ + idx;
        loia::destroy_n(data_ + idx, count);
        const usize tail = size_ - (idx + count);
        if (tail > 0) {
            loia::relocate_n(data_ + idx + count, tail, data_ + idx);
        }
        size_ -= count;
        return data_ + idx;
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        usize write = 0;
        const usize n = size_;
        while (write < n && !static_cast<bool>(pred(data_[write]))) {
            ++write;
        }
        if (write == n) return 0;
        if constexpr (is_trivially_copyable_v<T>) {
            usize read = write + 1;
            auto guard = loia::make_defer([this, n, &write, &read]() noexcept {
                const usize rem = n - read;
                if (rem > 0) {
                    loia::mem_move(static_cast<void *>(data_ + write), static_cast<const void *>(data_ + read), rem * sizeof(T));
                }
                size_ = write + rem;
            });
            for (; read < n; ++read) {
                if (!static_cast<bool>(pred(data_[read]))) {
                    loia::mem_move(static_cast<void *>(data_ + write), static_cast<const void *>(data_ + read), sizeof(T));
                    ++write;
                }
            }
            guard.dismiss();
            const usize removed = n - write;
            size_ = write;
            return removed;
        } else if constexpr (is_move_assignable_v<T>) {
            usize read = write + 1;
            auto guard = loia::make_defer([this, n, &write, &read]() noexcept {
                for (; read < n; ++read) {
                    data_[write] = loia::move(data_[read]);
                    ++write;
                }
                loia::destroy_n(data_ + write, n - write);
                size_ = write;
            });
            for (; read < n; ++read) {
                if (!static_cast<bool>(pred(data_[read]))) {
                    data_[write] = loia::move(data_[read]);
                    ++write;
                }
            }
            guard.dismiss();
            const usize removed = n - write;
            loia::destroy_n(data_ + write, removed);
            size_ = write;
            return removed;
        } else {
            usize read = write + 1;
            auto guard = loia::make_defer([this, n, &write, &read]() noexcept {
                for (; read < n; ++read) {
                    loia::construct_at(data_ + write, loia::move(data_[read]));
                    loia::destroy_at(data_ + read);
                    ++write;
                }
                size_ = write;
            });
            loia::destroy_at(data_ + write);
            for (; read < n; ++read) {
                if (static_cast<bool>(pred(data_[read]))) {
                    loia::destroy_at(data_ + read);
                } else {
                    loia::construct_at(data_ + write, loia::move(data_[read]));
                    loia::destroy_at(data_ + read);
                    ++write;
                }
            }
            guard.dismiss();
            const usize removed = n - write;
            size_ = write;
            return removed;
        }
    }

    template <class Pred>
    void retain(Pred pred) {
        loia::ignore = erase_if([&pred](T &elem) { return !static_cast<bool>(pred(elem)); });
    }

    void swap(Vec &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(size_, other.size_);
        loia::swap(cap_, other.cap_);
    }

    friend bool operator==(const Vec &lhs, const Vec &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        if (lhs.size_ != rhs.size_) return false;
        const T *a = lhs.data_;
        const T *b = rhs.data_;
        for (usize i = 0; i < lhs.size_; ++i) {
            if (!static_cast<bool>(a[i] == b[i])) return false;
        }
        return true;
    }

    friend bool operator!=(const Vec &lhs, const Vec &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        return !(lhs == rhs);
    }

    friend bool operator<(const Vec &lhs, const Vec &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        const T *a = lhs.data_;
        const T *b = rhs.data_;
        const usize n = lhs.size_ < rhs.size_ ? lhs.size_ : rhs.size_;
        for (usize i = 0; i < n; ++i) {
            if (static_cast<bool>(a[i] < b[i])) return true;
            if (static_cast<bool>(b[i] < a[i])) return false;
        }
        return lhs.size_ < rhs.size_;
    }

    friend bool operator<=(const Vec &lhs, const Vec &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return !(rhs < lhs);
    }

    friend bool operator>(const Vec &lhs, const Vec &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return rhs < lhs;
    }

    friend bool operator>=(const Vec &lhs, const Vec &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return !(lhs < rhs);
    }

private:
    template <class... Args>
    [[gnu::noinline, gnu::cold]] T *try_emplace_back_slow(Args &&...args) {
        if (size_ == max_size()) return nullptr;
        const usize new_cap = grow_capacity(size_ + 1);
        if (new_cap == 0) return nullptr;
        if constexpr (can_use_realloc_for_args<Args...>()) {
            if (!any_arg_aliases_buffer(args...)) {
                if (!reallocate_to(new_cap)) return nullptr;
                return emplace_back_unchecked(loia::forward<Args>(args)...);
            }
        }
        // Allocate fresh storage and construct the new element while existing elements remain alive.
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return nullptr;
        T *new_data = static_cast<T *>(mem);
        auto free_guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
        T *slot = loia::construct_at(new_data + size_, loia::forward<Args>(args)...);
        free_guard.dismiss();
        if (size_ > 0) {
            loia::relocate_n(data_, size_, new_data);
        }
        if (data_) {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        cap_ = new_cap;
        ++size_;
        return slot;
    }

    void destroy_nonempty() noexcept {
        loia::destroy_n(data_, size_);
        loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
    }

    static void default_construct_range(T *dst, usize n) {
        if constexpr (is_arithmetic_v<T> || is_enum_v<T> || is_pointer_v<T> || is_null_pointer_v<T>) {
            loia::mem_set(dst, 0, n * sizeof(T));
        } else if constexpr (is_nothrow_default_constructible_v<T>) {
            for (usize i = 0; i < n; ++i) {
                loia::construct_at(dst + i);
            }
        } else {
            usize i = 0;
            auto guard = loia::make_defer([dst, &i]() noexcept { loia::destroy_n(dst, i); });
            for (; i < n; ++i) {
                loia::construct_at(dst + i);
            }
            guard.dismiss();
        }
    }

    static void fill_construct_range(T *dst, usize n, const T &val) {
        if constexpr (is_nothrow_copy_constructible_v<T>) {
            for (usize i = 0; i < n; ++i) {
                loia::construct_at(dst + i, val);
            }
        } else {
            usize i = 0;
            auto guard = loia::make_defer([dst, &i]() noexcept { loia::destroy_n(dst, i); });
            for (; i < n; ++i) {
                loia::construct_at(dst + i, val);
            }
            guard.dismiss();
        }
    }

    static void copy_construct_range(T *dst, const T *src, usize n) {
        if constexpr (is_trivially_copy_constructible_v<T>) {
            loia::mem_copy(dst, src, n * sizeof(T));
        } else if constexpr (is_nothrow_copy_constructible_v<T>) {
            for (usize i = 0; i < n; ++i) {
                loia::construct_at(dst + i, src[i]);
            }
        } else {
            usize i = 0;
            auto guard = loia::make_defer([dst, &i]() noexcept { loia::destroy_n(dst, i); });
            for (; i < n; ++i) {
                loia::construct_at(dst + i, src[i]);
            }
            guard.dismiss();
        }
    }

    static bool aliases_range(const void *p, const T *lo_ptr, const T *hi_ptr) noexcept {
        if (!p || lo_ptr == hi_ptr) return false;
        const uptr addr = reinterpret_cast<uptr>(p);
        return addr >= reinterpret_cast<uptr>(lo_ptr) && addr < reinterpret_cast<uptr>(hi_ptr);
    }

    template <class... Args>
    static consteval bool can_use_realloc_for_args() noexcept {
        if constexpr (sizeof...(Args) == 0) {
            return true;
        } else if constexpr (sizeof...(Args) == 1) {
            return ((SameAs<remove_cvref_t<Args>, T> || is_arithmetic_v<remove_cvref_t<Args>> || is_enum_v<remove_cvref_t<Args>> ||
                     is_null_pointer_v<remove_cvref_t<Args>>) &&
                    ...);
        } else {
            return ((is_arithmetic_v<remove_cvref_t<Args>> || is_enum_v<remove_cvref_t<Args>> || is_null_pointer_v<remove_cvref_t<Args>>) &&
                    ...);
        }
    }

    template <class... Args>
    bool any_arg_aliases_buffer(const Args &...args) const noexcept {
        return (aliases_range(loia::addressof(args), data_, data_ + size_) || ...);
    }

    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept {
        return detail::vec_grow_capacity(cap_, min_cap, max_size(), sizeof(T) <= 8 ? 8 : 4);
    }

    [[nodiscard]] bool reallocate_to(usize new_cap) noexcept {
        if constexpr (TriviallyRelocatable<T>) {
            void *storage = data_;
            if (!detail::vec_reallocate_trivial(storage, cap_, new_cap, sizeof(T), alignof(T))) return false;
            data_ = static_cast<T *>(storage);
            return true;
        } else {
            void *p = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!p) return false;
            T *new_data = static_cast<T *>(p);
            if (size_ > 0) {
                loia::relocate_n(data_, size_, new_data);
            }
            if (data_) {
                loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            }
            data_ = new_data;
            cap_ = new_cap;
            return true;
        }
    }

    template <class... Args>
    T *emplace_back_unchecked(Args &&...args) {
        T *slot = loia::construct_at(data_ + size_, loia::forward<Args>(args)...);
        ++size_;
        return slot;
    }

    template <class U>
    T *insert_impl(const T *pos, U &&val) {
        detail::debug_assert(pos >= data_ && pos <= data_ + size_);
        const usize idx = static_cast<usize>(pos - data_);
        if (size_ == cap_) {
            const usize new_cap = grow_capacity(size_ + 1);
            if (new_cap == 0) loia::oom_abort();
            void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!mem) loia::oom_abort();
            T *new_data = static_cast<T *>(mem);
            auto free_guard =
                loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
            loia::construct_at(new_data + idx, loia::forward<U>(val));
            free_guard.dismiss();
            if (idx > 0) {
                loia::relocate_n(data_, idx, new_data);
            }
            if (idx < size_) {
                loia::relocate_n(data_ + idx, size_ - idx, new_data + idx + 1);
            }
            if (data_) {
                loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            }
            data_ = new_data;
            cap_ = new_cap;
            ++size_;
            return data_ + idx;
        }
        if (idx == size_) {
            return emplace_back_unchecked(loia::forward<U>(val));
        }
        if constexpr (!is_nothrow_constructible_v<T, U &&>) {
            // Stage before shifting so a throwing constructor leaves [0, size_) completely untouched.
            T staged(loia::forward<U>(val));
            loia::relocate_backward_n(data_ + idx, size_ - idx, data_ + idx + 1);
            loia::construct_at(data_ + idx, loia::move(staged));
            ++size_;
            return data_ + idx;
        } else {
            const bool tail_alias = aliases_range(loia::addressof(val), data_ + idx, data_ + size_);
            const usize src_byte_off = tail_alias ? (reinterpret_cast<uptr>(loia::addressof(val)) - reinterpret_cast<uptr>(data_)) : 0;
            loia::relocate_backward_n(data_ + idx, size_ - idx, data_ + idx + 1);
            if (tail_alias) {
                using Ptr = conditional_t<is_lvalue_reference_v<U>, const T *, T *>;
                Ptr relocated = reinterpret_cast<Ptr>(reinterpret_cast<uptr>(data_) + src_byte_off + sizeof(T));
                if constexpr (is_lvalue_reference_v<U>) {
                    loia::construct_at(data_ + idx, *relocated);
                } else {
                    loia::construct_at(data_ + idx, loia::move(*relocated));
                }
            } else {
                loia::construct_at(data_ + idx, loia::forward<U>(val));
            }
            ++size_;
            return data_ + idx;
        }
    }

    friend struct RawLayout<Vec<T>>;
    T *data_ = nullptr;
    usize size_ = 0;
    usize cap_ = 0;
};

template <class T>
struct RawLayout<Vec<T>> {
    static_assert(__is_standard_layout(Vec<T>), "loia::Vec<T> must be standard-layout");
    static_assert(is_same_v<decltype(Vec<T>::data_), T *>, "loia::Vec<T>::data_ must be T *");
    static_assert(is_same_v<decltype(Vec<T>::size_), usize>, "loia::Vec<T>::size_ must be usize");

    static constexpr usize data_offset = __builtin_offsetof(Vec<T>, data_);
    static constexpr usize size_offset = __builtin_offsetof(Vec<T>, size_);
    static constexpr bool is_compact = (data_offset == 0) && (size_offset == sizeof(void *));

    static_assert(is_compact, "loia::Vec<T> compact layout invariant violated");
};

template <class T>
inline void swap(Vec<T> &lhs, Vec<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T>
struct IsTriviallyRelocatable<Vec<T>> : true_type {};

} // namespace loia
