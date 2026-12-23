export module loia.containers.seq;

import loia.core;
import loia.alloc;

export namespace loia {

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

export namespace loia {

template <class T, usize N>
    requires(N > 0)
struct SmallVec {
    static_assert(NothrowRelocatable<T>, "loia::SmallVec requires nothrow-movable, nothrow-destructible element types");

    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    static constexpr usize inline_capacity = N;

    constexpr SmallVec() noexcept = default;

    explicit SmallVec(usize count)
        requires(is_default_constructible_v<T>)
    {
        activate_inline_storage();
        if (count == 0) return;
        if (count > N) reserve_exact(count);
        auto free_guard = loia::make_defer([this]() noexcept {
            if (is_heap()) {
                loia::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
                cap_ = N;
                activate_inline_storage();
            }
        });
        default_construct_range(raw_data(), count);
        size_ = count;
        free_guard.dismiss();
    }

    SmallVec(const T *first, const T *last)
        requires(is_copy_constructible_v<T>)
    {
        activate_inline_storage();
        detail::debug_assert(first <= last);
        const usize n = static_cast<usize>(last - first);
        if (n == 0) return;
        if (n > N) reserve_exact(n);
        auto free_guard = loia::make_defer([this]() noexcept {
            if (is_heap()) {
                loia::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
                cap_ = N;
                activate_inline_storage();
            }
        });
        copy_construct_range(raw_data(), first, n);
        size_ = n;
        free_guard.dismiss();
    }

    explicit SmallVec(Span<const T> s)
        requires(is_copy_constructible_v<T>)
        : SmallVec(s.data(), s.data() + s.size()) {}

    SmallVec(const SmallVec &other)
        requires(is_copy_constructible_v<T>)
    {
        activate_inline_storage();
        if (other.size_ == 0) return;
        if (other.size_ > N) reserve_exact(other.size_);
        auto free_guard = loia::make_defer([this]() noexcept {
            if (is_heap()) {
                loia::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
                cap_ = N;
                activate_inline_storage();
            }
        });
        copy_construct_range(raw_data(), other.data(), other.size_);
        size_ = other.size_;
        free_guard.dismiss();
    }

    SmallVec &operator=(const SmallVec &other)
        requires(is_copy_constructible_v<T>)
    {
        if (this == &other) return *this;
        assign(other.as_span());
        return *this;
    }

    SmallVec(SmallVec &&other) noexcept {
        if (other.is_heap()) {
            storage_.heap_ptr = other.storage_.heap_ptr;
            size_ = other.size_;
            cap_ = other.cap_;
            other.size_ = 0;
            other.cap_ = N;
            other.activate_inline_storage();
        } else {
            activate_inline_storage();
            if (other.size_ > 0) {
                relocate_from_live(other.inline_data(), other.size_, inline_data_raw());
                size_ = other.size_;
                other.size_ = 0;
            }
        }
    }

    SmallVec &operator=(SmallVec &&other) noexcept {
        if (this == loia::addressof(other)) return *this;
        if (other.is_heap()) {
            // Detach incoming heap storage before destroying old storage: other may live inside *this.
            T *new_ptr = other.storage_.heap_ptr;
            const usize new_size = other.size_;
            const usize new_cap = other.cap_;
            other.size_ = 0;
            other.cap_ = N;
            other.activate_inline_storage();
            if (size_ > 0) {
                loia::destroy_n(data(), size_);
                size_ = 0;
            }
            if (is_heap()) {
                loia::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
            }
            storage_.heap_ptr = new_ptr;
            size_ = new_size;
            cap_ = new_cap;
            return *this;
        }
        if (is_heap()) {
            // *this is heap and other is inline; other may live inside *this's heap buffer.
            // Relocate other into our unused inline storage before destroying the old heap buffer.
            T *old_ptr = storage_.heap_ptr;
            const usize old_size = size_;
            const usize old_cap = cap_;
            const usize new_size = other.size_;
            activate_inline_storage();
            if (new_size > 0) {
                relocate_from_live(other.inline_data(), new_size, inline_data_raw());
                other.size_ = 0;
            }
            size_ = new_size;
            cap_ = N;
            if (old_size > 0) {
                loia::destroy_n(old_ptr, old_size);
            }
            loia::free_bytes(old_ptr, old_cap * sizeof(T), alignof(T));
            return *this;
        }
        if (size_ == 0) {
            if (other.size_ > 0) {
                activate_inline_storage();
                relocate_from_live(other.inline_data(), other.size_, inline_data_raw());
                size_ = other.size_;
                other.size_ = 0;
            }
            return *this;
        }
        if (other.size_ == 0) {
            loia::destroy_n(inline_data(), size_);
            size_ = 0;
            return *this;
        }
        // Both inline and non-empty: destroying *this's elements may destroy other via owned storage.
        SmallVec tmp(loia::move(other));
        loia::destroy_n(inline_data(), size_);
        size_ = 0;
        relocate_from_live(tmp.inline_data(), tmp.size_, inline_data_raw());
        size_ = tmp.size_;
        tmp.size_ = 0;
        return *this;
    }

    constexpr ~SmallVec() noexcept {
        if (size_ > 0 || is_heap()) {
            destroy_nonempty();
        }
    }

    [[nodiscard]] static SmallVec with_capacity(usize cap) noexcept {
        SmallVec v;
        if (cap > N) v.reserve_exact(cap);
        return v;
    }

    [[nodiscard]] static SmallVec filled(usize count, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        SmallVec v;
        if (count == 0) return v;
        v.activate_inline_storage();
        if (count > N) v.reserve_exact(count);
        auto free_guard = loia::make_defer([&v]() noexcept {
            if (v.is_heap()) {
                loia::free_bytes(v.storage_.heap_ptr, v.cap_ * sizeof(T), alignof(T));
                v.cap_ = N;
                v.activate_inline_storage();
            }
        });
        fill_construct_range(v.raw_data(), count, val);
        v.size_ = count;
        free_guard.dismiss();
        return v;
    }

    [[nodiscard]] static SmallVec from_span(Span<const T> s)
        requires(is_copy_constructible_v<T>)
    {
        return SmallVec(s);
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&> && ...)
    [[nodiscard]] static SmallVec of(Args &&...args) {
        SmallVec v;
        if constexpr (sizeof...(Args) > 0) {
            if constexpr (sizeof...(Args) > N) {
                v.reserve_exact(sizeof...(Args));
            }
            (v.emplace_back_unchecked(loia::forward<Args>(args)), ...);
        }
        return v;
    }

    [[nodiscard]] static constexpr usize max_size() noexcept { return static_cast<usize>(-1) / sizeof(T); }

    [[nodiscard]] constexpr bool is_heap() const noexcept { return cap_ > N; }

    [[nodiscard]] T *data() noexcept [[clang::lifetimebound]] { return is_heap() ? storage_.heap_ptr : inline_data(); }

