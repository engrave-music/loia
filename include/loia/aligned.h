#pragma once

#include "loia/alloc.h"
#include "loia/optional.h"
#include "loia/span.h"
#include "loia/traits.h"
#include "loia/utility.h"
#include "loia/vec.h"

namespace loia {

template <usize Align, class T>
[[nodiscard]] constexpr T *assume_aligned(T *ptr) noexcept {
    static_assert(Align != 0 && (Align & (Align - 1)) == 0, "loia::assume_aligned requires a power-of-two alignment");
    if consteval {
        return ptr;
    }
    return static_cast<T *>(__builtin_assume_aligned(ptr, Align));
}

template <class T, usize N, usize Align>
struct alignas(Align) AlignedArray {
    static_assert(Align != 0 && (Align & (Align - 1)) == 0, "loia::AlignedArray requires a power-of-two alignment");
    static_assert(Align >= alignof(T), "loia::AlignedArray alignment must be at least alignof(T)");

    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    static constexpr usize alignment = Align;

    alignas(Align) T elems[N];

    [[nodiscard]] constexpr usize size() const noexcept { return N; }

    [[nodiscard]] constexpr bool empty() const noexcept { return false; }

    [[nodiscard]] constexpr T *data() noexcept [[clang::lifetimebound]] { return loia::assume_aligned<Align>(elems); }

    [[nodiscard]] constexpr const T *data() const noexcept [[clang::lifetimebound]] { return loia::assume_aligned<Align>(elems); }

    [[nodiscard]] constexpr T *begin() noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr const T *begin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr T *end() noexcept [[clang::lifetimebound]] { return data() + N; }

    [[nodiscard]] constexpr const T *end() const noexcept [[clang::lifetimebound]] { return data() + N; }

    [[nodiscard]] constexpr const T *cbegin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr const T *cend() const noexcept [[clang::lifetimebound]] { return data() + N; }

    [[nodiscard]] constexpr T &front() noexcept [[clang::lifetimebound]] { return elems[0]; }

    [[nodiscard]] constexpr const T &front() const noexcept [[clang::lifetimebound]] { return elems[0]; }

    [[nodiscard]] constexpr T &back() noexcept [[clang::lifetimebound]] { return elems[N - 1]; }

    [[nodiscard]] constexpr const T &back() const noexcept [[clang::lifetimebound]] { return elems[N - 1]; }

    [[nodiscard]] constexpr T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < N);
        return elems[i];
    }

    [[nodiscard]] constexpr const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < N);
        return elems[i];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= N) return nullopt;
        return elems[i];
    }

    [[nodiscard]] constexpr Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
        if (i >= N) return nullopt;
        return elems[i];
    }

    [[nodiscard]] constexpr Span<T, N> span() noexcept [[clang::lifetimebound]] { return Span<T, N>(data(), N); }

    [[nodiscard]] constexpr Span<const T, N> span() const noexcept [[clang::lifetimebound]] { return Span<const T, N>(data(), N); }

    [[nodiscard]] constexpr Span<T, N> as_span() noexcept [[clang::lifetimebound]] { return Span<T, N>(data(), N); }

    [[nodiscard]] constexpr Span<const T, N> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T, N>(data(), N); }

    constexpr operator Span<T, N>() noexcept [[clang::lifetimebound]] { return Span<T, N>(data(), N); }

    constexpr operator Span<const T, N>() const noexcept [[clang::lifetimebound]] { return Span<const T, N>(data(), N); }

    constexpr operator Span<T>() noexcept [[clang::lifetimebound]] { return Span<T>(data(), N); }

    constexpr operator Span<const T>() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), N); }

    constexpr void fill(const T &val) {
        for (usize i = 0; i < N; ++i) {
            elems[i] = val;
        }
    }

    constexpr void swap(AlignedArray &other) noexcept {
        for (usize i = 0; i < N; ++i) {
            loia::swap(elems[i], other.elems[i]);
        }
    }
};

template <class T, usize Align>
struct alignas(Align) AlignedArray<T, 0, Align> {
    static_assert(Align != 0 && (Align & (Align - 1)) == 0, "loia::AlignedArray requires a power-of-two alignment");
    static_assert(Align >= alignof(T), "loia::AlignedArray alignment must be at least alignof(T)");

    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    static constexpr usize alignment = Align;

    [[nodiscard]] constexpr usize size() const noexcept { return 0; }