    [[nodiscard]] const T *data() const noexcept [[clang::lifetimebound]] { return is_heap() ? storage_.heap_ptr : inline_data(); }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize capacity() const noexcept { return cap_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] T *begin() noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] const T *begin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] T *end() noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] const T *end() const noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] const T *cbegin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] const T *cend() const noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] Span<T> as_span() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    [[nodiscard]] Span<const T> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    [[nodiscard]] Span<T> span() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    [[nodiscard]] Span<const T> span() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    operator Span<T>() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    operator Span<const T>() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    [[nodiscard]] T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data()[i];
    }

    [[nodiscard]] const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data()[i];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data()[i];
    }

    [[nodiscard]] constexpr Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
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
        if (!is_heap()) return;
        if (size_ <= N) {
            T *old_ptr = storage_.heap_ptr;
            const usize old_cap = cap_;
            activate_inline_storage();
            if (size_ > 0) {
                loia::relocate_n(old_ptr, size_, inline_data_raw());
            }
            loia::free_bytes(old_ptr, old_cap * sizeof(T), alignof(T));
            cap_ = N;
            return;
        }
        if (size_ < cap_) {
            loia::ignore = reallocate_to(size_);
        }
    }

    void clear() noexcept {
        if (size_ > 0) {
            loia::destroy_n(data(), size_);
            size_ = 0;
        }
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    [[nodiscard]] T *try_emplace_back(Args &&...args) [[clang::lifetimebound]] {
        if (size_ < cap_) {
            return emplace_back_unchecked(loia::forward<Args>(args)...);
        }
        const usize new_cap = grow_capacity(size_ + 1);
        if (new_cap == 0) return nullptr;
        if constexpr (can_use_realloc_for_args<Args...>()) {
            if (is_heap() && !any_arg_aliases_buffer(args...)) {
                if (!reallocate_to(new_cap)) return nullptr;
                return emplace_back_unchecked(loia::forward<Args>(args)...);
            }
        }
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return nullptr;
        T *new_data = static_cast<T *>(mem);
        auto free_guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
        T *slot = loia::construct_at(new_data + size_, loia::forward<Args>(args)...);
        free_guard.dismiss();
        const bool was_heap = is_heap();
        T *old_data = data();
        if (size_ > 0) {
            loia::relocate_n(old_data, size_, new_data);
        }
        if (was_heap) {
            loia::free_bytes(old_data, cap_ * sizeof(T), alignof(T));
        }
        storage_.heap_ptr = new_data;
        cap_ = new_cap;
        ++size_;
        return slot;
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
        loia::destroy_at(data() + size_);
    }

    void swap_remove(usize i) noexcept {
        detail::debug_assert(i < size_);
        T *ptr = data();
        const usize last = size_ - 1;
        loia::destroy_at(ptr + i);
        if (i != last) {
            loia::relocate_at(ptr + last, ptr + i);
        }
        size_ = last;
    }

    [[nodiscard]] bool try_resize(usize n)
        requires(is_default_constructible_v<T>)
    {
        if (n < size_) {
            loia::destroy_n(data() + n, size_ - n);
            size_ = n;
            return true;
        }
        if (n == size_) return true;
        if (!try_reserve(n)) return false;
        if (size_ == 0 && !is_heap()) activate_inline_storage();
        default_construct_range(raw_slot(size_), n - size_);
        size_ = n;
        return true;
    }

    [[nodiscard]] bool try_resize(usize n, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (n < size_) {
            loia::destroy_n(data() + n, size_ - n);
            size_ = n;
            return true;
        }
        if (n == size_) return true;
        T *old_data = data();
        const bool aliases = aliases_range(loia::addressof(val), old_data, old_data + size_);
        const usize byte_off = aliases ? (reinterpret_cast<uptr>(loia::addressof(val)) - reinterpret_cast<uptr>(old_data)) : 0;
        if (!try_reserve(n)) return false;
        if (size_ == 0 && !is_heap()) activate_inline_storage();
        T *cur_data = raw_data();
        const T *src = aliases ? reinterpret_cast<const T *>(reinterpret_cast<uptr>(cur_data) + byte_off) : loia::addressof(val);
        fill_construct_range(cur_data + size_, n - size_, *src);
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
            loia::destroy_n(data() + n, size_ - n);
            size_ = n;
            return;
        }
        if (n > cap_) reserve(n);
        if (size_ == 0 && !is_heap() && n > 0) activate_inline_storage();
        size_ = n;
    }

    void append_range(Span<const T> src)
        requires(is_copy_constructible_v<T>)
    {
        const usize n = src.size();
        if (n == 0) return;
        if (n > max_size() - size_) loia::oom_abort();
        T *old_data = data();
        const bool aliases = aliases_range(src.data(), old_data, old_data + size_);
        const usize off = aliases ? static_cast<usize>(src.data() - old_data) : 0;
        reserve(size_ + n);
        if (size_ == 0 && !is_heap()) activate_inline_storage();
        T *cur_data = raw_data();
        const T *s = aliases ? (data() + off) : src.data();
        copy_construct_range(cur_data + size_, s, n);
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
        T *cur = data();
        if (aliases_range(src.data(), cur, cur + size_)) {
            if (src.data() == cur) {
                if (n < size_) {
                    loia::destroy_n(cur + n, size_ - n);
                    size_ = n;
                }
                return;
            }
            SmallVec tmp = SmallVec::from_span(src);
            *this = loia::move(tmp);
            return;
        }
        clear();
        reserve(n);
        if (!is_heap()) activate_inline_storage();
        copy_construct_range(raw_data(), src.data(), n);
        size_ = n;
    }

    T *insert(const T *pos, const T &val) [[clang::lifetimebound]] requires(is_copy_constructible_v<T>) { return insert_impl(pos, val); }

    T *insert(const T *pos, T &&val)
        [[clang::lifetimebound]] requires(is_move_constructible_v<T>) { return insert_impl(pos, loia::move(val)); }

    T *erase(const T *pos) noexcept [[clang::lifetimebound]] {
        T *ptr = data();
        detail::debug_assert(pos >= ptr && pos < ptr + size_);
        const usize idx = static_cast<usize>(pos - ptr);
        loia::destroy_at(ptr + idx);
        const usize tail = size_ - idx - 1;
        if (tail > 0) {
            loia::relocate_n(ptr + idx + 1, tail, ptr + idx);
        }
        --size_;
        return ptr + idx;
    }

    T *erase(const T *first, const T *last) noexcept [[clang::lifetimebound]] {
        T *ptr = data();
        detail::debug_assert(first >= ptr && first <= last && last <= ptr + size_);
        const usize idx = static_cast<usize>(first - ptr);
        const usize count = static_cast<usize>(last - first);
        if (count == 0) return ptr + idx;
        loia::destroy_n(ptr + idx, count);
        const usize tail = size_ - (idx + count);
        if (tail > 0) {
            loia::relocate_n(ptr + idx + count, tail, ptr + idx);
        }
        size_ -= count;
        return ptr + idx;
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        T *ptr = data();
        usize write = 0;
        const usize n = size_;
        while (write < n && !static_cast<bool>(pred(ptr[write]))) {
            ++write;
        }
        if (write == n) return 0;
        if constexpr (is_trivially_copyable_v<T>) {
            usize read = write + 1;
            auto guard = loia::make_defer([this, ptr, n, &write, &read]() noexcept {
                const usize rem = n - read;
                if (rem > 0) {
                    loia::mem_move(static_cast<void *>(ptr + write), static_cast<const void *>(ptr + read), rem * sizeof(T));
                }
                size_ = write + rem;
            });
            for (; read < n; ++read) {
                if (!static_cast<bool>(pred(ptr[read]))) {
                    loia::mem_move(static_cast<void *>(ptr + write), static_cast<const void *>(ptr + read), sizeof(T));
                    ++write;
                }
            }
            guard.dismiss();
            const usize removed = n - write;
            size_ = write;
            return removed;
        } else if constexpr (is_move_assignable_v<T>) {
            usize read = write + 1;
            auto guard = loia::make_defer([this, ptr, n, &write, &read]() noexcept {
                for (; read < n; ++read) {
                    ptr[write] = loia::move(ptr[read]);
                    ++write;
                }
                loia::destroy_n(ptr + write, n - write);
                size_ = write;
            });
            for (; read < n; ++read) {
                if (!static_cast<bool>(pred(ptr[read]))) {
                    ptr[write] = loia::move(ptr[read]);
                    ++write;
                }
            }
            guard.dismiss();
            const usize removed = n - write;
            loia::destroy_n(ptr + write, removed);
            size_ = write;
            return removed;
        } else {
            usize read = write + 1;
            auto guard = loia::make_defer([this, ptr, n, &write, &read]() noexcept {
                for (; read < n; ++read) {
                    loia::construct_at(ptr + write, loia::move(ptr[read]));
                    loia::destroy_at(ptr + read);
                    ++write;
                }
                size_ = write;
            });
            loia::destroy_at(ptr + write);
            for (; read < n; ++read) {
                if (static_cast<bool>(pred(ptr[read]))) {
                    loia::destroy_at(ptr + read);
                } else {
                    loia::construct_at(ptr + write, loia::move(ptr[read]));
                    loia::destroy_at(ptr + read);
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

    void swap(SmallVec &other) noexcept {
        if (this == &other) return;
        const bool a_heap = is_heap();
        const bool b_heap = other.is_heap();
        if (a_heap && b_heap) {
            loia::swap(storage_.heap_ptr, other.storage_.heap_ptr);
            loia::swap(size_, other.size_);
            loia::swap(cap_, other.cap_);
            return;
        }
        if (!a_heap && !b_heap) {
            alignas(T) unsigned char tmp_buf[sizeof(T) * N];
            T *tmp_raw = reinterpret_cast<T *>(tmp_buf);
            if (size_ > 0) loia::relocate_n(inline_data(), size_, tmp_raw);
            if (other.size_ > 0) {
                if (size_ == 0) activate_inline_storage();
                loia::relocate_n(other.inline_data(), other.size_, inline_data_raw());
            }
            if (size_ > 0) {
                if (other.size_ == 0) other.activate_inline_storage();
                loia::relocate_n(__builtin_launder(tmp_raw), size_, other.inline_data_raw());
            }
            loia::swap(size_, other.size_);
            return;
        }
        if (a_heap) {
            T *hp = storage_.heap_ptr;
            const usize hc = cap_;
            const usize hs = size_;
            activate_inline_storage();
            if (other.size_ > 0) {
                relocate_from_live(other.inline_data(), other.size_, inline_data_raw());
            }
            size_ = other.size_;
            cap_ = N;
            other.storage_.heap_ptr = hp;
            other.size_ = hs;
            other.cap_ = hc;
        } else {
            other.swap(*this);
        }
    }

    friend bool operator==(const SmallVec &lhs, const SmallVec &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        if (lhs.size_ != rhs.size_) return false;
        const T *a = lhs.data();
        const T *b = rhs.data();
        for (usize i = 0; i < lhs.size_; ++i) {
            if (!static_cast<bool>(a[i] == b[i])) return false;
        }
        return true;
    }

    friend bool operator!=(const SmallVec &lhs, const SmallVec &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        return !(lhs == rhs);
    }

    friend bool operator<(const SmallVec &lhs, const SmallVec &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        const T *a = lhs.data();
        const T *b = rhs.data();
        const usize n = lhs.size_ < rhs.size_ ? lhs.size_ : rhs.size_;
        for (usize i = 0; i < n; ++i) {
            if (static_cast<bool>(a[i] < b[i])) return true;
            if (static_cast<bool>(b[i] < a[i])) return false;
        }
        return lhs.size_ < rhs.size_;
    }

    friend bool operator<=(const SmallVec &lhs, const SmallVec &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return !(rhs < lhs);
    }

    friend bool operator>(const SmallVec &lhs, const SmallVec &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return rhs < lhs;
    }

    friend bool operator>=(const SmallVec &lhs, const SmallVec &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return !(lhs < rhs);
    }

private:
    void destroy_nonempty() noexcept {
        if (size_ > 0) {
            loia::destroy_n(data(), size_);
        }
        if (is_heap()) {
            loia::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
        }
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

    static void relocate_from_live(T *src, usize count, T *dst) noexcept { loia::relocate_n(src, count, dst); }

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
        const T *ptr = data();
        return (aliases_range(loia::addressof(args), ptr, ptr + size_) || ...);
    }

    void activate_inline_storage() noexcept { ::new (static_cast<void *>(&storage_.inline_buf), detail::PlacementTag{}) InlineBuf; }

    [[nodiscard]] T *inline_data_raw() noexcept { return reinterpret_cast<T *>(storage_.inline_buf.bytes); }

    [[nodiscard]] T *inline_slot_raw(usize i) noexcept { return inline_data_raw() + i; }

    [[nodiscard]] T *raw_data() noexcept { return is_heap() ? storage_.heap_ptr : inline_data_raw(); }

    [[nodiscard]] T *raw_slot(usize i) noexcept { return raw_data() + i; }

    [[nodiscard]] T *inline_data() noexcept {
        return size_ > 0 ? __builtin_launder(reinterpret_cast<T *>(storage_.inline_buf.bytes)) : inline_data_raw();
    }

    [[nodiscard]] const T *inline_data() const noexcept {
        return size_ > 0 ? __builtin_launder(reinterpret_cast<const T *>(storage_.inline_buf.bytes)) :
                           reinterpret_cast<const T *>(storage_.inline_buf.bytes);
    }

    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept {
        constexpr usize kMax = max_size();
        if (min_cap > kMax) return 0;
        const usize half = cap_ >> 1;
        usize grown = (half > kMax - cap_) ? kMax : (cap_ + half);
        if (grown < min_cap) grown = min_cap;
        return grown;
    }

    [[nodiscard]] bool reallocate_to(usize new_cap) noexcept {
        if (!is_heap()) {
            void *p = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!p) return false;
            T *new_data = static_cast<T *>(p);
            if (size_ > 0) {
                loia::relocate_n(inline_data(), size_, new_data);
            }
            storage_.heap_ptr = new_data;
            cap_ = new_cap;
            return true;
        }
        if constexpr (TriviallyRelocatable<T>) {
            void *p = loia::realloc_bytes(storage_.heap_ptr, cap_ * sizeof(T), new_cap * sizeof(T), alignof(T));
            if (!p) return false;
            storage_.heap_ptr = static_cast<T *>(p);
            cap_ = new_cap;
            return true;
        } else {
            void *p = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!p) return false;
            T *new_data = static_cast<T *>(p);
            if (size_ > 0) {
                loia::relocate_n(storage_.heap_ptr, size_, new_data);
            }
            loia::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
            storage_.heap_ptr = new_data;
            cap_ = new_cap;
            return true;
        }
    }

    template <class... Args>
    T *emplace_back_unchecked(Args &&...args) {
        if (size_ == 0 && !is_heap()) activate_inline_storage();
        T *slot = loia::construct_at(raw_slot(size_), loia::forward<Args>(args)...);
        ++size_;
        return slot;
    }

    template <class U>
    T *insert_impl(const T *pos, U &&val) {
        T *cur = data();
        detail::debug_assert(pos >= cur && pos <= cur + size_);
        const usize idx = static_cast<usize>(pos - cur);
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
                loia::relocate_n(cur, idx, new_data);
            }
            if (idx < size_) {
                loia::relocate_n(cur + idx, size_ - idx, new_data + idx + 1);
            }
            if (is_heap()) {
                loia::free_bytes(cur, cap_ * sizeof(T), alignof(T));
            }
            storage_.heap_ptr = new_data;
            cap_ = new_cap;
            ++size_;
            return new_data + idx;
        }
        if (idx == size_) {
            return emplace_back_unchecked(loia::forward<U>(val));
        }
        if constexpr (!is_nothrow_constructible_v<T, U &&>) {
            T staged(loia::forward<U>(val));
            loia::relocate_backward_n(cur + idx, size_ - idx, cur + idx + 1);
            loia::construct_at(cur + idx, loia::move(staged));
            ++size_;
            return cur + idx;
        } else {
            const bool tail_alias = aliases_range(loia::addressof(val), cur + idx, cur + size_);
            const usize src_byte_off = tail_alias ? (reinterpret_cast<uptr>(loia::addressof(val)) - reinterpret_cast<uptr>(cur)) : 0;
            loia::relocate_backward_n(cur + idx, size_ - idx, cur + idx + 1);
            if (tail_alias) {
                using Ptr = conditional_t<is_lvalue_reference_v<U>, const T *, T *>;
                Ptr relocated = reinterpret_cast<Ptr>(reinterpret_cast<uptr>(cur) + src_byte_off + sizeof(T));
                if constexpr (is_lvalue_reference_v<U>) {
                    loia::construct_at(cur + idx, *relocated);
                } else {
                    loia::construct_at(cur + idx, loia::move(*relocated));
                }
            } else {
                loia::construct_at(cur + idx, loia::forward<U>(val));
            }
            ++size_;
            return cur + idx;
        }
    }

    struct InlineBuf {
        alignas(T) unsigned char bytes[sizeof(T) * N];
    };

    union Storage {
        unsigned char empty_ = 0;
        InlineBuf inline_buf;
        T *heap_ptr;

        constexpr Storage() noexcept : empty_(0) {}
    };

    usize size_ = 0;
    usize cap_ = N;
    Storage storage_{};
};

template <class T, usize N>
    requires(N > 0)
inline void swap(SmallVec<T, N> &lhs, SmallVec<T, N> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class T, usize N>
    requires(N > 0)
struct IsTriviallyRelocatable<SmallVec<T, N>> : bool_constant<is_trivially_relocatable_v<T>> {};

} // namespace loia

export namespace loia {

// Contiguous power-of-two circular buffer deque.
// Unlike std::deque, growth relocates elements and push_front/pop_front invalidate iterators.
template <class T>
class Ring {
public:
    template <bool IsConst>
    class IteratorImpl {
        friend class Ring;
        friend class IteratorImpl<true>;

    public:
        using value_type = T;
        using difference_type = isize;
        using pointer = conditional_t<IsConst, const T *, T *>;
        using reference = conditional_t<IsConst, const T &, T &>;

        constexpr IteratorImpl() noexcept = default;

        template <bool OtherConst>
            requires(IsConst && !OtherConst)
        constexpr IteratorImpl(const IteratorImpl<OtherConst> &other) noexcept
            : data_(other.data_), mask_(other.mask_), head_(other.head_), idx_(other.idx_) {}

        [[nodiscard]] reference operator*() const noexcept {
            detail::debug_assert(data_ != nullptr);
            return data_[(head_ + idx_) & mask_];
        }

        [[nodiscard]] pointer operator->() const noexcept {
            detail::debug_assert(data_ != nullptr);
            return loia::addressof(data_[(head_ + idx_) & mask_]);
        }

        [[nodiscard]] reference operator[](difference_type n) const noexcept {
            detail::debug_assert(data_ != nullptr);
            const usize target = static_cast<usize>(static_cast<isize>(idx_) + n);
            return data_[(head_ + target) & mask_];
        }

        IteratorImpl &operator++() noexcept {
            ++idx_;
            return *this;
        }

        IteratorImpl operator++(int) noexcept {
            IteratorImpl tmp(*this);
            ++idx_;
            return tmp;
        }

        IteratorImpl &operator--() noexcept {
            --idx_;
            return *this;
        }

        IteratorImpl operator--(int) noexcept {
            IteratorImpl tmp(*this);
            --idx_;
            return tmp;
        }

        IteratorImpl &operator+=(difference_type n) noexcept {
            idx_ = static_cast<usize>(static_cast<isize>(idx_) + n);
            return *this;
        }

        IteratorImpl &operator-=(difference_type n) noexcept {
            idx_ = static_cast<usize>(static_cast<isize>(idx_) - n);
            return *this;
        }

        [[nodiscard]] friend IteratorImpl operator+(const IteratorImpl &it, difference_type n) noexcept {
            IteratorImpl tmp(it);
            tmp += n;
            return tmp;
        }

        [[nodiscard]] friend IteratorImpl operator+(difference_type n, const IteratorImpl &it) noexcept { return it + n; }

        [[nodiscard]] friend IteratorImpl operator-(const IteratorImpl &it, difference_type n) noexcept {
            IteratorImpl tmp(it);
            tmp -= n;
            return tmp;
        }

        [[nodiscard]] friend difference_type operator-(const IteratorImpl &a, const IteratorImpl &b) noexcept {
            detail::debug_assert(a.data_ == b.data_ && a.head_ == b.head_);
            return static_cast<difference_type>(a.idx_) - static_cast<difference_type>(b.idx_);
        }

        [[nodiscard]] friend bool operator==(const IteratorImpl &a, const IteratorImpl &b) noexcept {
            return a.data_ == b.data_ && a.idx_ == b.idx_;
        }

        [[nodiscard]] friend bool operator!=(const IteratorImpl &a, const IteratorImpl &b) noexcept { return !(a == b); }

        [[nodiscard]] friend bool operator<(const IteratorImpl &a, const IteratorImpl &b) noexcept {
            detail::debug_assert(a.data_ == b.data_ && a.head_ == b.head_);
            return a.idx_ < b.idx_;
        }

        [[nodiscard]] friend bool operator<=(const IteratorImpl &a, const IteratorImpl &b) noexcept { return !(b < a); }

        [[nodiscard]] friend bool operator>(const IteratorImpl &a, const IteratorImpl &b) noexcept { return b < a; }

        [[nodiscard]] friend bool operator>=(const IteratorImpl &a, const IteratorImpl &b) noexcept { return !(a < b); }

    private:
        constexpr IteratorImpl(pointer data, usize mask, usize head, usize idx) noexcept
            : data_(data), mask_(mask), head_(head), idx_(idx) {}

        pointer data_ = nullptr;
        usize mask_ = 0;
        usize head_ = 0;
        usize idx_ = 0;
    };

    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using Iterator = IteratorImpl<false>;
    using ConstIterator = IteratorImpl<true>;
    using iterator = Iterator;
    using const_iterator = ConstIterator;

    constexpr Ring() noexcept = default;

    Ring(const Ring &other)
        requires(is_copy_constructible_v<T>)
    {
        if (other.size_ == 0) return;
        const usize new_cap = pow2_ceil(other.size_);
        if (new_cap == 0) loia::oom_abort();
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) loia::oom_abort();
        T *new_data = static_cast<T *>(mem);
        auto free_guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
        copy_from_ring(other, new_data);
        free_guard.dismiss();
        data_ = new_data;
        head_ = 0;
        size_ = other.size_;
        cap_ = new_cap;
    }

    Ring &operator=(const Ring &other)
        requires(is_copy_constructible_v<T>)
    {
        if (this == loia::addressof(other)) return *this;
        // Copy before releasing *this so indirect self-containment (e.g. roots = roots.front()->children) cannot UAF.
        Ring tmp(other);
        swap(tmp);
        return *this;
    }

    Ring(Ring &&other) noexcept
        : data_(loia::exchange(other.data_, nullptr)), head_(loia::exchange(other.head_, 0)), size_(loia::exchange(other.size_, 0)),
          cap_(loia::exchange(other.cap_, 0)) {}

    Ring &operator=(Ring &&other) noexcept {
        if (this == loia::addressof(other)) return *this;
        // Detach incoming storage before destroying old storage: other may live inside *this.
        T *new_data = loia::exchange(other.data_, nullptr);
        const usize new_head = loia::exchange(other.head_, 0);
        const usize new_size = loia::exchange(other.size_, 0);
        const usize new_cap = loia::exchange(other.cap_, 0);
        if (data_) {
            destroy_elements();
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        head_ = new_head;
        size_ = new_size;
        cap_ = new_cap;
        return *this;
    }

    constexpr ~Ring() noexcept {
        static_assert(NothrowRelocatable<T>, "loia::Ring requires nothrow-movable, nothrow-destructible element types");
        if (data_) {
            destroy_elements();
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
    }

    [[nodiscard]] static Ring with_capacity(usize min_cap) noexcept {
        Ring r;
        if (min_cap > 0) r.reserve(min_cap);
        return r;
    }

    [[nodiscard]] static constexpr usize max_size() noexcept {
        constexpr usize kRawMax = static_cast<usize>(-1) / sizeof(T);
        if constexpr (kRawMax == 0) {
            return 0;
        } else {
            usize p = usize{1} << (sizeof(usize) * 8 - 1);
            while (p > kRawMax) {
                p >>= 1;
            }
            return p;
        }
    }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize capacity() const noexcept { return cap_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] Iterator begin() noexcept [[clang::lifetimebound]] { return Iterator(data_, cap_ > 0 ? cap_ - 1 : 0, head_, 0); }

    [[nodiscard]] ConstIterator begin() const noexcept [[clang::lifetimebound]] {
        return ConstIterator(data_, cap_ > 0 ? cap_ - 1 : 0, head_, 0);
    }

    [[nodiscard]] Iterator end() noexcept [[clang::lifetimebound]] { return Iterator(data_, cap_ > 0 ? cap_ - 1 : 0, head_, size_); }

    [[nodiscard]] ConstIterator end() const noexcept [[clang::lifetimebound]] {
        return ConstIterator(data_, cap_ > 0 ? cap_ - 1 : 0, head_, size_);
    }

    [[nodiscard]] ConstIterator cbegin() const noexcept [[clang::lifetimebound]] { return begin(); }

    [[nodiscard]] ConstIterator cend() const noexcept [[clang::lifetimebound]] { return end(); }

    [[nodiscard]] T &front() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[head_];
    }

    [[nodiscard]] const T &front() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[head_];
    }