    [[nodiscard]] constexpr bool empty() const noexcept { return true; }

    [[nodiscard]] constexpr T *data() noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *data() const noexcept { return nullptr; }

    [[nodiscard]] constexpr T *begin() noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *begin() const noexcept { return nullptr; }

    [[nodiscard]] constexpr T *end() noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *end() const noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *cbegin() const noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *cend() const noexcept { return nullptr; }

    [[nodiscard]] constexpr Optional<T &> get(usize) noexcept { return nullopt; }

    [[nodiscard]] constexpr Optional<const T &> get(usize) const noexcept { return nullopt; }

    [[nodiscard]] constexpr Span<T, 0> span() noexcept { return {}; }

    [[nodiscard]] constexpr Span<const T, 0> span() const noexcept { return {}; }

    [[nodiscard]] constexpr Span<T, 0> as_span() noexcept { return {}; }

    [[nodiscard]] constexpr Span<const T, 0> as_span() const noexcept { return {}; }

    constexpr operator Span<T, 0>() noexcept { return {}; }

    constexpr operator Span<const T, 0>() const noexcept { return {}; }

    constexpr operator Span<T>() noexcept { return {}; }

    constexpr operator Span<const T>() const noexcept { return {}; }

    constexpr void fill(const T &) noexcept {}

    constexpr void swap(AlignedArray &) noexcept {}
};

template <class T, usize N, usize Align>
constexpr void swap(AlignedArray<T, N, Align> &a, AlignedArray<T, N, Align> &b) noexcept {
    a.swap(b);
}

template <class T, usize N, usize Align>
    requires NothrowEqComparable<T, T>
[[nodiscard]] constexpr bool operator==(const AlignedArray<T, N, Align> &a, const AlignedArray<T, N, Align> &b) noexcept {
    if constexpr (N == 0) {
        return true;
    } else {
        for (usize i = 0; i < N; ++i) {
            if (!(a.elems[i] == b.elems[i])) return false;
        }
        return true;
    }
}

template <class T, usize N, usize Align>
    requires NothrowEqComparable<T, T>
[[nodiscard]] constexpr bool operator!=(const AlignedArray<T, N, Align> &a, const AlignedArray<T, N, Align> &b) noexcept {
    return !(a == b);
}

template <class T, usize N, usize Align>
struct IsTriviallyRelocatable<AlignedArray<T, N, Align>> : bool_constant<is_trivially_relocatable_v<T>> {};

// Contiguous owning dynamic array whose backing buffer is aligned to at least Align bytes.
// Keeps loia::Vec<T> single-parameter while providing explicit SIMD/cache-line alignment
// with zero per-allocation header overhead and direct Span<T> interop.
template <SingleObjectType T, usize Align>
struct AlignedVec {
    static_assert(Align != 0 && (Align & (Align - 1)) == 0, "loia::AlignedVec requires a power-of-two alignment");
    static_assert(Align >= alignof(T), "loia::AlignedVec alignment must be at least alignof(T)");

    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    static constexpr usize alignment = Align;

    constexpr AlignedVec() noexcept = default;

    explicit AlignedVec(usize count)
        requires(is_default_constructible_v<T>)
    {
        if (count == 0) return;
        reserve_exact(count);
        auto free_guard = loia::make_defer([this]() noexcept {
            loia::free_bytes(data_, cap_ * sizeof(T), Align);
            data_ = nullptr;
            cap_ = 0;
        });
        default_construct_range(data_, count);
        size_ = count;
        free_guard.dismiss();
    }

    AlignedVec(const T *first, const T *last)
        requires(is_copy_constructible_v<T>)
    {
        detail::debug_assert(first <= last);
        const usize n = static_cast<usize>(last - first);
        if (n == 0) return;
        reserve_exact(n);
        auto free_guard = loia::make_defer([this]() noexcept {
            loia::free_bytes(data_, cap_ * sizeof(T), Align);
            data_ = nullptr;
            cap_ = 0;
        });
        copy_construct_range(data_, first, n);
        size_ = n;
        free_guard.dismiss();
    }

    explicit AlignedVec(Span<const T> s)
        requires(is_copy_constructible_v<T>)
        : AlignedVec(s.data(), s.data() + s.size()) {}