    [[nodiscard]] T &back() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[(head_ + size_ - 1) & (cap_ - 1)];
    }

    [[nodiscard]] const T &back() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[(head_ + size_ - 1) & (cap_ - 1)];
    }

    [[nodiscard]] T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data_[(head_ + i) & (cap_ - 1)];
    }

    [[nodiscard]] const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data_[(head_ + i) & (cap_ - 1)];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data_[(head_ + i) & (cap_ - 1)];
    }

    [[nodiscard]] constexpr Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data_[(head_ + i) & (cap_ - 1)];
    }

    [[nodiscard]] bool try_reserve(usize min_cap) noexcept {
        if (min_cap <= cap_) return true;
        const usize new_cap = grow_capacity(min_cap);
        if (new_cap == 0) return false;
        return reallocate_to(new_cap);
    }

    void reserve(usize min_cap) noexcept {
        if (!try_reserve(min_cap)) loia::oom_abort();
    }

    void shrink_to_fit() noexcept {
        if (size_ == 0) {
            if (data_) {
                loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
                data_ = nullptr;
                head_ = 0;
                cap_ = 0;
            }
            return;
        }
        const usize target = pow2_ceil(size_);
        if (target >= cap_) return;
        loia::ignore = reallocate_to(target);
    }

    void clear() noexcept {
        if (size_ > 0) {
            destroy_elements();
            size_ = 0;
        }
        head_ = 0;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    [[nodiscard]] T *try_emplace_back(Args &&...args) [[clang::lifetimebound]] {
        if (size_ < cap_) {
            const usize idx = (head_ + size_) & (cap_ - 1);
            T *slot = loia::construct_at(data_ + idx, loia::forward<Args>(args)...);
            ++size_;
            return slot;
        }
        const usize new_cap = grow_capacity(size_ + 1);
        if (new_cap == 0) return nullptr;
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return nullptr;
        T *new_data = static_cast<T *>(mem);
        auto free_guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
        // Construct the new element before relocating old elements so aliasing args (e.g. ring.front()) remain valid.
        T *slot = loia::construct_at(new_data + size_, loia::forward<Args>(args)...);
        free_guard.dismiss();
        relocate_elements_to(new_data);
        if (data_) {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        head_ = 0;
        cap_ = new_cap;
        ++size_;
        return slot;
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

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    [[nodiscard]] T *try_emplace_front(Args &&...args) [[clang::lifetimebound]] {
        if (size_ < cap_) {
            const usize new_head = (head_ + cap_ - 1) & (cap_ - 1);
            T *slot = loia::construct_at(data_ + new_head, loia::forward<Args>(args)...);
            head_ = new_head;
            ++size_;
            return slot;
        }
        const usize new_cap = grow_capacity(size_ + 1);
        if (new_cap == 0) return nullptr;
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return nullptr;
        T *new_data = static_cast<T *>(mem);
        auto free_guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
        T *slot = loia::construct_at(new_data, loia::forward<Args>(args)...);
        free_guard.dismiss();
        relocate_elements_to(new_data + 1);
        if (data_) {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        head_ = 0;
        cap_ = new_cap;
        ++size_;
        return slot;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    T &emplace_front(Args &&...args) [[clang::lifetimebound]] {
        T *p = try_emplace_front(loia::forward<Args>(args)...);
        if (!p) loia::oom_abort();
        return *p;
    }

    [[nodiscard]] T *try_push_front(const T &val)
        [[clang::lifetimebound]] requires(is_copy_constructible_v<T>) { return try_emplace_front(val); }

    [[nodiscard]] T *try_push_front(T &&val) noexcept
        [[clang::lifetimebound]] requires(is_move_constructible_v<T>) { return try_emplace_front(loia::move(val)); }

    void push_front(const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (!try_push_front(val)) loia::oom_abort();
    }

    void push_front(T &&val) noexcept
        requires(is_move_constructible_v<T>)
    {
        if (!try_push_front(loia::move(val))) loia::oom_abort();
    }

    void pop_front() noexcept {
        detail::debug_assert(size_ > 0);
        loia::destroy_at(data_ + head_);
        head_ = (head_ + 1) & (cap_ - 1);
        --size_;
    }

    void pop_back() noexcept {
        detail::debug_assert(size_ > 0);
        --size_;
        loia::destroy_at(data_ + ((head_ + size_) & (cap_ - 1)));
    }

    [[nodiscard]] Optional<T> try_pop_front() noexcept
        requires(is_move_constructible_v<T>)
    {
        if (size_ == 0) return nullopt;
        T *slot = data_ + head_;
        Optional<T> out(in_place, loia::move(*slot));
        loia::destroy_at(slot);
        head_ = (head_ + 1) & (cap_ - 1);
        --size_;
        return out;
    }

    [[nodiscard]] Optional<T> try_pop_back() noexcept
        requires(is_move_constructible_v<T>)
    {
        if (size_ == 0) return nullopt;
        const usize idx = (head_ + size_ - 1) & (cap_ - 1);
        T *slot = data_ + idx;
        Optional<T> out(in_place, loia::move(*slot));
        loia::destroy_at(slot);
        --size_;
        return out;
    }

    void swap(Ring &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(head_, other.head_);
        loia::swap(size_, other.size_);
        loia::swap(cap_, other.cap_);
    }

    friend bool operator==(const Ring &lhs, const Ring &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        if (lhs.size_ != rhs.size_) return false;
        for (usize i = 0; i < lhs.size_; ++i) {
            if (!static_cast<bool>(lhs[i] == rhs[i])) return false;
        }
        return true;
    }

    friend bool operator!=(const Ring &lhs, const Ring &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        return !(lhs == rhs);
    }

private:
    void destroy_elements() noexcept {
        if (size_ == 0) return;
        const usize first_len = (head_ + size_ <= cap_) ? size_ : (cap_ - head_);
        loia::destroy_n(data_ + head_, first_len);
        if (first_len < size_) {
            loia::destroy_n(data_, size_ - first_len);
        }
    }

    void relocate_elements_to(T *dst) noexcept {
        if (size_ == 0) return;
        const usize first_len = (head_ + size_ <= cap_) ? size_ : (cap_ - head_);
        loia::relocate_n(data_ + head_, first_len, dst);
        if (first_len < size_) {
            loia::relocate_n(data_, size_ - first_len, dst + first_len);
        }
    }

    [[nodiscard]] bool reallocate_to(usize new_cap) noexcept {
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return false;
        T *new_data = static_cast<T *>(mem);
        relocate_elements_to(new_data);
        if (data_) {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        head_ = 0;
        cap_ = new_cap;
        return true;
    }

    [[nodiscard]] static constexpr usize pow2_ceil(usize n) noexcept {
        constexpr usize kMax = max_size();
        if (n > kMax) return 0;
        if (n <= 1) return 1 <= kMax ? 1 : 0;
        usize p = 1;
        while (p < n) {
            p <<= 1;
        }
        return p;
    }

    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept {
        constexpr usize kMax = max_size();
        if (min_cap > kMax) return 0;
        constexpr usize kInit = sizeof(T) <= 8 ? 8 : 4;
        usize new_cap = cap_ == 0 ? (kInit <= kMax ? kInit : kMax) : cap_;
        while (new_cap < min_cap) {
            new_cap <<= 1;
        }
        return new_cap;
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

    static void copy_from_ring(const Ring &other, T *dst) {
        const usize n = other.size_;
        if (n == 0) return;
        const usize first_len = (other.head_ + n <= other.cap_) ? n : (other.cap_ - other.head_);
        copy_construct_range(dst, other.data_ + other.head_, first_len);
        if (first_len < n) {
            usize copied = first_len;
            auto guard = loia::make_defer([dst, &copied]() noexcept { loia::destroy_n(dst, copied); });
            copy_construct_range(dst + first_len, other.data_, n - first_len);
            copied = n;
            guard.dismiss();
        }
    }

    T *data_ = nullptr;
    usize head_ = 0;
    usize size_ = 0;
    usize cap_ = 0;
};

template <class T>
inline void swap(Ring<T> &lhs, Ring<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T>
struct IsTriviallyRelocatable<Ring<T>> : true_type {};

} // namespace loia

export namespace loia {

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

export namespace loia {

namespace detail {

template <class It>
using iter_ref_t = decltype(*loia::declval<It &>());

template <class T>
[[nodiscard]] constexpr const T &as_const_ref(const T &v) noexcept {
    return v;
}

template <class Comp, class It>
concept NothrowElementOrder =
    NothrowBinaryPredicate<Comp, iter_ref_t<It>> && NothrowBinaryPredicate<Comp, const remove_reference_t<iter_ref_t<It>> &>;

} // namespace detail

struct Less {
    using is_transparent = void;

    template <class T, class U>
        requires((is_pointer_v<T> && is_pointer_v<U> && requires(const T &a, const U &b) { true ? a : b; }) || NothrowLtComparable<T, U>)
    constexpr bool operator()(const T &a, const U &b) const noexcept {
        if constexpr (is_pointer_v<T> && is_pointer_v<U>) {
            if consteval {
                return a < b;
            } else {
                using Ptr = remove_cvref_t<decltype(true ? a : b)>;
                return reinterpret_cast<uptr>(static_cast<Ptr>(a)) < reinterpret_cast<uptr>(static_cast<Ptr>(b));
            }
        } else {
            return static_cast<bool>(a < b);
        }
    }
};

template <class T>
    requires(NothrowLtComparable<T>)
[[nodiscard]] constexpr const T &min(const T &a [[clang::lifetimebound]], const T &b [[clang::lifetimebound]]) noexcept {
    return static_cast<bool>(b < a) ? b : a;
}

template <class T, class Comp>
    requires(NothrowBinaryPredicate<Comp, const T &>)
[[nodiscard]] constexpr const T &min(const T &a [[clang::lifetimebound]], const T &b [[clang::lifetimebound]], Comp comp) noexcept {
    return static_cast<bool>(comp(b, a)) ? b : a;
}

template <class T>
    requires(NothrowLtComparable<T>)
[[nodiscard]] constexpr const T &max(const T &a [[clang::lifetimebound]], const T &b [[clang::lifetimebound]]) noexcept {
    return static_cast<bool>(a < b) ? b : a;
}

template <class T, class Comp>
    requires(NothrowBinaryPredicate<Comp, const T &>)
[[nodiscard]] constexpr const T &max(const T &a [[clang::lifetimebound]], const T &b [[clang::lifetimebound]], Comp comp) noexcept {
    return static_cast<bool>(comp(a, b)) ? b : a;
}

template <class T, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, const T &>)
[[nodiscard]] constexpr Pair<const T &, const T &> minmax(const T &a [[clang::lifetimebound]], const T &b [[clang::lifetimebound]],
                                                          Comp comp = {}) noexcept {
    if (static_cast<bool>(comp(b, a))) return {b, a};
    return {a, b};
}

template <class T>
    requires(NothrowLtComparable<T>)
[[nodiscard]] constexpr const T &clamp(const T &v [[clang::lifetimebound]], const T &lo [[clang::lifetimebound]],
                                       const T &hi [[clang::lifetimebound]]) noexcept {
    return static_cast<bool>(v < lo) ? lo : static_cast<bool>(hi < v) ? hi : v;
}

template <class T, class Comp>
    requires(NothrowBinaryPredicate<Comp, const T &>)
[[nodiscard]] constexpr const T &clamp(const T &v [[clang::lifetimebound]], const T &lo [[clang::lifetimebound]],
                                       const T &hi [[clang::lifetimebound]], Comp comp) noexcept {
    return static_cast<bool>(comp(v, lo)) ? lo : static_cast<bool>(comp(hi, v)) ? hi : v;
}

template <class It, class T>
    requires(NothrowEqComparable<detail::iter_ref_t<It>, const T &>)
[[nodiscard]] constexpr It find(It first, It last, const T &val) {
    for (; first != last; ++first) {
        if (static_cast<bool>(detail::as_const_ref(*first) == val)) return first;
    }
    return last;
}

template <class It, class Pred>
[[nodiscard]] constexpr It find_if(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (pred(*first)) return first;
    }
    return last;
}

template <class T, usize E, class U>
    requires(NothrowEqComparable<T, U>)
[[nodiscard]] constexpr T *find(Span<T, E> s, const U &val) noexcept {
    return loia::find(s.begin(), s.end(), val);
}

template <class T, usize E, class Pred>
[[nodiscard]] constexpr T *find_if(Span<T, E> s, Pred pred) {
    return loia::find_if(s.begin(), s.end(), loia::move(pred));
}

template <class T, usize E, class U>
    requires(NothrowEqComparable<T, U>)
[[nodiscard]] constexpr Optional<usize> find_index(Span<T, E> s, const U &val) noexcept {
    for (usize i = 0; i < s.size(); ++i) {
        if (static_cast<bool>(detail::as_const_ref(s[i]) == val)) return i;
    }
    return nullopt;
}

template <class T, usize E, class Pred>
[[nodiscard]] constexpr Optional<usize> find_index_if(Span<T, E> s, Pred pred) {
    for (usize i = 0; i < s.size(); ++i) {
        if (pred(s[i])) return i;
    }
    return nullopt;
}

template <class T, usize E, class U>
    requires(NothrowEqComparable<T, U>)
[[nodiscard]] constexpr bool contains(Span<T, E> s, const U &val) noexcept {
    return loia::find(s.begin(), s.end(), val) != s.end();
}

template <class It, class Pred>
[[nodiscard]] constexpr bool any_of(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (pred(*first)) return true;
    }
    return false;
}

template <class It, class Pred>
[[nodiscard]] constexpr bool all_of(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (!static_cast<bool>(pred(*first))) return false;
    }
    return true;
}

template <class It, class Pred>
[[nodiscard]] constexpr bool none_of(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (pred(*first)) return false;
    }
    return true;
}

template <class It, class Pred>
[[nodiscard]] constexpr usize count_if(It first, It last, Pred pred) {
    usize n = 0;
    for (; first != last; ++first) {
        if (pred(*first)) ++n;
    }
    return n;
}

template <class It, class T, class Comp>
    requires(NothrowBinaryPredicate<Comp, detail::iter_ref_t<It>, const T &>)
[[nodiscard]] constexpr It lower_bound(It first, It last, const T &val, Comp comp) {
    isize len = last - first;
    while (len > 0) {
        const isize half = len / 2;
        It mid = first + half;
        if (static_cast<bool>(comp(*mid, val))) {
            first = mid + 1;
            len -= half + 1;
        } else {
            len = half;
        }
    }
    return first;
}

template <class It, class T>
    requires(NothrowBinaryPredicate<Less, detail::iter_ref_t<It>, const T &>)
[[nodiscard]] constexpr It lower_bound(It first, It last, const T &val) {
    return loia::lower_bound(first, last, val, Less{});
}

template <class It, class T, class Comp>
    requires(NothrowBinaryPredicate<Comp, const T &, detail::iter_ref_t<It>>)
[[nodiscard]] constexpr It upper_bound(It first, It last, const T &val, Comp comp) {
    isize len = last - first;
    while (len > 0) {
        const isize half = len / 2;
        It mid = first + half;
        if (!static_cast<bool>(comp(val, *mid))) {
            first = mid + 1;
            len -= half + 1;
        } else {
            len = half;
        }
    }
    return first;
}

template <class It, class T>
    requires(NothrowBinaryPredicate<Less, const T &, detail::iter_ref_t<It>>)
[[nodiscard]] constexpr It upper_bound(It first, It last, const T &val) {
    return loia::upper_bound(first, last, val, Less{});
}

template <class It1, class It2, class Pred>
    requires(NothrowBinaryPredicate<Pred, detail::iter_ref_t<It1>, detail::iter_ref_t<It2>>)
[[nodiscard]] constexpr bool equal(It1 first1, It1 last1, It2 first2, It2 last2, Pred pred) {
    for (; first1 != last1 && first2 != last2; ++first1, ++first2) {
        if (!static_cast<bool>(pred(*first1, *first2))) return false;
    }
    return first1 == last1 && first2 == last2;
}

template <class It1, class It2>
    requires(NothrowEqComparable<detail::iter_ref_t<It1>, detail::iter_ref_t<It2>>)
[[nodiscard]] constexpr bool equal(It1 first1, It1 last1, It2 first2, It2 last2) {
    for (; first1 != last1 && first2 != last2; ++first1, ++first2) {
        if (!static_cast<bool>(detail::as_const_ref(*first1) == detail::as_const_ref(*first2))) return false;
    }
    return first1 == last1 && first2 == last2;
}

template <class T1, usize E1, class T2, usize E2, class Pred>
    requires(NothrowBinaryPredicate<Pred, T1 &, T2 &>)
[[nodiscard]] constexpr bool equal(Span<T1, E1> a, Span<T2, E2> b, Pred pred) noexcept {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i) {
        if (!static_cast<bool>(pred(a[i], b[i]))) return false;
    }
    return true;
}

template <class T1, usize E1, class T2, usize E2>
    requires(NothrowEqComparable<T1, T2>)
[[nodiscard]] constexpr bool equal(Span<T1, E1> a, Span<T2, E2> b) noexcept {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i) {
        if (!static_cast<bool>(detail::as_const_ref(a[i]) == detail::as_const_ref(b[i]))) return false;
    }
    return true;
}

template <class InIt, class OutIt>
constexpr OutIt copy(InIt first, InIt last, OutIt out) {
    for (; first != last; ++first, ++out) {
        *out = *first;
    }
    return out;
}

template <class It, class T>
constexpr void fill(It first, It last, const T &val) {
    for (; first != last; ++first) {
        *first = val;
    }
}

template <class It>
constexpr void reverse(It first, It last) {
    while (first != last && first != --last) {
        detail::adl_swap_impl::adl_swap(*first, *last);
        ++first;
    }
}

template <class T, usize E>
constexpr void reverse(Span<T, E> s) {
    loia::reverse(s.begin(), s.end());
}

template <class It>
constexpr It rotate(It first, It middle, It last) {
    if (first == middle) return last;
    if (middle == last) return first;
    loia::reverse(first, middle);
    loia::reverse(middle, last);
    loia::reverse(first, last);
    return first + (last - middle);
}

template <class T, usize E>
constexpr T *rotate(Span<T, E> s, usize middle) {
    detail::debug_assert(middle <= s.size());
    return loia::rotate(s.begin(), s.begin() + middle, s.end());
}

template <class It1, class It2, class Comp>
    requires(NothrowBinaryPredicate<Comp, detail::iter_ref_t<It1>, detail::iter_ref_t<It2>> &&
             NothrowBinaryPredicate<Comp, detail::iter_ref_t<It2>, detail::iter_ref_t<It1>>)
[[nodiscard]] constexpr bool lexicographical_compare(It1 first1, It1 last1, It2 first2, It2 last2, Comp comp) {
    for (; first1 != last1 && first2 != last2; ++first1, ++first2) {
        if (static_cast<bool>(comp(*first1, *first2))) return true;
        if (static_cast<bool>(comp(*first2, *first1))) return false;
    }
    return first1 == last1 && first2 != last2;
}

template <class It1, class It2>
    requires(NothrowBinaryPredicate<Less, detail::iter_ref_t<It1>, detail::iter_ref_t<It2>> &&
             NothrowBinaryPredicate<Less, detail::iter_ref_t<It2>, detail::iter_ref_t<It1>>)
[[nodiscard]] constexpr bool lexicographical_compare(It1 first1, It1 last1, It2 first2, It2 last2) {
    return loia::lexicographical_compare(first1, last1, first2, last2, Less{});
}

namespace detail {

template <class It, class Comp>
constexpr void insertion_sort_impl(It first, It last, Comp &comp) {
    if (first == last) return;
    for (It i = first + 1; i != last; ++i) {
        auto key = loia::move(*i);
        It j = i;
        while (j != first && static_cast<bool>(comp(key, *(j - 1)))) {
            *j = loia::move(*(j - 1));
            --j;
        }
        *j = loia::move(key);
    }
}

} // namespace detail

template <class It, class Comp>
    requires(detail::NothrowElementOrder<Comp, It>)
constexpr void insertion_sort(It first, It last, Comp comp) {
    detail::insertion_sort_impl(first, last, comp);
}

template <class It>
    requires(detail::NothrowElementOrder<Less, It>)
constexpr void insertion_sort(It first, It last) {
    loia::insertion_sort(first, last, Less{});
}

namespace detail {

template <class It, class Comp>
constexpr void sift_down(It first, isize root, isize count, Comp &comp) {
    while (true) {
        const isize left = 2 * root + 1;
        if (left >= count) break;
        isize largest = left;
        const isize right = left + 1;
        if (right < count && static_cast<bool>(comp(*(first + left), *(first + right)))) {
            largest = right;
        }
        if (!static_cast<bool>(comp(*(first + root), *(first + largest)))) break;
        adl_swap_impl::adl_swap(*(first + root), *(first + largest));
        root = largest;
    }
}

template <class It, class Comp>
constexpr void heap_sort(It first, It last, Comp &comp) {
    const isize n = last - first;
    if (n <= 1) return;
    for (isize start = (n - 2) / 2; start >= 0; --start) {
        sift_down(first, start, n, comp);
    }
    for (isize end = n - 1; end > 0; --end) {
        adl_swap_impl::adl_swap(*first, *(first + end));
        sift_down(first, 0, end, comp);
    }
}

template <class It, class Comp>
constexpr It partition_median3(It first, It last, Comp &comp, bool &already_partitioned) {
    It mid = first + (last - first) / 2;
    It back = last - 1;
    if (static_cast<bool>(comp(*mid, *first))) adl_swap_impl::adl_swap(*mid, *first);
    if (static_cast<bool>(comp(*back, *first))) adl_swap_impl::adl_swap(*back, *first);
    if (static_cast<bool>(comp(*back, *mid))) adl_swap_impl::adl_swap(*back, *mid);

    It pivot = last - 2;
    adl_swap_impl::adl_swap(*mid, *pivot);

    It i = first;
    It j = pivot;
    already_partitioned = true;
    for (;;) {
        do {
            ++i;
        } while (static_cast<bool>(comp(*i, *pivot)));
        do {
            --j;
        } while (static_cast<bool>(comp(*pivot, *j)));
        if (i >= j) break;
        already_partitioned = false;
        adl_swap_impl::adl_swap(*i, *j);
    }
    if (i != pivot) adl_swap_impl::adl_swap(*i, *pivot);
    return i;
}

// Repair short displacements, with a fixed budget on an unordered partition.
template <class It, class Comp>
constexpr bool try_insertion_sort(It first, It last, Comp &comp) {
    unsigned budget = 8;
    for (It i = first + 1; i != last; ++i) {
        for (It j = i; j != first && static_cast<bool>(comp(*j, *(j - 1))); --j) {
            if (budget == 0) return false;
            --budget;
            adl_swap_impl::adl_swap(*j, *(j - 1));
        }
    }
    return true;
}

template <class It, class Comp>
constexpr void introsort_loop(It begin, It first, It last, int depth_limit, Comp &comp, bool check_sorted) {
    constexpr isize kInsertionThreshold = 16;
    while (last - first > kInsertionThreshold) {
        if (depth_limit == 0) {
            heap_sort(first, last, comp);
            return;
        }
        --depth_limit;
        if (check_sorted && try_insertion_sort(first, last, comp)) return;
        // The preceding pivot is a lower bound for every non-leftmost partition.
        if (first != begin && !static_cast<bool>(comp(*(first - 1), *(first + (last - first) / 2)))) {
            It equal_end = first;
            for (It i = first; i != last; ++i) {
                if (!static_cast<bool>(comp(*(first - 1), *i))) {
                    if (i != equal_end) adl_swap_impl::adl_swap(*i, *equal_end);
                    ++equal_end;
                }
            }
            first = equal_end;
            check_sorted = true;
            continue;
        }
        It cut = partition_median3(first, last, comp, check_sorted);
        if (cut - first < last - (cut + 1)) {
            introsort_loop(begin, first, cut, depth_limit, comp, check_sorted);
            first = cut + 1;
        } else {
            introsort_loop(begin, cut + 1, last, depth_limit, comp, check_sorted);
            last = cut;
        }
    }
    insertion_sort_impl(first, last, comp);
}

template <class It, class Comp>
constexpr void inplace_merge_impl(It first, It mid, It last, Comp &comp) {
    const isize len1 = mid - first;
    const isize len2 = last - mid;
    if (len1 == 0 || len2 == 0) return;
    if (len1 + len2 == 2) {
        if (static_cast<bool>(comp(*mid, *first))) {
            adl_swap_impl::adl_swap(*first, *mid);
        }
        return;
    }
    auto pred = [&comp](const auto &a, const auto &b) noexcept -> bool { return static_cast<bool>(comp(a, b)); };
    It first_cut = first;
    It second_cut = mid;
    if (len1 > len2) {
        first_cut = first + len1 / 2;
        second_cut = loia::lower_bound(mid, last, *first_cut, pred);
    } else {
        second_cut = mid + len2 / 2;
        first_cut = loia::upper_bound(first, mid, *second_cut, pred);
    }
    It new_mid = loia::rotate(first_cut, mid, second_cut);
    inplace_merge_impl(first, first_cut, new_mid, comp);
    inplace_merge_impl(new_mid, second_cut, last, comp);
}

template <class It, class T, class Comp>
void buffered_merge(It first, It mid, It last, T *scratch, Comp &comp) {
    usize live = 0;
    auto cleanup = loia::make_defer([&]() noexcept { loia::destroy_n(scratch, live); });
    for (It it = first; it != mid; ++it) {
        loia::construct_at(scratch + live, loia::move(*it));
        ++live;
    }
    T *left = scratch;
    T *const end = scratch + live;
    It right = mid;
    while (left != end && right != last) {
        if (static_cast<bool>(comp(*right, *left))) {
            *first = loia::move(*right);
            ++right;
        } else {
            *first = loia::move(*left++);
        }
        ++first;
    }
    while (left != end) {
        *first = loia::move(*left++);
        ++first;
    }
}

template <class It, class Comp, class Merge>
constexpr void stable_sort_loop(It first, It last, Comp &comp, Merge merge) {
    constexpr isize kInsertionThreshold = 16;
    const isize n = last - first;
    if (n <= kInsertionThreshold) {
        insertion_sort_impl(first, last, comp);
        return;
    }
    It mid = first + n / 2;
    stable_sort_loop(first, mid, comp, merge);
    stable_sort_loop(mid, last, comp, merge);
    if (static_cast<bool>(comp(*mid, *(mid - 1)))) merge(first, mid, last, comp);
}

template <class SrcIt, class DstIt, class Comp>
constexpr void merge_pass(SrcIt src, DstIt dst, isize n, isize width, Comp &comp) {
    for (isize left = 0; left < n; left += 2 * width) {
        const isize mid = (left + width < n) ? (left + width) : n;
        const isize right = (left + 2 * width < n) ? (left + 2 * width) : n;
        isize i = left;
        isize j = mid;
        isize out = left;
        while (i < mid && j < right) {
            if (static_cast<bool>(comp(*(src + j), *(src + i)))) {
                *(dst + out++) = loia::move(*(src + j++));
            } else {
                *(dst + out++) = loia::move(*(src + i++));
            }
        }
        while (i < mid) *(dst + out++) = loia::move(*(src + i++));
        while (j < right) *(dst + out++) = loia::move(*(src + j++));
    }
}

constexpr int log2_floor(isize n) noexcept {
    if (n <= 1) return 0;
    if consteval {
        int k = 0;
        while ((n >>= 1) != 0) ++k;
        return k;
    } else {
        return 63 - __builtin_clzll(static_cast<unsigned long long>(n));
    }
}

} // namespace detail

template <class It, class Comp>
    requires(detail::NothrowElementOrder<Comp, It>)
constexpr void sort(It first, It last, Comp comp) {
    const isize n = last - first;
    if (n <= 1) return;
    detail::introsort_loop(first, first, last, 2 * detail::log2_floor(n), comp, true);
}

template <class It>
    requires(detail::NothrowElementOrder<Less, It>)
constexpr void sort(It first, It last) {
    loia::sort(first, last, Less{});
}

template <class T, usize E, class Comp>
    requires(detail::NothrowElementOrder<Comp, T *>)
constexpr void sort(Span<T, E> s, Comp comp) {
    loia::sort(s.begin(), s.end(), loia::move(comp));
}

template <class T, usize E>
    requires(detail::NothrowElementOrder<Less, T *>)
constexpr void sort(Span<T, E> s) {
    loia::sort(s.begin(), s.end(), Less{});
}

template <class It, class ScratchIt, class Comp>
    requires(detail::NothrowElementOrder<Comp, It> && detail::NothrowElementOrder<Comp, ScratchIt>)
constexpr void stable_sort(It first, It last, ScratchIt scratch, Comp comp) {
    const isize n = last - first;
    if (n <= 1) return;
    constexpr isize kRun = 16;
    for (isize offset = 0; offset < n; offset += kRun) {
        const isize run_end = (offset + kRun < n) ? (offset + kRun) : n;
        detail::insertion_sort_impl(first + offset, first + run_end, comp);
    }
    if (n <= kRun) return;

    bool in_scratch = false;
    for (isize width = kRun; width < n;) {
        if (!in_scratch) {
            detail::merge_pass(first, scratch, n, width, comp);
        } else {
            detail::merge_pass(scratch, first, n, width, comp);
        }
        in_scratch = !in_scratch;
        if (width > (n - 1) / 2) break;
        width *= 2;
    }
    if (in_scratch) {
        for (isize i = 0; i < n; ++i) {
            *(first + i) = loia::move(*(scratch + i));
        }
    }
}

template <class It, class ScratchIt>
    requires(!is_invocable_v<ScratchIt &, decltype(*declval<It &>()), decltype(*declval<It &>())> &&
             detail::NothrowElementOrder<Less, It> && detail::NothrowElementOrder<Less, ScratchIt>)
constexpr void stable_sort(It first, It last, ScratchIt scratch) {
    loia::stable_sort(first, last, scratch, Less{});
}

template <class It, class Comp>
    requires(is_invocable_v<Comp &, decltype(*declval<It &>()), decltype(*declval<It &>())> && detail::NothrowElementOrder<Comp, It>)
constexpr void stable_sort(It first, It last, Comp comp) {
    const isize n = last - first;
    if (n <= 16) {
        detail::insertion_sort_impl(first, last, comp);
        return;
    }
    using Ref = detail::iter_ref_t<It>;
    using T = remove_reference_t<Ref>;
    if !consteval {
        if constexpr (is_lvalue_reference_v<Ref> && !is_volatile_v<T> && NothrowMovable<T>) {
            const usize count = static_cast<usize>(n / 2);
            auto sort_with_buffer = [&](T *scratch) {
                detail::stable_sort_loop(first, last, comp,
                                         [scratch](It a, It m, It b, Comp &order) { detail::buffered_merge(a, m, b, scratch, order); });
            };
            if constexpr (is_trivially_default_constructible_v<T> && is_trivially_destructible_v<T> && sizeof(T) <= 64) {
                constexpr usize slots = 1024 / sizeof(T);
                if (count <= slots) {
                    T scratch[slots];
                    sort_with_buffer(scratch);
                    return;
                }
            }
            if (T *scratch = loia::alloc_array<T>(count)) {
                auto cleanup = loia::make_defer([&]() noexcept { loia::free_array(scratch, count); });
                sort_with_buffer(scratch);
                return;
            }
        }
    }
    detail::stable_sort_loop(first, last, comp, detail::inplace_merge_impl<It, Comp>);
}

template <class It>
    requires(detail::NothrowElementOrder<Less, It>)
constexpr void stable_sort(It first, It last) {
    loia::stable_sort(first, last, Less{});
}

template <class T, usize E, class Comp>
    requires(detail::NothrowElementOrder<Comp, T *>)
constexpr void stable_sort(Span<T, E> s, Comp comp) {
    loia::stable_sort(s.begin(), s.end(), loia::move(comp));
}

template <class T, usize E>
    requires(detail::NothrowElementOrder<Less, T *>)
constexpr void stable_sort(Span<T, E> s) {
    loia::stable_sort(s.begin(), s.end(), Less{});
}

namespace detail {

template <class T>
struct make_unsigned_impl {
    using U = remove_cv_t<T>;
    using type =
        conditional_t<is_unsigned_v<U>, U,
                      conditional_t<sizeof(U) == 1, u8, conditional_t<sizeof(U) == 2, u16, conditional_t<sizeof(U) == 4, u32, u64>>>>;
};

template <>
struct make_unsigned_impl<signed char> {
    using type = unsigned char;
};

template <>
struct make_unsigned_impl<short> {
    using type = unsigned short;
};

template <>
struct make_unsigned_impl<int> {
    using type = unsigned int;
};

template <>
struct make_unsigned_impl<long> {
    using type = unsigned long;
};

template <>
struct make_unsigned_impl<long long> {
    using type = unsigned long long;
};

#if defined(__SIZEOF_INT128__)
template <>
struct make_unsigned_impl<__int128> {
    using type = unsigned __int128;
};

template <>
struct make_unsigned_impl<unsigned __int128> {
    using type = unsigned __int128;
};
#endif

template <class T>
using make_unsigned_t = typename make_unsigned_impl<remove_cv_t<T>>::type;

template <class M, class N>
using common_int_t = remove_cvref_t<decltype(true ? declval<remove_cv_t<M>>() : declval<remove_cv_t<N>>())>;

template <Integral T>
constexpr auto unsigned_abs(T v) noexcept {
    using U = make_unsigned_t<T>;
    if constexpr (is_signed_v<T>) {
        // Compute negation in unsigned arithmetic to avoid signed overflow on INT_MIN.
        return v < 0 ? static_cast<U>(static_cast<U>(0) - static_cast<U>(v)) : static_cast<U>(v);
    } else {
        return static_cast<U>(v);
    }
}

template <UnsignedIntegral U>
constexpr U gcd_unsigned(U a, U b) noexcept {
    while (b != 0) {
        const U r = a % b;
        a = b;
        b = r;
    }
    return a;
}

} // namespace detail

template <Integral M, Integral N>
    requires(!SameAs<remove_cv_t<M>, bool> && !SameAs<remove_cv_t<N>, bool>)
[[nodiscard]] constexpr detail::common_int_t<M, N> gcd(M a, N b) noexcept {
    using R = detail::common_int_t<M, N>;
    using U = detail::make_unsigned_t<R>;
    const U ua = static_cast<U>(detail::unsigned_abs(a));
    const U ub = static_cast<U>(detail::unsigned_abs(b));
    const U g = detail::gcd_unsigned(ua, ub);
    if constexpr (is_signed_v<R>) {
        constexpr U kMaxSigned = (~U(0)) >> 1;
        detail::debug_assert(g <= kMaxSigned);
    }
    return static_cast<R>(g);
}

template <Integral M, Integral N>
    requires(!SameAs<remove_cv_t<M>, bool> && !SameAs<remove_cv_t<N>, bool>)
[[nodiscard]] constexpr detail::common_int_t<M, N> lcm(M a, N b) noexcept {
    using R = detail::common_int_t<M, N>;
    using U = detail::make_unsigned_t<R>;
    using W = conditional_t<(sizeof(U) < sizeof(unsigned int)), unsigned int, U>;
    if (a == 0 || b == 0) return R(0);
    const U ua = static_cast<U>(detail::unsigned_abs(a));
    const U ub = static_cast<U>(detail::unsigned_abs(b));
    const U g = detail::gcd_unsigned(ua, ub);
    return static_cast<R>(static_cast<W>(ua / g) * static_cast<W>(ub));
}

template <class It, class Eq>
    requires(NothrowBinaryPredicate<Eq, detail::iter_ref_t<It>>)
[[nodiscard]] constexpr It unique(It first, It last, Eq pred) {
    if (first == last) return last;
    It write = first;
    while (++first != last) {
        if (!static_cast<bool>(pred(*write, *first))) {
            ++write;
            if (write != first) {
                *write = loia::move(*first);
            }
        }
    }
    return ++write;
}

template <class It>
    requires(NothrowEqComparable<detail::iter_ref_t<It>>)
[[nodiscard]] constexpr It unique(It first, It last) {
    return loia::unique(first, last, [](const auto &a, const auto &b) noexcept { return static_cast<bool>(a == b); });
}

template <class It, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, detail::iter_ref_t<It>>)
[[nodiscard]] constexpr It min_element(It first, It last, Comp comp = {}) {
    if (first == last) return last;
    It best = first;
    while (++first != last) {
        if (static_cast<bool>(comp(*first, *best))) best = first;
    }
    return best;
}

template <class It, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, detail::iter_ref_t<It>>)
[[nodiscard]] constexpr It max_element(It first, It last, Comp comp = {}) {
    if (first == last) return last;
    It best = first;
    while (++first != last) {
        if (static_cast<bool>(comp(*best, *first))) best = first;
    }
    return best;
}

template <class It, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, detail::iter_ref_t<It>>)
[[nodiscard]] constexpr Pair<It, It> minmax_element(It first, It last, Comp comp = {}) {
    Pair<It, It> result{first, first};
    if (first == last || ++first == last) return result;
    if (static_cast<bool>(comp(*first, *result.first)))
        result.first = first;
    else
        result.second = first;
    while (++first != last) {
        It low = first;
        if (++first == last) {
            if (static_cast<bool>(comp(*low, *result.first)))
                result.first = low;
            else if (!static_cast<bool>(comp(*low, *result.second)))
                result.second = low;
            break;
        }
        It high = first;
        if (static_cast<bool>(comp(*high, *low))) loia::swap(low, high);
        if (static_cast<bool>(comp(*low, *result.first))) result.first = low;
        if (!static_cast<bool>(comp(*high, *result.second))) result.second = high;
    }
    return result;
}

template <class It, class U>
    requires(NothrowEqComparable<detail::iter_ref_t<It>, U>)