    AlignedVec(const AlignedVec &other)
        requires(is_copy_constructible_v<T>)
    {
        if (other.size_ == 0) return;
        reserve_exact(other.size_);
        auto free_guard = loia::make_defer([this]() noexcept {
            loia::free_bytes(data_, cap_ * sizeof(T), Align);
            data_ = nullptr;
            cap_ = 0;
        });
        copy_construct_range(data_, other.data_, other.size_);
        size_ = other.size_;
        free_guard.dismiss();
    }

    AlignedVec &operator=(const AlignedVec &other)
        requires(is_copy_constructible_v<T>)
    {
        if (this == &other) return *this;
        assign(other.as_span());
        return *this;
    }

    AlignedVec(AlignedVec &&other) noexcept
        : data_(loia::exchange(other.data_, nullptr)), size_(loia::exchange(other.size_, 0)), cap_(loia::exchange(other.cap_, 0)) {}

    AlignedVec &operator=(AlignedVec &&other) noexcept {
        if (this == &other) return *this;
        T *new_data = loia::exchange(other.data_, nullptr);
        const usize new_size = loia::exchange(other.size_, 0);
        const usize new_cap = loia::exchange(other.cap_, 0);
        if (data_) {
            loia::destroy_n(data_, size_);
            loia::free_bytes(data_, cap_ * sizeof(T), Align);
        }
        data_ = new_data;
        size_ = new_size;
        cap_ = new_cap;
        return *this;
    }

    constexpr ~AlignedVec() noexcept {
        static_assert(NothrowRelocatable<T>, "loia::AlignedVec requires nothrow-movable, nothrow-destructible element types");
        if (data_) {
            destroy_nonempty();
        }
    }

    [[nodiscard]] static AlignedVec with_capacity(usize cap) noexcept {
        AlignedVec v;
        if (cap > 0) v.reserve_exact(cap);
        return v;
    }

    [[nodiscard]] static AlignedVec filled(usize count, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        AlignedVec v;
        if (count == 0) return v;
        v.reserve_exact(count);
        auto free_guard = loia::make_defer([&v]() noexcept {
            loia::free_bytes(v.data_, v.cap_ * sizeof(T), Align);
            v.data_ = nullptr;
            v.cap_ = 0;
        });
        fill_construct_range(v.data_, count, val);
        v.size_ = count;
        free_guard.dismiss();
        return v;
    }

    [[nodiscard]] static AlignedVec from_span(Span<const T> s)
        requires(is_copy_constructible_v<T>)
    {
        return AlignedVec(s);
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&> && ...)
    [[nodiscard]] static AlignedVec of(Args &&...args) {
        AlignedVec v;
        if constexpr (sizeof...(Args) > 0) {
            v.reserve_exact(sizeof...(Args));
            (v.emplace_back_unchecked(loia::forward<Args>(args)), ...);
        }
        return v;
    }

    [[nodiscard]] static constexpr usize max_size() noexcept { return static_cast<usize>(-1) / sizeof(T); }

    [[nodiscard]] constexpr T *data() noexcept [[clang::lifetimebound]] { return loia::assume_aligned<Align>(data_); }