[[nodiscard]] constexpr usize count(It first, It last, const U &value) {
    usize n = 0;
    for (; first != last; ++first) {
        if (static_cast<bool>(detail::as_const_ref(*first) == value)) ++n;
    }
    return n;
}

template <class It, class Pred>
[[nodiscard]] constexpr It find_if_not(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (!static_cast<bool>(pred(*first))) break;
    }
    return first;
}

template <class It, class Pred>
[[nodiscard]] constexpr It remove_if(It first, It last, Pred pred) {
    while (first != last && !static_cast<bool>(pred(*first))) ++first;
    if (first == last) return last;
    It write = first;
    while (++first != last) {
        if (!static_cast<bool>(pred(*first))) {
            *write = loia::move(*first);
            ++write;
        }
    }
    return write;
}

template <class It, class U>
    requires(NothrowEqComparable<detail::iter_ref_t<It>, U>)
[[nodiscard]] constexpr It remove(It first, It last, const U &value) {
    return loia::remove_if(first, last, [&value](const auto &v) noexcept { return static_cast<bool>(v == value); });
}

template <class It, class T, class Op>
[[nodiscard]] constexpr T accumulate(It first, It last, T init, Op op) {
    for (; first != last; ++first) init = op(loia::move(init), *first);
    return init;
}

template <class It, class T>
[[nodiscard]] constexpr T accumulate(It first, It last, T init) {
    for (; first != last; ++first) init = loia::move(init) + *first;
    return init;
}

template <class It1, class It2, class Out, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, detail::iter_ref_t<It2>, detail::iter_ref_t<It1>>)
constexpr Out merge(It1 first1, It1 last1, It2 first2, It2 last2, Out out, Comp comp = {}) {
    while (first1 != last1 && first2 != last2) {
        if (static_cast<bool>(comp(*first2, *first1))) {
            *out = *first2;
            ++first2;
        } else {
            *out = *first1;
            ++first1;
        }
        ++out;
    }
    out = loia::copy(first1, last1, out);
    return loia::copy(first2, last2, out);
}

template <class It1, class It2, class Out, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, detail::iter_ref_t<It1>, detail::iter_ref_t<It2>> &&
             NothrowBinaryPredicate<Comp, detail::iter_ref_t<It2>, detail::iter_ref_t<It1>>)
constexpr Out set_difference(It1 first1, It1 last1, It2 first2, It2 last2, Out out, Comp comp = {}) {
    while (first1 != last1 && first2 != last2) {
        if (static_cast<bool>(comp(*first1, *first2))) {
            *out = *first1;
            ++first1;
            ++out;
        } else {
            if (!static_cast<bool>(comp(*first2, *first1))) ++first1;
            ++first2;
        }
    }
    return loia::copy(first1, last1, out);
}

template <class T, usize E, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, T &>)
[[nodiscard]] constexpr T *min_element(Span<T, E> s, Comp comp = {}) {
    return loia::min_element(s.begin(), s.end(), loia::move(comp));
}

template <class T, usize E, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, T &>)
[[nodiscard]] constexpr T *max_element(Span<T, E> s, Comp comp = {}) {
    return loia::max_element(s.begin(), s.end(), loia::move(comp));
}

template <class T, usize E, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, T &>)
[[nodiscard]] constexpr Pair<T *, T *> minmax_element(Span<T, E> s, Comp comp = {}) {
    return loia::minmax_element(s.begin(), s.end(), loia::move(comp));
}

template <class T, usize E, class U>
    requires(NothrowEqComparable<T, U>)