    [[nodiscard]] constexpr const T *data() const noexcept [[clang::lifetimebound]] { return loia::assume_aligned<Align>(data_); }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize capacity() const noexcept { return cap_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr T *begin() noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr const T *begin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr T *end() noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] constexpr const T *end() const noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] constexpr const T *cbegin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr const T *cend() const noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] constexpr Span<T> as_span() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    [[nodiscard]] constexpr Span<const T> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    [[nodiscard]] constexpr Span<T> span() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    [[nodiscard]] constexpr Span<const T> span() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    constexpr operator Span<T>() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    constexpr operator Span<const T>() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    [[nodiscard]] T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data()[i];
    }

    [[nodiscard]] const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data()[i];
    }

    [[nodiscard]] Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data()[i];
    }

    [[nodiscard]] Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data()[i];
    }

    [[nodiscard]] T &front() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data()[0];
    }

    [[nodiscard]] const T &front() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data()[0];
    }

    [[nodiscard]] T &back() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data()[size_ - 1];
    }

    [[nodiscard]] const T &back() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data()[size_ - 1];
    }

    void clear() noexcept {
        if (size_ > 0) {
            loia::destroy_n(data_, size_);
            size_ = 0;
        }
    }

    [[nodiscard]] bool try_reserve_exact(usize new_cap) noexcept {
        if (new_cap <= cap_) return true;
        if (new_cap > max_size()) return false;
        return reallocate(new_cap);
    }

    [[nodiscard]] bool try_reserve(usize min_cap) noexcept {
        if (min_cap <= cap_) return true;
        const usize next = detail::vec_grow_capacity(cap_, min_cap, max_size(), initial_capacity());
        if (next == 0) return false;
        return reallocate(next);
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
            loia::free_bytes(data_, cap_ * sizeof(T), Align);
            data_ = nullptr;
            cap_ = 0;
            return;
        }
        loia::ignore = reallocate(size_);
    }

    void resize(usize new_size)
        requires(is_default_constructible_v<T>)
    {
        if (new_size < size_) {
            loia::destroy_n(data_ + new_size, size_ - new_size);
            size_ = new_size;
        } else if (new_size > size_) {
            reserve(new_size);
            default_construct_range(data_ + size_, new_size - size_);
            size_ = new_size;
        }
    }

    void resize(usize new_size, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (new_size < size_) {
            loia::destroy_n(data_ + new_size, size_ - new_size);
            size_ = new_size;
        } else if (new_size > size_) {
            if (aliases_element(loia::addressof(val))) {
                T copy(val);
                reserve(new_size);
                fill_construct_range(data_ + size_, new_size - size_, copy);
            } else {
                reserve(new_size);
                fill_construct_range(data_ + size_, new_size - size_, val);
            }
            size_ = new_size;
        }
    }

    void assign(Span<const T> s)
        requires(is_copy_constructible_v<T>)
    {
        const usize n = s.size();
        if (n == 0) {
            clear();
            return;
        }
        if (aliases_span(s)) {
            AlignedVec tmp(s);
            *this = loia::move(tmp);
            return;
        }
        if (n > cap_) {
            AlignedVec tmp(s);
            *this = loia::move(tmp);
            return;
        }
        clear();
        copy_construct_range(data_, s.data(), n);
        size_ = n;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    T &emplace_back(Args &&...args) {
        if (size_ == cap_) {
            if constexpr (sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, T> && ...)) {
                return emplace_back_grow_single(loia::forward<Args>(args)...);
            } else {
                T tmp(loia::forward<Args>(args)...);
                reserve(size_ + 1);
                return *loia::construct_at(data_ + size_++, loia::move(tmp));
            }
        }
        return *loia::construct_at(data_ + size_++, loia::forward<Args>(args)...);
    }

    void push_back(const T &val)
        requires(is_copy_constructible_v<T>)
    {
        loia::ignore = emplace_back(val);
    }

    void push_back(T &&val)
        requires(is_move_constructible_v<T>)
    {
        loia::ignore = emplace_back(loia::move(val));
    }

    [[nodiscard]] bool try_push_back(const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (size_ == cap_) {
            if (aliases_element(loia::addressof(val))) {
                T copy(val);
                if (!try_reserve(size_ + 1)) return false;
                loia::construct_at(data_ + size_++, loia::move(copy));
                return true;
            }
            if (!try_reserve(size_ + 1)) return false;
        }
        loia::construct_at(data_ + size_++, val);
        return true;
    }

    [[nodiscard]] bool try_push_back(T &&val)
        requires(is_move_constructible_v<T>)
    {
        if (size_ == cap_) {
            if (aliases_element(loia::addressof(val))) {
                T moved(loia::move(val));
                if (!try_reserve(size_ + 1)) return false;
                loia::construct_at(data_ + size_++, loia::move(moved));
                return true;
            }
            if (!try_reserve(size_ + 1)) return false;
        }
        loia::construct_at(data_ + size_++, loia::move(val));
        return true;
    }

    void pop_back() noexcept {
        detail::debug_assert(size_ > 0);
        --size_;
        loia::destroy_at(data_ + size_);
    }

    void swap(AlignedVec &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(size_, other.size_);
        loia::swap(cap_, other.cap_);
    }