[[nodiscard]] constexpr usize count(Span<T, E> s, const U &value) {
    return loia::count(s.begin(), s.end(), value);
}

template <class T, usize E, class U>
    requires(NothrowEqComparable<T, U>)
[[nodiscard]] constexpr T *remove(Span<T, E> s, const U &value) {
    return loia::remove(s.begin(), s.end(), value);
}

template <class T, usize E, class Pred>
[[nodiscard]] constexpr bool any_of(Span<T, E> s, Pred pred) {
    return loia::any_of(s.begin(), s.end(), loia::move(pred));
}

template <class T, usize E, class Pred>
[[nodiscard]] constexpr bool all_of(Span<T, E> s, Pred pred) {
    return loia::all_of(s.begin(), s.end(), loia::move(pred));
}

template <class T, usize E, class Pred>
[[nodiscard]] constexpr bool none_of(Span<T, E> s, Pred pred) {
    return loia::none_of(s.begin(), s.end(), loia::move(pred));
}

template <class T, usize E, class Pred>
[[nodiscard]] constexpr usize count_if(Span<T, E> s, Pred pred) {
    return loia::count_if(s.begin(), s.end(), loia::move(pred));
}

template <class T, usize E, class Pred>
[[nodiscard]] constexpr T *find_if_not(Span<T, E> s, Pred pred) {
    return loia::find_if_not(s.begin(), s.end(), loia::move(pred));
}

template <class T, usize E, class Pred>
[[nodiscard]] constexpr T *remove_if(Span<T, E> s, Pred pred) {
    return loia::remove_if(s.begin(), s.end(), loia::move(pred));
}

template <class T, usize E, class U, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, T &, const U &>)
[[nodiscard]] constexpr T *lower_bound(Span<T, E> s, const U &value, Comp comp = {}) {
    return loia::lower_bound(s.begin(), s.end(), value, loia::move(comp));
}

template <class T, usize E, class U, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, const U &, T &>)
[[nodiscard]] constexpr T *upper_bound(Span<T, E> s, const U &value, Comp comp = {}) {
    return loia::upper_bound(s.begin(), s.end(), value, loia::move(comp));
}

template <class T, usize E, class U>
[[nodiscard]] constexpr U accumulate(Span<T, E> s, U init) {
    return loia::accumulate(s.begin(), s.end(), loia::move(init));
}

template <class T, usize E, class U, class Op>
[[nodiscard]] constexpr U accumulate(Span<T, E> s, U init, Op op) {
    return loia::accumulate(s.begin(), s.end(), loia::move(init), loia::move(op));
}

template <class T, usize E, class U, usize F, class Out, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, U &, T &>)
constexpr Out merge(Span<T, E> a, Span<U, F> b, Out out, Comp comp = {}) {
    return loia::merge(a.begin(), a.end(), b.begin(), b.end(), loia::move(out), loia::move(comp));
}

template <class T, usize E, class U, usize F, class Out, class Comp = Less>
    requires(NothrowBinaryPredicate<Comp, U &, T &> && NothrowBinaryPredicate<Comp, T &, U &>)
constexpr Out set_difference(Span<T, E> a, Span<U, F> b, Out out, Comp comp = {}) {
    return loia::set_difference(a.begin(), a.end(), b.begin(), b.end(), loia::move(out), loia::move(comp));
}

template <class T, usize E>
    requires(NothrowEqComparable<T>)
[[nodiscard]] constexpr T *unique(Span<T, E> s) {
    return loia::unique(s.begin(), s.end());
}

template <class T, usize E, class Eq>
    requires(NothrowBinaryPredicate<Eq, T &>)
[[nodiscard]] constexpr T *unique(Span<T, E> s, Eq pred) {
    return loia::unique(s.begin(), s.end(), loia::move(pred));
}

} // namespace loia

export namespace loia {

[[nodiscard]] bool os_random_bytes(Span<u8> out) noexcept;

namespace detail {

[[nodiscard]] constexpr u64 mul128(u64 a, u64 b, u64 &hi) noexcept {
#if defined(__SIZEOF_INT128__)
    __extension__ using u128 = unsigned __int128;
    const u128 prod = static_cast<u128>(a) * static_cast<u128>(b);
    hi = static_cast<u64>(prod >> 64);
    return static_cast<u64>(prod);
#else
    const u64 a_lo = a & 0xFFFFFFFFULL;
    const u64 a_hi = a >> 32;
    const u64 b_lo = b & 0xFFFFFFFFULL;
    const u64 b_hi = b >> 32;
    const u64 p0 = a_lo * b_lo;
    const u64 p1 = a_lo * b_hi;
    const u64 p2 = a_hi * b_lo;
    const u64 p3 = a_hi * b_hi;
    const u64 mid = (p0 >> 32) + (p1 & 0xFFFFFFFFULL) + (p2 & 0xFFFFFFFFULL);
    hi = p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);
    return (p0 & 0xFFFFFFFFULL) | (mid << 32);
#endif
}

// Multiply-high rejection sampling on [0, bound). Requires bound > 0.
template <class Rng>
[[nodiscard]] constexpr u64 uniform_u64(Rng &rng, u64 bound) noexcept {
    detail::debug_assert(bound > 0);
    if (bound <= 1) return 0;

    u64 hi = 0;
    u64 lo = mul128(rng.next_u64(), bound, hi);
    if (lo < bound) {
        const u64 threshold = (u64{0} - bound) % bound;
        while (lo < threshold) {
            lo = mul128(rng.next_u64(), bound, hi);
        }
    }
    return hi;
}

} // namespace detail

struct SplitMix64 {
    u64 state = 0;

    constexpr SplitMix64() noexcept = default;

    constexpr explicit SplitMix64(u64 seed) noexcept : state(seed) {}

    [[nodiscard]] constexpr u64 next_u64() noexcept {
        u64 z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    [[nodiscard]] constexpr u32 next_u32() noexcept { return static_cast<u32>(next_u64() >> 32); }

    // Requires bound > 0. A bound of one consumes no random draw.
    [[nodiscard]] constexpr u64 uniform_u64(u64 bound) noexcept { return detail::uniform_u64(*this, bound); }
};

struct Xoshiro256 {
    u64 s[4]{};

    constexpr explicit Xoshiro256(u64 seed) noexcept {
        SplitMix64 sm(seed);
        s[0] = sm.next_u64();
        s[1] = sm.next_u64();
        s[2] = sm.next_u64();
        s[3] = sm.next_u64();
        ensure_nonzero();
    }

    constexpr explicit Xoshiro256(u64 s0, u64 s1, u64 s2, u64 s3) noexcept : s{s0, s1, s2, s3} { ensure_nonzero(); }

    [[nodiscard]] static Optional<Xoshiro256> from_os() noexcept {
        u8 buf[32]{};
        if (!os_random_bytes(Span<u8>(buf))) {
            return nullopt;
        }
        u64 raw[4]{};
        for (usize i = 0; i < 4; ++i) {
            u64 v = 0;
            for (usize b = 0; b < 8; ++b) {
                v |= static_cast<u64>(buf[i * 8 + b]) << (b * 8);
            }
            raw[i] = v;
        }
        return Xoshiro256(raw[0], raw[1], raw[2], raw[3]);
    }

    [[nodiscard]] constexpr u64 next_u64() noexcept {
        const u64 result = rotl(s[1] * 5ULL, 7) * 9ULL;
        const u64 t = s[1] << 17;

        s[2] ^= s[0];
        s[3] ^= s[1];
        s[1] ^= s[2];
        s[0] ^= s[3];

        s[2] ^= t;
        s[3] = rotl(s[3], 45);

        return result;
    }

    [[nodiscard]] constexpr u32 next_u32() noexcept { return static_cast<u32>(next_u64() >> 32); }

    [[nodiscard]] constexpr f64 next_f64() noexcept { return static_cast<f64>(next_u64() >> 11) * 0x1.0p-53; }

    [[nodiscard]] constexpr f32 next_f32() noexcept { return static_cast<f32>(next_u32() >> 8) * 0x1.0p-24f; }

    // Requires bound > 0. A bound of one consumes no random draw.
    [[nodiscard]] constexpr u64 uniform_u64(u64 bound) noexcept { return detail::uniform_u64(*this, bound); }

    // Returns a uniform i64 in the closed interval [lo, hi]. Requires lo <= hi.
    [[nodiscard]] constexpr i64 uniform_i64(i64 lo, i64 hi) noexcept {
        detail::debug_assert(lo <= hi);
        const u64 span = static_cast<u64>(hi) - static_cast<u64>(lo);
        if (span == static_cast<u64>(-1)) {
            return static_cast<i64>(next_u64());
        }
        const u64 offset = uniform_u64(span + 1ULL);
        return static_cast<i64>(static_cast<u64>(lo) + offset);
    }

    constexpr void fill_bytes(Span<u8> out) noexcept {
        usize i = 0;
        const usize n = out.size();
        while (i + 8 <= n) {
            const u64 v = next_u64();
            for (usize b = 0; b < 8; ++b) {
                out[i + b] = static_cast<u8>(v >> (b * 8));
            }
            i += 8;
        }
        if (i < n) {
            const u64 v = next_u64();
            for (usize b = 0; i < n; ++i, ++b) {
                out[i] = static_cast<u8>(v >> (b * 8));
            }
        }
    }

    constexpr void jump() noexcept {
        constexpr u64 kJump[4] = {
            0x180ec6d33cfd0abaULL,
            0xd5a61266f0c9392cULL,
            0xa9582618e03fc9aaULL,
            0x39abdc4529b1661cULL,
        };
        u64 s0 = 0;
        u64 s1 = 0;
        u64 s2 = 0;
        u64 s3 = 0;
        for (usize i = 0; i < 4; ++i) {
            for (int b = 0; b < 64; ++b) {
                if ((kJump[i] & (u64{1} << b)) != 0) {
                    s0 ^= s[0];
                    s1 ^= s[1];
                    s2 ^= s[2];
                    s3 ^= s[3];
                }
                loia::ignore = next_u64();
            }
        }
        s[0] = s0;
        s[1] = s1;
        s[2] = s2;
        s[3] = s3;
    }

private:
    [[nodiscard]] static constexpr u64 rotl(u64 x, int k) noexcept { return (x << k) | (x >> (64 - k)); }

    constexpr void ensure_nonzero() noexcept {
        if ((s[0] | s[1] | s[2] | s[3]) == 0) {
            SplitMix64 sm(0);
            s[0] = sm.next_u64();
            s[1] = sm.next_u64();
            s[2] = sm.next_u64();
            s[3] = sm.next_u64();
        }
    }
};

} // namespace loia