private:
    static constexpr usize initial_capacity() noexcept {
        if constexpr (sizeof(T) == 0) return 4;
        const usize by_align = Align / sizeof(T);
        return by_align > 4 ? by_align : 4;
    }

    [[nodiscard]] bool aliases_element(const T *p) const noexcept {
        if (!data_ || size_ == 0 || !p) return false;
        const uptr addr = reinterpret_cast<uptr>(p);
        const uptr lo = reinterpret_cast<uptr>(data_);
        const uptr hi = reinterpret_cast<uptr>(data_ + size_);
        return addr >= lo && addr < hi;
    }

    [[nodiscard]] bool aliases_span(Span<const T> s) const noexcept {
        if (!data_ || size_ == 0 || s.empty()) return false;
        const uptr s_lo = reinterpret_cast<uptr>(s.data());
        const uptr s_hi = reinterpret_cast<uptr>(s.data() + s.size());
        const uptr d_lo = reinterpret_cast<uptr>(data_);
        const uptr d_hi = reinterpret_cast<uptr>(data_ + size_);
        return s_lo < d_hi && d_lo < s_hi;
    }

    template <class Arg>
    T &emplace_back_grow_single(Arg &&arg) {
        if (aliases_element(loia::addressof(arg))) {
            T tmp(loia::forward<Arg>(arg));
            reserve(size_ + 1);
            return *loia::construct_at(data_ + size_++, loia::move(tmp));
        }
        reserve(size_ + 1);
        return *loia::construct_at(data_ + size_++, loia::forward<Arg>(arg));
    }

    template <class Arg>
    void emplace_back_unchecked(Arg &&arg) {
        loia::construct_at(data_ + size_++, loia::forward<Arg>(arg));
    }

    static void default_construct_range(T *dst, usize count) {
        if constexpr (is_trivially_default_constructible_v<T> && is_trivially_destructible_v<T>) {
            loia::mem_set(dst, 0, count * sizeof(T));
        } else {
            usize constructed = 0;
            auto guard = loia::make_defer([&]() noexcept { loia::destroy_n(dst, constructed); });
            for (; constructed < count; ++constructed) {
                loia::construct_at(dst + constructed);
            }
            guard.dismiss();
        }
    }

    static void copy_construct_range(T *dst, const T *src, usize count) {
        if constexpr (is_trivially_copy_constructible_v<T> && is_trivially_destructible_v<T>) {
            loia::mem_copy(dst, src, count * sizeof(T));
        } else {
            usize constructed = 0;
            auto guard = loia::make_defer([&]() noexcept { loia::destroy_n(dst, constructed); });
            for (; constructed < count; ++constructed) {
                loia::construct_at(dst + constructed, src[constructed]);
            }
            guard.dismiss();
        }
    }

    static void fill_construct_range(T *dst, usize count, const T &val) {
        usize constructed = 0;
        auto guard = loia::make_defer([&]() noexcept { loia::destroy_n(dst, constructed); });
        for (; constructed < count; ++constructed) {
            loia::construct_at(dst + constructed, val);
        }
        guard.dismiss();
    }

    [[nodiscard]] bool reallocate(usize new_cap) noexcept {
        if constexpr (is_trivially_relocatable_v<T>) {
            void *raw = data_;
            if (!detail::vec_reallocate_trivial(raw, cap_, new_cap, sizeof(T), Align)) {
                return false;
            }
            data_ = static_cast<T *>(raw);
            return true;
        } else {
            void *mem = loia::alloc_bytes(new_cap * sizeof(T), Align);
            if (!mem) return false;
            T *next = static_cast<T *>(mem);
            if (size_ > 0) {
                loia::relocate_n(data_, size_, next);
            }
            if (data_) {
                loia::free_bytes(data_, cap_ * sizeof(T), Align);
            }
            data_ = next;
            cap_ = new_cap;
            return true;
        }
    }

    void destroy_nonempty() noexcept {
        loia::destroy_n(data_, size_);
        loia::free_bytes(data_, cap_ * sizeof(T), Align);
    }

    T *data_ = nullptr;
    usize size_ = 0;
    usize cap_ = 0;
};

template <SingleObjectType T, usize Align>
inline void swap(AlignedVec<T, Align> &a, AlignedVec<T, Align> &b) noexcept {
    a.swap(b);
}

template <SingleObjectType T, usize Align>
    requires NothrowEqComparable<T, T>
[[nodiscard]] inline bool operator==(const AlignedVec<T, Align> &a, const AlignedVec<T, Align> &b) noexcept {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i) {
        if (!(a[i] == b[i])) return false;
    }
    return true;
}

template <SingleObjectType T, usize Align>
    requires NothrowEqComparable<T, T>
[[nodiscard]] inline bool operator!=(const AlignedVec<T, Align> &a, const AlignedVec<T, Align> &b) noexcept {
    return !(a == b);
}

template <SingleObjectType T, usize Align>
struct IsTriviallyRelocatable<AlignedVec<T, Align>> : true_type {};

} // namespace loia
