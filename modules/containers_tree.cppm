export module loia.containers.tree;

import loia.core;
import loia.alloc;
import loia.containers.seq;

export extern "C++" {
    namespace loia::detail {
    struct BTreeDebugAccess;
    } // namespace loia::detail
}

#if defined(_MSC_VER) && !defined(__MINGW32__)
#define LOIA_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define LOIA_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

export namespace loia {

namespace detail::flat_detail {

template <class C>
concept IsTransparent = requires { typename C::is_transparent; };

template <class C, class K, class Key>
concept TransparentComparable =
    IsTransparent<C> && !SameAs<remove_cvref_t<Key>, K> && NothrowBinaryPredicate<const C, const K &, const Key &> &&
    NothrowBinaryPredicate<const C, const Key &, const K &>;

template <class K, class Key>
inline constexpr bool NeedsArithmeticKeyMaterialization =
    is_arithmetic_v<remove_cvref_t<K>> && is_arithmetic_v<remove_cvref_t<Key>> && !SameAs<remove_cvref_t<Key>, remove_cvref_t<K>>;

template <class S>
concept CharStringLike = !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> && requires(const remove_cvref_t<S> &s) {
    requires(SameAs<decltype(s.data()), const char *> || SameAs<decltype(s.data()), char *>);
    { s.size() } -> Integral;
};

template <class S>
concept TransparentStrArg =
    SameAs<remove_cvref_t<S>, StrView> || SameAs<decay_t<S>, const char *> || SameAs<decay_t<S>, char *> || CharStringLike<S>;

[[nodiscard]] constexpr StrView to_str_view(StrView sv) noexcept { return sv; }

[[nodiscard]] constexpr StrView to_str_view(const char *s) noexcept { return s ? StrView(s) : StrView(); }

template <CharStringLike S>
    requires(!SameAs<remove_cvref_t<S>, StrView>)
[[nodiscard]] constexpr StrView to_str_view(const S &s) noexcept {
    return StrView(s.data(), static_cast<usize>(s.size()));
}

struct TransparentStrLess {
    using is_transparent = void;

    template <class A, class B>
        requires(TransparentStrArg<A> && TransparentStrArg<B>)
    [[nodiscard]] constexpr bool operator()(const A &a, const B &b) const noexcept {
        return to_str_view(a) < to_str_view(b);
    }
};

template <class K>
struct KeyLess {
    [[nodiscard]] constexpr bool operator()(const K &a, const K &b) const noexcept
        requires(NothrowBinaryPredicate<Less, const K &>)
    {
        return Less{}(a, b);
    }
};

template <class K>
using DefaultLess = conditional_t<CharStringLike<K>, TransparentStrLess, KeyLess<K>>;

template <class P, class K, class V>
concept PairLikeFor = !SameAs<remove_cvref_t<P>, Pair<K, V>> && requires(P &&p) {
    loia::forward<P>(p).first;
    loia::forward<P>(p).second;
    requires is_constructible_v<K, decltype((loia::forward<P>(p).first))>;
    requires is_constructible_v<V, decltype((loia::forward<P>(p).second))>;
};

template <class It>
concept InputIterLike = requires(It &it, const It &a, const It &b) {
    ++it;
    *it;
    { a != b } -> ConvertibleTo<bool>;
};

template <class Iter>
class ReverseIterator {
    template <class OtherIter>
    friend class ReverseIterator;

    static constexpr bool kIsConstPtr = is_const_v<remove_pointer_t<Iter>>;

public:
    using iterator_type = Iter;
    using value_type = remove_cv_t<remove_pointer_t<Iter>>;
    using difference_type = isize;
    using pointer = Iter;
    using reference = conditional_t<kIsConstPtr, const value_type &, value_type &>;

    constexpr ReverseIterator() noexcept = default;

    constexpr explicit ReverseIterator(Iter it) noexcept : current_(it) {}

    template <class OtherIter>
        requires(!SameAs<OtherIter, Iter> && is_convertible_v<OtherIter, Iter>)
    constexpr ReverseIterator(const ReverseIterator<OtherIter> &other) noexcept : current_(other.current_) {}

    [[nodiscard]] constexpr Iter base() const noexcept { return current_; }

    [[nodiscard]] constexpr reference operator*() const noexcept {
        Iter tmp = current_;
        return *--tmp;
    }

    [[nodiscard]] constexpr pointer operator->() const noexcept { return loia::addressof(operator*()); }

    [[nodiscard]] constexpr reference operator[](difference_type n) const noexcept { return *(*this + n); }

    constexpr ReverseIterator &operator++() noexcept {
        --current_;
        return *this;
    }

    constexpr ReverseIterator operator++(int) noexcept {
        ReverseIterator tmp(*this);
        --current_;
        return tmp;
    }

    constexpr ReverseIterator &operator--() noexcept {
        ++current_;
        return *this;
    }

    constexpr ReverseIterator operator--(int) noexcept {
        ReverseIterator tmp(*this);
        ++current_;
        return tmp;
    }

    constexpr ReverseIterator &operator+=(difference_type n) noexcept {
        current_ -= n;
        return *this;
    }

    constexpr ReverseIterator &operator-=(difference_type n) noexcept {
        current_ += n;
        return *this;
    }

    [[nodiscard]] friend constexpr ReverseIterator operator+(const ReverseIterator &it, difference_type n) noexcept {
        return ReverseIterator(it.current_ - n);
    }

    [[nodiscard]] friend constexpr ReverseIterator operator+(difference_type n, const ReverseIterator &it) noexcept {
        return ReverseIterator(it.current_ - n);
    }

    [[nodiscard]] friend constexpr ReverseIterator operator-(const ReverseIterator &it, difference_type n) noexcept {
        return ReverseIterator(it.current_ + n);
    }

private:
    Iter current_{};
};

template <class It1, class It2>
[[nodiscard]] constexpr isize operator-(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return static_cast<isize>(rhs.base() - lhs.base());
}

template <class It1, class It2>
[[nodiscard]] constexpr bool operator==(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return lhs.base() == rhs.base();
}

template <class It1, class It2>
[[nodiscard]] constexpr bool operator!=(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return lhs.base() != rhs.base();
}

template <class It1, class It2>
[[nodiscard]] constexpr bool operator<(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return lhs.base() > rhs.base();
}

template <class It1, class It2>
[[nodiscard]] constexpr bool operator<=(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return lhs.base() >= rhs.base();
}

template <class It1, class It2>
[[nodiscard]] constexpr bool operator>(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return lhs.base() < rhs.base();
}

template <class It1, class It2>
[[nodiscard]] constexpr bool operator>=(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return lhs.base() <= rhs.base();
}

} // namespace detail::flat_detail

template <class K, class Compare = detail::flat_detail::DefaultLess<K>>
class FlatSet {
public:
    using key_type = K;
    using value_type = K;
    using key_compare = Compare;
    using value_compare = Compare;
    using size_type = usize;
    using difference_type = isize;
    using reference = const K &;
    using const_reference = const K &;
    using pointer = const K *;
    using const_pointer = const K *;
    using iterator = const K *;
    using const_iterator = const K *;
    using reverse_iterator = detail::flat_detail::ReverseIterator<iterator>;
    using const_reverse_iterator = detail::flat_detail::ReverseIterator<const_iterator>;

    constexpr FlatSet() noexcept(is_nothrow_default_constructible_v<Compare>)
        requires(is_default_constructible_v<Compare>)
    = default;

    constexpr explicit FlatSet(const Compare &comp) noexcept(is_nothrow_copy_constructible_v<Compare>) : comp_(comp) {}

    template <class InputIt>
        requires(detail::flat_detail::InputIterLike<InputIt>)
    FlatSet(InputIt first, InputIt last, const Compare &comp = Compare()) : comp_(comp) {
        insert(first, last);
    }

    template <usize N>
        requires(is_copy_constructible_v<K>)
    FlatSet(const K (&arr)[N], const Compare &comp = Compare()) : comp_(comp) {
        insert(arr, arr + N);
    }

    [[nodiscard]] static FlatSet from_span(Span<const K> s, const Compare &comp = Compare())
        requires(is_copy_constructible_v<K>)
    {
        return FlatSet(s.begin(), s.end(), comp);
    }

    FlatSet(const FlatSet &other)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<Compare>)
        : data_(other.data_), comp_(other.comp_) {}

    FlatSet &operator=(const FlatSet &other)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<Compare>)
    {
        if (this == loia::addressof(other)) return *this;
        FlatSet tmp(other);
        swap(tmp);
        return *this;
    }

    FlatSet(FlatSet &&other) noexcept : comp_(loia::move(other.comp_)) { data_ = loia::move(other.data_); }

    FlatSet &operator=(FlatSet &&other) noexcept {
        if (this == loia::addressof(other)) return *this;
        Compare new_comp = loia::move(other.comp_);
        Vec<K> new_data = loia::move(other.data_);
        data_ = loia::move(new_data);
        comp_ = loia::move(new_comp);
        return *this;
    }

    constexpr ~FlatSet() noexcept {
        static_assert(NothrowMoveOrImmovable<Compare>,
                      "loia::FlatSet forbids throwing destructors and throwing move operations for comparator");
        static_assert(NothrowBinaryPredicate<const Compare, const K &>, "loia::FlatSet requires a noexcept comparator");
    }

    [[nodiscard]] constexpr const_iterator begin() const noexcept [[clang::lifetimebound]] { return data_.begin(); }

    [[nodiscard]] constexpr const_iterator end() const noexcept [[clang::lifetimebound]] { return data_.end(); }

    [[nodiscard]] constexpr const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return data_.cbegin(); }

    [[nodiscard]] constexpr const_iterator cend() const noexcept [[clang::lifetimebound]] { return data_.cend(); }

    [[nodiscard]] constexpr const_reverse_iterator rbegin() const noexcept [[clang::lifetimebound]] {
        return const_reverse_iterator(end());
    }

    [[nodiscard]] constexpr const_reverse_iterator rend() const noexcept [[clang::lifetimebound]] {
        return const_reverse_iterator(begin());
    }

    [[nodiscard]] constexpr const_reverse_iterator crbegin() const noexcept [[clang::lifetimebound]] { return rbegin(); }

    [[nodiscard]] constexpr const_reverse_iterator crend() const noexcept [[clang::lifetimebound]] { return rend(); }

    [[nodiscard]] constexpr const K *data() const noexcept [[clang::lifetimebound]] { return data_.data(); }

    [[nodiscard]] constexpr Span<const K> as_span() const noexcept [[clang::lifetimebound]] { return data_.as_span(); }

    [[nodiscard]] constexpr Span<const K> span() const noexcept [[clang::lifetimebound]] { return data_.span(); }

    [[nodiscard]] const K &front() const noexcept [[clang::lifetimebound]] { return data_.front(); }

    [[nodiscard]] const K &back() const noexcept [[clang::lifetimebound]] { return data_.back(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return data_.empty(); }

    [[nodiscard]] constexpr usize size() const noexcept { return data_.size(); }

    [[nodiscard]] constexpr usize capacity() const noexcept { return data_.capacity(); }

    [[nodiscard]] static constexpr usize max_size() noexcept { return Vec<K>::max_size(); }

    void reserve(usize min_cap) noexcept { data_.reserve(min_cap); }

    void shrink_to_fit() noexcept { data_.shrink_to_fit(); }

    void clear() noexcept { data_.clear(); }

    [[nodiscard]] constexpr key_compare key_comp() const { return comp_; }

    [[nodiscard]] constexpr value_compare value_comp() const { return comp_; }

    [[nodiscard]] const_iterator lower_bound(const K &k) const noexcept [[clang::lifetimebound]] { return lower_bound_impl(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator lower_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return lower_bound_impl(k);
    }

    [[nodiscard]] const_iterator upper_bound(const K &k) const noexcept [[clang::lifetimebound]] { return upper_bound_impl(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator upper_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return upper_bound_impl(k);
    }

    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const K &k) const noexcept [[clang::lifetimebound]] {
        return equal_range_impl(k);
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const Key &k) const noexcept [[clang::lifetimebound]] {
        return equal_range_impl(k);
    }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return find_impl(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator find(const Key &k) const noexcept [[clang::lifetimebound]] {
        return find_impl(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return find_impl(k) != end(); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] bool contains(const Key &k) const noexcept {
        return find_impl(k) != end();
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return contains(k) ? 1 : 0; }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] usize count(const Key &k) const noexcept {
        return contains(k) ? 1 : 0;
    }

    Pair<iterator, bool> insert(const K &val)
        requires(is_copy_constructible_v<K>)
    {
        return insert_val_impl(val);
    }

    Pair<iterator, bool> insert(K &&val) noexcept
        requires(is_move_constructible_v<K>)
    {
        return insert_val_impl(loia::move(val));
    }

    iterator insert(const_iterator hint, const K &val)
        requires(is_copy_constructible_v<K>)
    {
        return emplace_hint(hint, val);
    }

    iterator insert(const_iterator hint, K &&val) noexcept
        requires(is_move_constructible_v<K>)
    {
        return insert_hint_impl(hint, loia::move(val));
    }

    template <class InputIt>
        requires(detail::flat_detail::InputIterLike<InputIt>)
    void insert(InputIt first, InputIt last) {
        if constexpr (Movable<K>) {
            if (data_.empty()) {
                Vec<K> tmp;
                for (; first != last; ++first) {
                    tmp.emplace_back(*first);
                }
                if (tmp.size() > 1) {
                    loia::stable_sort(tmp.begin(), tmp.end(), [this](const K &a, const K &b) noexcept { return less_keys(a, b); });
                    K *new_end = loia::unique(tmp.begin(), tmp.end(),
                                              [this](const K &a, const K &b) noexcept { return !less_keys(a, b) && !less_keys(b, a); });
                    loia::ignore = tmp.erase(new_end, tmp.end());
                }
                data_.swap(tmp);
                return;
            }
        }
        for (; first != last; ++first) {
            loia::ignore = emplace(*first);
        }
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    Pair<iterator, bool> emplace(Args &&...args) {
        K staged(loia::forward<Args>(args)...);
        return insert_val_impl(loia::move(staged));
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    iterator emplace_hint(const_iterator hint, Args &&...args) {
        K staged(loia::forward<Args>(args)...);
        return insert_hint_impl(hint, loia::move(staged));
    }

    iterator erase(const_iterator pos) noexcept { return data_.erase(pos); }

    iterator erase(const_iterator first, const_iterator last) noexcept { return data_.erase(first, last); }

    usize erase(const K &k) noexcept { return erase_key_impl(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key> && !is_convertible_v<Key &&, const_iterator>)
    usize erase(const Key &k) noexcept {
        return erase_key_impl(k);
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        return data_.erase_if([&pred](const K &elem) { return static_cast<bool>(pred(elem)); });
    }

    void swap(FlatSet &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(comp_, other.comp_))) {
        detail::adl_swap_impl::adl_swap(comp_, other.comp_);
        data_.swap(other.data_);
    }

    friend bool operator==(const FlatSet &lhs, const FlatSet &rhs) noexcept
        requires(NothrowEqComparable<K>)
    {
        return lhs.data_ == rhs.data_;
    }

    friend bool operator!=(const FlatSet &lhs, const FlatSet &rhs) noexcept
        requires(NothrowEqComparable<K>)
    {
        return lhs.data_ != rhs.data_;
    }

    friend bool operator<(const FlatSet &lhs, const FlatSet &rhs) noexcept
        requires(NothrowLtComparable<K>)
    {
        return lhs.data_ < rhs.data_;
    }

    friend bool operator<=(const FlatSet &lhs, const FlatSet &rhs) noexcept
        requires(NothrowLtComparable<K>)
    {
        return lhs.data_ <= rhs.data_;
    }

    friend bool operator>(const FlatSet &lhs, const FlatSet &rhs) noexcept
        requires(NothrowLtComparable<K>)
    {
        return lhs.data_ > rhs.data_;
    }

    friend bool operator>=(const FlatSet &lhs, const FlatSet &rhs) noexcept
        requires(NothrowLtComparable<K>)
    {
        return lhs.data_ >= rhs.data_;
    }

private:
    template <class A, class B>
    [[nodiscard]] constexpr bool less_keys(const A &a, const B &b) const noexcept {
        return static_cast<bool>(comp_(a, b));
    }

    template <class Key>
    [[nodiscard]] const_iterator lower_bound_impl(const Key &k) const noexcept {
        return loia::lower_bound(data_.begin(), data_.end(), k,
                                 [this](const K &elem, const Key &key) noexcept { return less_keys(elem, key); });
    }

    template <class Key>
    [[nodiscard]] const_iterator upper_bound_impl(const Key &k) const noexcept {
        return loia::upper_bound(data_.begin(), data_.end(), k,
                                 [this](const Key &key, const K &elem) noexcept { return less_keys(key, elem); });
    }

    template <class Key>
    [[nodiscard]] const_iterator find_impl(const Key &k) const noexcept {
        const_iterator it = lower_bound_impl(k);
        if (it != data_.end() && !less_keys(k, *it)) {
            return it;
        }
        return data_.end();
    }

    template <class Key>
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range_impl(const Key &k) const noexcept {
        const_iterator it = lower_bound_impl(k);
        if (it != data_.end() && !less_keys(k, *it)) {
            return Pair<const_iterator, const_iterator>{it, it + 1};
        }
        return Pair<const_iterator, const_iterator>{it, it};
    }

    template <class U>
    Pair<iterator, bool> insert_val_impl(U &&val) noexcept(is_nothrow_constructible_v<K, U &&>) {
        const_iterator pos = lower_bound_impl(val);
        if (pos != data_.end() && !less_keys(val, *pos)) {
            return Pair<iterator, bool>{pos, false};
        }
        return Pair<iterator, bool>{data_.insert(pos, loia::forward<U>(val)), true};
    }

    iterator insert_hint_impl(const_iterator hint, K &&val) noexcept {
        detail::debug_assert(hint >= data_.begin() && hint <= data_.end());
        const bool after_prev = (hint == data_.begin()) || less_keys(*(hint - 1), val);
        const bool before_next = (hint == data_.end()) || less_keys(val, *hint);
        if (after_prev && before_next) {
            return data_.insert(hint, loia::move(val));
        }
        if (hint != data_.end() && !less_keys(val, *hint) && !less_keys(*hint, val)) {
            return hint;
        }
        if (hint != data_.begin() && !less_keys(*(hint - 1), val) && !less_keys(val, *(hint - 1))) {
            return hint - 1;
        }
        return insert_val_impl(loia::move(val)).first;
    }

    template <class Key>
    usize erase_key_impl(const Key &k) noexcept {
        const_iterator it = find_impl(k);
        if (it == data_.end()) return 0;
        loia::ignore = data_.erase(it);
        return 1;
    }

    Vec<K> data_{};
    LOIA_NO_UNIQUE_ADDRESS Compare comp_{};
};

template <class K, class Compare>
inline void swap(FlatSet<K, Compare> &lhs, FlatSet<K, Compare> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class Compare>
struct IsTriviallyRelocatable<FlatSet<K, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

template <class K, class V, class Compare = detail::flat_detail::DefaultLess<K>>
class FlatMap {
public:
    using key_type = K;
    using mapped_type = V;
    using value_type = Pair<K, V>;
    using key_compare = Compare;
    using size_type = usize;
    using difference_type = isize;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = value_type *;
    using const_pointer = const value_type *;
    using iterator = value_type *;
    using const_iterator = const value_type *;
    using reverse_iterator = detail::flat_detail::ReverseIterator<iterator>;
    using const_reverse_iterator = detail::flat_detail::ReverseIterator<const_iterator>;

    struct value_compare {
        Compare comp{};

        constexpr bool operator()(const value_type &a, const value_type &b) const noexcept {
            return static_cast<bool>(comp(a.first, b.first));
        }
    };

    constexpr FlatMap() noexcept(is_nothrow_default_constructible_v<Compare>)
        requires(is_default_constructible_v<Compare>)
    = default;

    constexpr explicit FlatMap(const Compare &comp) noexcept(is_nothrow_copy_constructible_v<Compare>) : comp_(comp) {}

    template <class InputIt>
        requires(detail::flat_detail::InputIterLike<InputIt>)
    FlatMap(InputIt first, InputIt last, const Compare &comp = Compare()) : comp_(comp) {
        insert(first, last);
    }

    template <usize N>
        requires(is_copy_constructible_v<value_type>)
    FlatMap(const value_type (&arr)[N], const Compare &comp = Compare()) : comp_(comp) {
        insert(arr, arr + N);
    }

    [[nodiscard]] static FlatMap from_span(Span<const value_type> s, const Compare &comp = Compare())
        requires(is_copy_constructible_v<value_type>)
    {
        return FlatMap(s.begin(), s.end(), comp);
    }

    FlatMap(const FlatMap &other)
        requires(is_copy_constructible_v<value_type> && is_copy_constructible_v<Compare>)
        : data_(other.data_), comp_(other.comp_) {}

    FlatMap &operator=(const FlatMap &other)
        requires(is_copy_constructible_v<value_type> && is_copy_constructible_v<Compare>)
    {
        if (this == loia::addressof(other)) return *this;
        FlatMap tmp(other);
        swap(tmp);
        return *this;
    }

    FlatMap(FlatMap &&other) noexcept : comp_(loia::move(other.comp_)) { data_ = loia::move(other.data_); }

    FlatMap &operator=(FlatMap &&other) noexcept {
        if (this == loia::addressof(other)) return *this;
        Compare new_comp = loia::move(other.comp_);
        Vec<value_type> new_data = loia::move(other.data_);
        data_ = loia::move(new_data);
        comp_ = loia::move(new_comp);
        return *this;
    }

    constexpr ~FlatMap() noexcept {
        static_assert(NothrowMoveOrImmovable<Compare>,
                      "loia::FlatMap forbids throwing destructors and throwing move operations for comparator");
        static_assert(NothrowBinaryPredicate<const Compare, const K &>, "loia::FlatMap requires a noexcept comparator");
    }

    [[nodiscard]] constexpr iterator begin() noexcept [[clang::lifetimebound]] { return data_.begin(); }

    [[nodiscard]] constexpr const_iterator begin() const noexcept [[clang::lifetimebound]] { return data_.begin(); }

    [[nodiscard]] constexpr iterator end() noexcept [[clang::lifetimebound]] { return data_.end(); }

    [[nodiscard]] constexpr const_iterator end() const noexcept [[clang::lifetimebound]] { return data_.end(); }

    [[nodiscard]] constexpr const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return data_.cbegin(); }

    [[nodiscard]] constexpr const_iterator cend() const noexcept [[clang::lifetimebound]] { return data_.cend(); }

    [[nodiscard]] constexpr reverse_iterator rbegin() noexcept [[clang::lifetimebound]] { return reverse_iterator(end()); }

    [[nodiscard]] constexpr const_reverse_iterator rbegin() const noexcept [[clang::lifetimebound]] {
        return const_reverse_iterator(end());
    }

    [[nodiscard]] constexpr reverse_iterator rend() noexcept [[clang::lifetimebound]] { return reverse_iterator(begin()); }

    [[nodiscard]] constexpr const_reverse_iterator rend() const noexcept [[clang::lifetimebound]] {
        return const_reverse_iterator(begin());
    }

    [[nodiscard]] constexpr const_reverse_iterator crbegin() const noexcept [[clang::lifetimebound]] { return rbegin(); }

    [[nodiscard]] constexpr const_reverse_iterator crend() const noexcept [[clang::lifetimebound]] { return rend(); }

    [[nodiscard]] constexpr value_type *data() noexcept [[clang::lifetimebound]] { return data_.data(); }

    [[nodiscard]] constexpr const value_type *data() const noexcept [[clang::lifetimebound]] { return data_.data(); }

    [[nodiscard]] constexpr Span<value_type> as_span() noexcept [[clang::lifetimebound]] { return data_.as_span(); }

    [[nodiscard]] constexpr Span<const value_type> as_span() const noexcept [[clang::lifetimebound]] { return data_.as_span(); }

    [[nodiscard]] constexpr Span<value_type> span() noexcept [[clang::lifetimebound]] { return data_.span(); }

    [[nodiscard]] constexpr Span<const value_type> span() const noexcept [[clang::lifetimebound]] { return data_.span(); }

    [[nodiscard]] value_type &front() noexcept [[clang::lifetimebound]] { return data_.front(); }

    [[nodiscard]] const value_type &front() const noexcept [[clang::lifetimebound]] { return data_.front(); }

    [[nodiscard]] value_type &back() noexcept [[clang::lifetimebound]] { return data_.back(); }

    [[nodiscard]] const value_type &back() const noexcept [[clang::lifetimebound]] { return data_.back(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return data_.empty(); }

    [[nodiscard]] constexpr usize size() const noexcept { return data_.size(); }

    [[nodiscard]] constexpr usize capacity() const noexcept { return data_.capacity(); }

    [[nodiscard]] static constexpr usize max_size() noexcept { return Vec<value_type>::max_size(); }

    void reserve(usize min_cap) noexcept { data_.reserve(min_cap); }

    void shrink_to_fit() noexcept { data_.shrink_to_fit(); }

    void clear() noexcept { data_.clear(); }

    [[nodiscard]] constexpr key_compare key_comp() const { return comp_; }

    [[nodiscard]] constexpr value_compare value_comp() const { return value_compare{comp_}; }

    [[nodiscard]] iterator lower_bound(const K &k) noexcept [[clang::lifetimebound]] { return lower_bound_mut(k); }

    [[nodiscard]] const_iterator lower_bound(const K &k) const noexcept [[clang::lifetimebound]] { return lower_bound_const(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator lower_bound(const Key &k) noexcept [[clang::lifetimebound]] {
        return lower_bound_mut(k);
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator lower_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return lower_bound_const(k);
    }

    [[nodiscard]] iterator upper_bound(const K &k) noexcept [[clang::lifetimebound]] { return upper_bound_mut(k); }

    [[nodiscard]] const_iterator upper_bound(const K &k) const noexcept [[clang::lifetimebound]] { return upper_bound_const(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator upper_bound(const Key &k) noexcept [[clang::lifetimebound]] {
        return upper_bound_mut(k);
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator upper_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return upper_bound_const(k);
    }

    [[nodiscard]] Pair<iterator, iterator> equal_range(const K &k) noexcept [[clang::lifetimebound]] { return equal_range_mut(k); }

    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const K &k) const noexcept [[clang::lifetimebound]] {
        return equal_range_const(k);
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<iterator, iterator> equal_range(const Key &k) noexcept [[clang::lifetimebound]] {
        return equal_range_mut(k);
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const Key &k) const noexcept [[clang::lifetimebound]] {
        return equal_range_const(k);
    }

    [[nodiscard]] iterator find(const K &k) noexcept [[clang::lifetimebound]] { return find_mut(k); }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return find_const(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator find(const Key &k) noexcept [[clang::lifetimebound]] {
        return find_mut(k);
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator find(const Key &k) const noexcept [[clang::lifetimebound]] {
        return find_const(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return find_const(k) != end(); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] bool contains(const Key &k) const noexcept {
        return find_const(k) != end();
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return contains(k) ? 1 : 0; }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] usize count(const Key &k) const noexcept {
        return contains(k) ? 1 : 0;
    }

    [[nodiscard]] V &at(const K &k) noexcept [[clang::lifetimebound]] { return at_mut(k); }

    [[nodiscard]] const V &at(const K &k) const noexcept [[clang::lifetimebound]] { return at_const(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] V &at(const Key &k) noexcept [[clang::lifetimebound]] {
        return at_mut(k);
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const V &at(const Key &k) const noexcept [[clang::lifetimebound]] {
        return at_const(k);
    }

    [[nodiscard]] Optional<V &> get(const K &k) noexcept [[clang::lifetimebound]] { return get_mut(k); }

    [[nodiscard]] Optional<const V &> get(const K &k) const noexcept [[clang::lifetimebound]] { return get_const(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Optional<V &> get(const Key &k) noexcept [[clang::lifetimebound]] {
        return get_mut(k);
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Optional<const V &> get(const Key &k) const noexcept [[clang::lifetimebound]] {
        return get_const(k);
    }

    V &operator[](const K &k) [[clang::lifetimebound]] requires(is_copy_constructible_v<K> &&is_default_constructible_v<V>) {
        return try_emplace(k).first->second;
    }

    V &operator[](K &&k) [[clang::lifetimebound]] requires(is_move_constructible_v<K> &&is_default_constructible_v<V>) {
        return try_emplace(loia::move(k)).first->second;
    }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key> && is_constructible_v<K, Key &&> &&
                 is_default_constructible_v<V>)
    V &operator[](Key &&k) [[clang::lifetimebound]] {
        if constexpr (detail::flat_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return try_emplace(K(loia::forward<Key>(k))).first->second;
        } else {
            return try_emplace_transparent_impl(loia::forward<Key>(k)).first->second;
        }
    }

    Pair<iterator, bool> insert(const value_type &val)
        requires(is_copy_constructible_v<value_type>)
    {
        return insert_val_impl(val);
    }

    Pair<iterator, bool> insert(value_type &&val) noexcept
        requires(is_move_constructible_v<value_type>)
    {
        return insert_val_impl(loia::move(val));
    }

    template <class P>
        requires(detail::flat_detail::PairLikeFor<P, K, V>)
    Pair<iterator, bool> insert(P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return insert_val_impl(loia::move(staged));
    }

    iterator insert(const_iterator hint, const value_type &val)
        requires(is_copy_constructible_v<value_type>)
    {
        return emplace_hint(hint, val);
    }

    iterator insert(const_iterator hint, value_type &&val) noexcept
        requires(is_move_constructible_v<value_type>)
    {
        return insert_hint_impl(hint, loia::move(val));
    }

    template <class P>
        requires(detail::flat_detail::PairLikeFor<P, K, V>)
    iterator insert(const_iterator hint, P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return insert_hint_impl(hint, loia::move(staged));
    }

    template <class InputIt>
        requires(detail::flat_detail::InputIterLike<InputIt>)
    void insert(InputIt first, InputIt last) {
        if constexpr (Movable<value_type>) {
            if (data_.empty()) {
                Vec<value_type> tmp;
                for (; first != last; ++first) {
                    auto &&elem = *first;
                    tmp.emplace_back(
                        value_type{K(loia::forward<decltype(elem)>(elem).first), V(loia::forward<decltype(elem)>(elem).second)});
                }
                if (tmp.size() > 1) {
                    loia::stable_sort(tmp.begin(), tmp.end(),
                                      [this](const value_type &a, const value_type &b) noexcept { return less_keys(a.first, b.first); });
                    value_type *new_end = loia::unique(tmp.begin(), tmp.end(), [this](const value_type &a, const value_type &b) noexcept {
                        return !less_keys(a.first, b.first) && !less_keys(b.first, a.first);
                    });
                    loia::ignore = tmp.erase(new_end, tmp.end());
                }
                data_.swap(tmp);
                return;
            }
        }
        for (; first != last; ++first) {
            auto &&elem = *first;
            loia::ignore = emplace(K(loia::forward<decltype(elem)>(elem).first), V(loia::forward<decltype(elem)>(elem).second));
        }
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    Pair<iterator, bool> emplace(KArg &&k, VArg &&v) {
        value_type staged{K(loia::forward<KArg>(k)), V(loia::forward<VArg>(v))};
        return insert_val_impl(loia::move(staged));
    }

    template <class P>
        requires(detail::flat_detail::PairLikeFor<P, K, V>)
    Pair<iterator, bool> emplace(P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return insert_val_impl(loia::move(staged));
    }

    template <class... Args>
        requires(sizeof...(Args) != 2 && !(sizeof...(Args) == 1 && (detail::flat_detail::PairLikeFor<Args, K, V> && ...)) &&
                 is_constructible_v<value_type, Args &&...>)
    Pair<iterator, bool> emplace(Args &&...args) {
        value_type staged(loia::forward<Args>(args)...);
        return insert_val_impl(loia::move(staged));
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    iterator emplace_hint(const_iterator hint, KArg &&k, VArg &&v) {
        value_type staged{K(loia::forward<KArg>(k)), V(loia::forward<VArg>(v))};
        return insert_hint_impl(hint, loia::move(staged));
    }

    template <class P>
        requires(detail::flat_detail::PairLikeFor<P, K, V>)
    iterator emplace_hint(const_iterator hint, P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return insert_hint_impl(hint, loia::move(staged));
    }

    template <class... Args>
        requires(sizeof...(Args) != 2 && !(sizeof...(Args) == 1 && (detail::flat_detail::PairLikeFor<Args, K, V> && ...)) &&
                 is_constructible_v<value_type, Args &&...>)
    iterator emplace_hint(const_iterator hint, Args &&...args) {
        value_type staged(loia::forward<Args>(args)...);
        return insert_hint_impl(hint, loia::move(staged));
    }

    template <class... Args>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(const K &k, Args &&...args) {
        return try_emplace_impl(k, loia::forward<Args>(args)...);
    }

    template <class... Args>
        requires(is_move_constructible_v<K> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(K &&k, Args &&...args) {
        return try_emplace_impl(loia::move(k), loia::forward<Args>(args)...);
    }

    template <class Key, class... Args>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key> && !is_convertible_v<Key &&, iterator> &&
                 !is_convertible_v<Key &&, const_iterator> && is_constructible_v<K, Key &&> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(Key &&k, Args &&...args) {
        if constexpr (detail::flat_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return try_emplace(K(loia::forward<Key>(k)), loia::forward<Args>(args)...);
        } else {
            return try_emplace_transparent_impl(loia::forward<Key>(k), loia::forward<Args>(args)...);
        }
    }

    template <class... Args>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator hint, const K &k, Args &&...args) {
        return try_emplace_hint_impl(hint, k, loia::forward<Args>(args)...);
    }

    template <class... Args>
        requires(is_move_constructible_v<K> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator hint, K &&k, Args &&...args) {
        return try_emplace_hint_impl(hint, loia::move(k), loia::forward<Args>(args)...);
    }

    template <class Key, class... Args>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key> && is_constructible_v<K, Key &&> &&
                 is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator hint, Key &&k, Args &&...args) {
        if constexpr (detail::flat_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return try_emplace(hint, K(loia::forward<Key>(k)), loia::forward<Args>(args)...);
        } else {
            return try_emplace_hint_transparent_impl(hint, loia::forward<Key>(k), loia::forward<Args>(args)...);
        }
    }

    template <class M>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(const K &k, M &&v) {
        return insert_or_assign_impl(k, loia::forward<M>(v));
    }

    template <class M>
        requires(is_move_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(K &&k, M &&v) {
        return insert_or_assign_impl(loia::move(k), loia::forward<M>(v));
    }

    template <class Key, class M>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key> && is_constructible_v<K, Key &&> &&
                 is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(Key &&k, M &&v) {
        if constexpr (detail::flat_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return insert_or_assign(K(loia::forward<Key>(k)), loia::forward<M>(v));
        } else {
            return insert_or_assign_transparent_impl(loia::forward<Key>(k), loia::forward<M>(v));
        }
    }

    template <class M>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator hint, const K &k, M &&v) {
        return insert_or_assign_hint_impl(hint, k, loia::forward<M>(v));
    }

    template <class M>
        requires(is_move_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator hint, K &&k, M &&v) {
        return insert_or_assign_hint_impl(hint, loia::move(k), loia::forward<M>(v));
    }

    template <class Key, class M>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key> && is_constructible_v<K, Key &&> &&
                 is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator hint, Key &&k, M &&v) {
        if constexpr (detail::flat_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return insert_or_assign(hint, K(loia::forward<Key>(k)), loia::forward<M>(v));
        } else {
            return insert_or_assign_hint_transparent_impl(hint, loia::forward<Key>(k), loia::forward<M>(v));
        }
    }

    iterator erase(iterator pos) noexcept { return data_.erase(pos); }

    iterator erase(const_iterator pos) noexcept { return data_.erase(pos); }

    iterator erase(const_iterator first, const_iterator last) noexcept { return data_.erase(first, last); }

    usize erase(const K &k) noexcept { return erase_key_impl(k); }

    template <class Key>
        requires(detail::flat_detail::TransparentComparable<Compare, K, Key> && !is_convertible_v<Key &&, iterator> &&
                 !is_convertible_v<Key &&, const_iterator>)
    usize erase(const Key &k) noexcept {
        return erase_key_impl(k);
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        return data_.erase_if(loia::move(pred));
    }

    void swap(FlatMap &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(comp_, other.comp_))) {
        detail::adl_swap_impl::adl_swap(comp_, other.comp_);
        data_.swap(other.data_);
    }

    friend bool operator==(const FlatMap &lhs, const FlatMap &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return lhs.data_ == rhs.data_;
    }

    friend bool operator!=(const FlatMap &lhs, const FlatMap &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return lhs.data_ != rhs.data_;
    }

    friend bool operator<(const FlatMap &lhs, const FlatMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return lhs.data_ < rhs.data_;
    }

    friend bool operator<=(const FlatMap &lhs, const FlatMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return lhs.data_ <= rhs.data_;
    }

    friend bool operator>(const FlatMap &lhs, const FlatMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return lhs.data_ > rhs.data_;
    }

    friend bool operator>=(const FlatMap &lhs, const FlatMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return lhs.data_ >= rhs.data_;
    }

private:
    template <class A, class B>
    [[nodiscard]] constexpr bool less_keys(const A &a, const B &b) const noexcept {
        return static_cast<bool>(comp_(a, b));
    }

    template <class Key>
    [[nodiscard]] iterator lower_bound_mut(const Key &k) noexcept {
        return loia::lower_bound(data_.begin(), data_.end(), k,
                                 [this](const value_type &elem, const Key &key) noexcept { return less_keys(elem.first, key); });
    }

    template <class Key>
    [[nodiscard]] const_iterator lower_bound_const(const Key &k) const noexcept {
        return loia::lower_bound(data_.begin(), data_.end(), k,
                                 [this](const value_type &elem, const Key &key) noexcept { return less_keys(elem.first, key); });
    }

    template <class Key>
    [[nodiscard]] iterator upper_bound_mut(const Key &k) noexcept {
        return loia::upper_bound(data_.begin(), data_.end(), k,
                                 [this](const Key &key, const value_type &elem) noexcept { return less_keys(key, elem.first); });
    }

    template <class Key>
    [[nodiscard]] const_iterator upper_bound_const(const Key &k) const noexcept {
        return loia::upper_bound(data_.begin(), data_.end(), k,
                                 [this](const Key &key, const value_type &elem) noexcept { return less_keys(key, elem.first); });
    }

    template <class Key>
    [[nodiscard]] iterator find_mut(const Key &k) noexcept {
        iterator it = lower_bound_mut(k);
        if (it != data_.end() && !less_keys(k, it->first)) {
            return it;
        }
        return data_.end();
    }

    template <class Key>
    [[nodiscard]] const_iterator find_const(const Key &k) const noexcept {
        const_iterator it = lower_bound_const(k);
        if (it != data_.end() && !less_keys(k, it->first)) {
            return it;
        }
        return data_.end();
    }

    template <class Key>
    [[nodiscard]] Pair<iterator, iterator> equal_range_mut(const Key &k) noexcept {
        iterator it = lower_bound_mut(k);
        if (it != data_.end() && !less_keys(k, it->first)) {
            return Pair<iterator, iterator>{it, it + 1};
        }
        return Pair<iterator, iterator>{it, it};
    }

    template <class Key>
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range_const(const Key &k) const noexcept {
        const_iterator it = lower_bound_const(k);
        if (it != data_.end() && !less_keys(k, it->first)) {
            return Pair<const_iterator, const_iterator>{it, it + 1};
        }
        return Pair<const_iterator, const_iterator>{it, it};
    }

    template <class Key>
    [[nodiscard]] V &at_mut(const Key &k) noexcept {
        iterator it = find_mut(k);
        if (it == data_.end()) __builtin_trap();
        return it->second;
    }

    template <class Key>
    [[nodiscard]] const V &at_const(const Key &k) const noexcept {
        const_iterator it = find_const(k);
        if (it == data_.end()) __builtin_trap();
        return it->second;
    }

    template <class Key>
    [[nodiscard]] Optional<V &> get_mut(const Key &k) noexcept {
        iterator it = find_mut(k);
        if (it == data_.end()) return nullopt;
        return it->second;
    }

    template <class Key>
    [[nodiscard]] Optional<const V &> get_const(const Key &k) const noexcept {
        const_iterator it = find_const(k);
        if (it == data_.end()) return nullopt;
        return it->second;
    }

    template <class U>
    Pair<iterator, bool> insert_val_impl(U &&val) noexcept(is_nothrow_constructible_v<value_type, U &&>) {
        iterator pos = lower_bound_mut(val.first);
        if (pos != data_.end() && !less_keys(val.first, pos->first)) {
            return Pair<iterator, bool>{pos, false};
        }
        return Pair<iterator, bool>{data_.insert(pos, loia::forward<U>(val)), true};
    }

    iterator insert_hint_impl(const_iterator hint, value_type &&val) noexcept {
        detail::debug_assert(hint >= data_.begin() && hint <= data_.end());
        const bool after_prev = (hint == data_.begin()) || less_keys((hint - 1)->first, val.first);
        const bool before_next = (hint == data_.end()) || less_keys(val.first, hint->first);
        if (after_prev && before_next) {
            return data_.insert(hint, loia::move(val));
        }
        if (hint != data_.end() && !less_keys(val.first, hint->first) && !less_keys(hint->first, val.first)) {
            return data_.begin() + (hint - data_.begin());
        }
        if (hint != data_.begin() && !less_keys((hint - 1)->first, val.first) && !less_keys(val.first, (hint - 1)->first)) {
            return data_.begin() + ((hint - 1) - data_.begin());
        }
        return insert_val_impl(loia::move(val)).first;
    }

    template <class KeyArg, class... Args>
    Pair<iterator, bool> try_emplace_impl(KeyArg &&k, Args &&...args) {
        iterator pos = lower_bound_mut(k);
        if (pos != data_.end() && !less_keys(k, pos->first)) {
            return Pair<iterator, bool>{pos, false};
        }
        value_type staged{loia::forward<KeyArg>(k), V(loia::forward<Args>(args)...)};
        return Pair<iterator, bool>{data_.insert(pos, loia::move(staged)), true};
    }

    template <class Key, class... Args>
    Pair<iterator, bool> try_emplace_transparent_impl(Key &&k, Args &&...args) {
        iterator pos = lower_bound_mut(k);
        if (pos != data_.end() && !less_keys(k, pos->first)) {
            return Pair<iterator, bool>{pos, false};
        }
        value_type staged{K(loia::forward<Key>(k)), V(loia::forward<Args>(args)...)};
        return Pair<iterator, bool>{data_.insert(pos, loia::move(staged)), true};
    }

    template <class KeyArg, class M>
    Pair<iterator, bool> insert_or_assign_impl(KeyArg &&k, M &&v) {
        iterator pos = lower_bound_mut(k);
        if (pos != data_.end() && !less_keys(k, pos->first)) {
            pos->second = loia::forward<M>(v);
            return Pair<iterator, bool>{pos, false};
        }
        value_type staged{loia::forward<KeyArg>(k), V(loia::forward<M>(v))};
        return Pair<iterator, bool>{data_.insert(pos, loia::move(staged)), true};
    }

    template <class Key, class M>
    Pair<iterator, bool> insert_or_assign_transparent_impl(Key &&k, M &&v) {
        iterator pos = lower_bound_mut(k);
        if (pos != data_.end() && !less_keys(k, pos->first)) {
            pos->second = loia::forward<M>(v);
            return Pair<iterator, bool>{pos, false};
        }
        value_type staged{K(loia::forward<Key>(k)), V(loia::forward<M>(v))};
        return Pair<iterator, bool>{data_.insert(pos, loia::move(staged)), true};
    }

    template <class KeyArg, class... Args>
    iterator try_emplace_hint_impl(const_iterator hint, KeyArg &&k, Args &&...args) {
        detail::debug_assert(hint >= data_.begin() && hint <= data_.end());
        const bool after_prev = (hint == data_.begin()) || less_keys((hint - 1)->first, k);
        const bool before_next = (hint == data_.end()) || less_keys(k, hint->first);
        if (after_prev && before_next) {
            value_type staged{loia::forward<KeyArg>(k), V(loia::forward<Args>(args)...)};
            return data_.insert(hint, loia::move(staged));
        }
        if (hint != data_.end() && !less_keys(k, hint->first) && !less_keys(hint->first, k)) {
            return data_.begin() + (hint - data_.begin());
        }
        if (hint != data_.begin() && !less_keys((hint - 1)->first, k) && !less_keys(k, (hint - 1)->first)) {
            return data_.begin() + ((hint - 1) - data_.begin());
        }
        return try_emplace_impl(loia::forward<KeyArg>(k), loia::forward<Args>(args)...).first;
    }

    template <class Key, class... Args>
    iterator try_emplace_hint_transparent_impl(const_iterator hint, Key &&k, Args &&...args) {
        detail::debug_assert(hint >= data_.begin() && hint <= data_.end());
        const bool after_prev = (hint == data_.begin()) || less_keys((hint - 1)->first, k);
        const bool before_next = (hint == data_.end()) || less_keys(k, hint->first);
        if (after_prev && before_next) {
            value_type staged{K(loia::forward<Key>(k)), V(loia::forward<Args>(args)...)};
            return data_.insert(hint, loia::move(staged));
        }
        if (hint != data_.end() && !less_keys(k, hint->first) && !less_keys(hint->first, k)) {
            return data_.begin() + (hint - data_.begin());
        }
        if (hint != data_.begin() && !less_keys((hint - 1)->first, k) && !less_keys(k, (hint - 1)->first)) {
            return data_.begin() + ((hint - 1) - data_.begin());
        }
        return try_emplace_transparent_impl(loia::forward<Key>(k), loia::forward<Args>(args)...).first;
    }

    template <class KeyArg, class M>
    iterator insert_or_assign_hint_impl(const_iterator hint, KeyArg &&k, M &&v) {
        detail::debug_assert(hint >= data_.begin() && hint <= data_.end());
        const bool after_prev = (hint == data_.begin()) || less_keys((hint - 1)->first, k);
        const bool before_next = (hint == data_.end()) || less_keys(k, hint->first);
        if (after_prev && before_next) {
            value_type staged{loia::forward<KeyArg>(k), V(loia::forward<M>(v))};
            return data_.insert(hint, loia::move(staged));
        }
        if (hint != data_.end() && !less_keys(k, hint->first) && !less_keys(hint->first, k)) {
            iterator it = data_.begin() + (hint - data_.begin());
            it->second = loia::forward<M>(v);
            return it;
        }
        if (hint != data_.begin() && !less_keys((hint - 1)->first, k) && !less_keys(k, (hint - 1)->first)) {
            iterator it = data_.begin() + ((hint - 1) - data_.begin());
            it->second = loia::forward<M>(v);
            return it;
        }
        return insert_or_assign_impl(loia::forward<KeyArg>(k), loia::forward<M>(v)).first;
    }

    template <class Key, class M>
    iterator insert_or_assign_hint_transparent_impl(const_iterator hint, Key &&k, M &&v) {
        detail::debug_assert(hint >= data_.begin() && hint <= data_.end());
        const bool after_prev = (hint == data_.begin()) || less_keys((hint - 1)->first, k);
        const bool before_next = (hint == data_.end()) || less_keys(k, hint->first);
        if (after_prev && before_next) {
            value_type staged{K(loia::forward<Key>(k)), V(loia::forward<M>(v))};
            return data_.insert(hint, loia::move(staged));
        }
        if (hint != data_.end() && !less_keys(k, hint->first) && !less_keys(hint->first, k)) {
            iterator it = data_.begin() + (hint - data_.begin());
            it->second = loia::forward<M>(v);
            return it;
        }
        if (hint != data_.begin() && !less_keys((hint - 1)->first, k) && !less_keys(k, (hint - 1)->first)) {
            iterator it = data_.begin() + ((hint - 1) - data_.begin());
            it->second = loia::forward<M>(v);
            return it;
        }
        return insert_or_assign_transparent_impl(loia::forward<Key>(k), loia::forward<M>(v)).first;
    }

    template <class Key>
    usize erase_key_impl(const Key &k) noexcept {
        iterator it = find_mut(k);
        if (it == data_.end()) return 0;
        loia::ignore = data_.erase(it);
        return 1;
    }

    Vec<value_type> data_{};
    LOIA_NO_UNIQUE_ADDRESS Compare comp_{};
};

template <class K, class V, class Compare>
inline void swap(FlatMap<K, V, Compare> &lhs, FlatMap<K, V, Compare> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class V, class Compare>
struct IsTriviallyRelocatable<FlatMap<K, V, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

} // namespace loia

export namespace loia {

namespace detail::btree_detail {

template <class C>
concept IsTransparent = requires { typename C::is_transparent; };

template <class C, class K, class Key>
concept TransparentComparable =
    IsTransparent<C> && !SameAs<remove_cvref_t<Key>, K> && NothrowBinaryPredicate<const C, const K &, const Key &> &&
    NothrowBinaryPredicate<const C, const Key &, const K &>;

template <class K, class Key>
inline constexpr bool NeedsArithmeticKeyMaterialization =
    is_arithmetic_v<remove_cvref_t<K>> && is_arithmetic_v<remove_cvref_t<Key>> && !SameAs<remove_cvref_t<Key>, remove_cvref_t<K>>;

template <class S>
concept CharStringLike = !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> && requires(const remove_cvref_t<S> &s) {
    requires(SameAs<decltype(s.data()), const char *> || SameAs<decltype(s.data()), char *>);
    { s.size() } -> Integral;
};

template <class S>
concept TransparentStrArg =
    SameAs<remove_cvref_t<S>, StrView> || SameAs<decay_t<S>, const char *> || SameAs<decay_t<S>, char *> || CharStringLike<S>;

[[nodiscard]] constexpr StrView to_str_view(StrView sv) noexcept { return sv; }

[[nodiscard]] constexpr StrView to_str_view(const char *s) noexcept { return s ? StrView(s) : StrView(); }

template <CharStringLike S>
    requires(!SameAs<remove_cvref_t<S>, StrView>)
[[nodiscard]] constexpr StrView to_str_view(const S &s) noexcept {
    return StrView(s.data(), static_cast<usize>(s.size()));
}

struct TransparentStrLess {
    using is_transparent = void;

    template <class A, class B>
        requires(TransparentStrArg<A> && TransparentStrArg<B>)
    [[nodiscard]] constexpr bool operator()(const A &a, const B &b) const noexcept {
        return to_str_view(a) < to_str_view(b);
    }
};

template <class K>
struct KeyLess {
    [[nodiscard]] constexpr bool operator()(const K &a, const K &b) const noexcept
        requires(NothrowBinaryPredicate<Less, const K &>)
    {
        return Less{}(a, b);
    }
};

template <class K>
using DefaultLess = conditional_t<CharStringLike<K>, TransparentStrLess, KeyLess<K>>;

template <class P, class K, class V>
concept PairLikeFor = !SameAs<remove_cvref_t<P>, Pair<K, V>> && requires(P &&p) {
    loia::forward<P>(p).first;
    loia::forward<P>(p).second;
    requires is_constructible_v<K, decltype((loia::forward<P>(p).first))>;
    requires is_constructible_v<V, decltype((loia::forward<P>(p).second))>;
};

template <class It>
concept InputIterLike = requires(It &it, const It &a, const It &b) {
    ++it;
    *it;
    { a != b } -> ConvertibleTo<bool>;
};

template <class Iter>
class ReverseIterator {
    template <class OtherIter>
    friend class ReverseIterator;

public:
    using iterator_type = Iter;
    using value_type = typename Iter::value_type;
    using difference_type = typename Iter::difference_type;
    using pointer = typename Iter::pointer;
    using reference = typename Iter::reference;

    constexpr ReverseIterator() noexcept = default;

    constexpr explicit ReverseIterator(Iter it) noexcept : current_(it) {}

    template <class OtherIter>
        requires(!SameAs<OtherIter, Iter> && is_convertible_v<OtherIter, Iter>)
    constexpr ReverseIterator(const ReverseIterator<OtherIter> &other) noexcept : current_(other.current_) {}

    [[nodiscard]] constexpr Iter base() const noexcept { return current_; }

    [[nodiscard]] reference operator*() const noexcept {
        Iter tmp = current_;
        --tmp;
        return *tmp;
    }

    [[nodiscard]] pointer operator->() const noexcept { return loia::addressof(operator*()); }

    ReverseIterator &operator++() noexcept {
        --current_;
        return *this;
    }

    ReverseIterator operator++(int) noexcept {
        ReverseIterator tmp(*this);
        --current_;
        return tmp;
    }

    ReverseIterator &operator--() noexcept {
        ++current_;
        return *this;
    }

    ReverseIterator operator--(int) noexcept {
        ReverseIterator tmp(*this);
        ++current_;
        return tmp;
    }

private:
    Iter current_{};
};

template <class It1, class It2>
[[nodiscard]] constexpr bool operator==(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return lhs.base() == rhs.base();
}

template <class It1, class It2>
[[nodiscard]] constexpr bool operator!=(const ReverseIterator<It1> &lhs, const ReverseIterator<It2> &rhs) noexcept {
    return lhs.base() != rhs.base();
}

template <class K, class V, class Compare, bool IsMultiFlag>
struct MapParams {
    using key_type = K;
    using mapped_type = V;
    using value_type = Pair<K, V>;
    using key_compare = Compare;
    static constexpr bool is_multi = IsMultiFlag;
    static constexpr bool is_map = true;

    static constexpr const K &key_of(const value_type &v) noexcept { return v.first; }
};

template <class K, class Compare, bool IsMultiFlag>
struct SetParams {
    using key_type = K;
    using mapped_type = void;
    using value_type = K;
    using key_compare = Compare;
    static constexpr bool is_multi = IsMultiFlag;
    static constexpr bool is_map = false;

    static constexpr const K &key_of(const value_type &v) noexcept { return v; }
};

template <class Params>
class BTree {
    friend struct detail::BTreeDebugAccess;

public:
    using key_type = typename Params::key_type;
    using mapped_type = typename Params::mapped_type;
    using value_type = typename Params::value_type;
    using key_compare = typename Params::key_compare;
    using size_type = usize;
    using difference_type = isize;
    static constexpr bool is_multi = Params::is_multi;
    static constexpr bool is_map = Params::is_map;

    struct Node {
        Node *parent = nullptr;
        u16 count = 0;
        u16 pos_in_parent = 0;
        bool is_leaf = true;
    };

    static constexpr usize kHeaderBytes = sizeof(Node);
    static constexpr usize kRawSlots = (256 > kHeaderBytes + sizeof(value_type)) ? ((256 - kHeaderBytes) / sizeof(value_type)) : 5;
    static constexpr usize kClampedSlots = kRawSlots < 5 ? 5 : (kRawSlots > 63 ? 63 : kRawSlots);
    // Odd kMaxSlots = 2 * kMinSlots + 1 makes splits and merges completely symmetric.
    static constexpr usize kMaxSlots = kClampedSlots | usize{1};
    static constexpr usize kMinSlots = kMaxSlots / 2;

    static_assert(kMaxSlots >= 5 && kMaxSlots <= 63 && (kMaxSlots % 2 == 1), "BTree node capacity must be odd in [5, 63]");
    static_assert(kMinSlots >= 2 && kMaxSlots == 2 * kMinSlots + 1, "BTree kMinSlots invariant");
    static_assert(NothrowRelocatable<value_type>, "loia::BTree requires nothrow-movable, nothrow-destructible element types");
    static_assert(NothrowMoveOrImmovable<key_compare>,
                  "loia::BTree forbids throwing destructors and throwing move operations for comparator");
    static_assert(NothrowBinaryPredicate<const key_compare, const key_type &>, "loia::BTree requires a noexcept comparator");

    struct LeafNode : Node {
        LeafNode() noexcept {}

        alignas(value_type) unsigned char storage[kMaxSlots * sizeof(value_type)];
    };

    struct InternalNode : LeafNode {
        InternalNode() noexcept { this->is_leaf = false; }

        Node *children[kMaxSlots + 1];
    };

    template <bool IsConst>
    class IteratorImpl {
        friend class BTree;
        friend class IteratorImpl<true>;
        friend struct detail::BTreeDebugAccess;

    public:
        using value_type = typename Params::value_type;
        using difference_type = isize;
        using pointer = conditional_t<IsConst, const value_type *, value_type *>;
        using reference = conditional_t<IsConst, const value_type &, value_type &>;

        constexpr IteratorImpl() noexcept = default;

        template <bool OtherConst>
            requires(IsConst && !OtherConst)
        constexpr IteratorImpl(const IteratorImpl<OtherConst> &other) noexcept : node_(other.node_), pos_(other.pos_) {}

        [[nodiscard]] reference operator*() const noexcept {
            detail::debug_assert(node_ != nullptr && pos_ < node_->count);
            if constexpr (IsConst) {
                return BTree::slot_ref_const(node_, pos_);
            } else {
                return BTree::slot_ref(const_cast<Node *>(node_), pos_);
            }
        }

        [[nodiscard]] pointer operator->() const noexcept { return loia::addressof(operator*()); }

        IteratorImpl &operator++() noexcept {
            detail::debug_assert(node_ != nullptr);
            if (!node_->is_leaf) {
                Node *cur = BTree::child_const(node_, static_cast<u16>(pos_ + 1));
                while (!cur->is_leaf) {
                    cur = BTree::child_const(cur, 0);
                }
                node_ = cur;
                pos_ = 0;
                return *this;
            }
            ++pos_;
            if (pos_ < node_->count) {
                return *this;
            }
            const Node *cur = node_;
            while (cur->parent != nullptr) {
                const u16 idx = cur->pos_in_parent;
                const Node *p = cur->parent;
                if (idx < p->count) {
                    node_ = p;
                    pos_ = idx;
                    return *this;
                }
                cur = p;
            }
            // Walked past rightmost element: (rightmost_, rightmost_->count) == end().
            return *this;
        }

        IteratorImpl operator++(int) noexcept {
            IteratorImpl tmp(*this);
            ++(*this);
            return tmp;
        }

        IteratorImpl &operator--() noexcept {
            detail::debug_assert(node_ != nullptr);
            if (!node_->is_leaf) {
                Node *cur = BTree::child_const(node_, pos_);
                while (!cur->is_leaf) {
                    cur = BTree::child_const(cur, cur->count);
                }
                node_ = cur;
                pos_ = static_cast<u16>(cur->count - 1);
                return *this;
            }
            if (pos_ > 0) {
                --pos_;
                return *this;
            }
            const Node *cur = node_;
            while (cur->parent != nullptr) {
                const u16 idx = cur->pos_in_parent;
                const Node *p = cur->parent;
                if (idx > 0) {
                    node_ = p;
                    pos_ = static_cast<u16>(idx - 1);
                    return *this;
                }
                cur = p;
            }
            detail::debug_assert(false);
            return *this;
        }

        IteratorImpl operator--(int) noexcept {
            IteratorImpl tmp(*this);
            --(*this);
            return tmp;
        }

        [[nodiscard]] friend constexpr bool operator==(const IteratorImpl &a, const IteratorImpl &b) noexcept {
            return a.node_ == b.node_ && a.pos_ == b.pos_;
        }

        [[nodiscard]] friend constexpr bool operator!=(const IteratorImpl &a, const IteratorImpl &b) noexcept { return !(a == b); }

    private:
        using NodePtr = conditional_t<IsConst, const Node *, Node *>;

        constexpr IteratorImpl(const Node *node, u16 pos) noexcept : node_(node), pos_(pos) {}

        const Node *node_ = nullptr;
        u16 pos_ = 0;
    };

    using iterator = IteratorImpl<!is_map>;
    using const_iterator = IteratorImpl<true>;
    using reverse_iterator = ReverseIterator<iterator>;
    using const_reverse_iterator = ReverseIterator<const_iterator>;

    constexpr BTree() noexcept(is_nothrow_default_constructible_v<key_compare>)
        requires(is_default_constructible_v<key_compare>)
    = default;

    constexpr explicit BTree(const key_compare &comp) noexcept(is_nothrow_copy_constructible_v<key_compare>) : comp_(comp) {}

    BTree(const BTree &other)
        requires(is_copy_constructible_v<value_type> && is_copy_constructible_v<key_compare>)
        : comp_(other.comp_) {
        if (other.root_ != nullptr) {
            root_ = clone_subtree(other.root_, nullptr);
            leftmost_ = leftmost_of(root_);
            rightmost_ = rightmost_of(root_);
            size_ = other.size_;
        }
    }

    BTree &operator=(const BTree &other)
        requires(is_copy_constructible_v<value_type> && is_copy_constructible_v<key_compare>)
    {
        if (this == loia::addressof(other)) return *this;
        BTree tmp(other);
        swap(tmp);
        return *this;
    }

    BTree(BTree &&other) noexcept : comp_(loia::move(other.comp_)) {
        root_ = loia::exchange(other.root_, nullptr);
        leftmost_ = loia::exchange(other.leftmost_, nullptr);
        rightmost_ = loia::exchange(other.rightmost_, nullptr);
        size_ = loia::exchange(other.size_, 0);
    }

    BTree &operator=(BTree &&other) noexcept {
        if (this == loia::addressof(other)) return *this;
        // Detach incoming storage before clearing *this in case other is nested inside *this.
        key_compare new_comp = loia::move(other.comp_);
        Node *new_root = loia::exchange(other.root_, nullptr);
        Node *new_left = loia::exchange(other.leftmost_, nullptr);
        Node *new_right = loia::exchange(other.rightmost_, nullptr);
        const usize new_size = loia::exchange(other.size_, 0);
        clear();
        root_ = new_root;
        leftmost_ = new_left;
        rightmost_ = new_right;
        size_ = new_size;
        comp_ = loia::move(new_comp);
        return *this;
    }

    ~BTree() noexcept { clear(); }

    [[nodiscard]] iterator begin() noexcept { return iterator(leftmost_, 0); }

    [[nodiscard]] const_iterator begin() const noexcept { return const_iterator(leftmost_, 0); }

    [[nodiscard]] iterator end() noexcept { return iterator(rightmost_, rightmost_ ? rightmost_->count : u16{0}); }

    [[nodiscard]] const_iterator end() const noexcept { return const_iterator(rightmost_, rightmost_ ? rightmost_->count : u16{0}); }

    [[nodiscard]] const_iterator cbegin() const noexcept { return begin(); }

    [[nodiscard]] const_iterator cend() const noexcept { return end(); }

    [[nodiscard]] reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }

    [[nodiscard]] const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }

    [[nodiscard]] reverse_iterator rend() noexcept { return reverse_iterator(begin()); }

    [[nodiscard]] const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }

    [[nodiscard]] const_reverse_iterator crbegin() const noexcept { return rbegin(); }

    [[nodiscard]] const_reverse_iterator crend() const noexcept { return rend(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] static constexpr usize max_size() noexcept { return static_cast<usize>(-1) / sizeof(value_type); }

    [[nodiscard]] constexpr const key_compare &comp() const noexcept { return comp_; }

    void clear() noexcept {
        if (root_ != nullptr) {
            destroy_subtree(root_);
            root_ = nullptr;
            leftmost_ = nullptr;
            rightmost_ = nullptr;
            size_ = 0;
        }
    }

    void swap(BTree &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(comp_, other.comp_))) {
        detail::adl_swap_impl::adl_swap(comp_, other.comp_);
        loia::swap(root_, other.root_);
        loia::swap(leftmost_, other.leftmost_);
        loia::swap(rightmost_, other.rightmost_);
        loia::swap(size_, other.size_);
    }

    template <class Key>
    [[nodiscard]] iterator lower_bound_mut(const Key &k) noexcept {
        auto [node, pos] = lower_bound_raw(k);
        return iterator(node, pos);
    }

    template <class Key>
    [[nodiscard]] const_iterator lower_bound_const(const Key &k) const noexcept {
        auto [node, pos] = lower_bound_raw(k);
        return const_iterator(node, pos);
    }

    template <class Key>
    [[nodiscard]] iterator upper_bound_mut(const Key &k) noexcept {
        auto [node, pos] = upper_bound_raw(k);
        return iterator(node, pos);
    }

    template <class Key>
    [[nodiscard]] const_iterator upper_bound_const(const Key &k) const noexcept {
        auto [node, pos] = upper_bound_raw(k);
        return const_iterator(node, pos);
    }

    template <class Key>
    [[nodiscard]] iterator find_mut(const Key &k) noexcept {
        auto [node, pos] = find_raw(k);
        return iterator(node, pos);
    }

    template <class Key>
    [[nodiscard]] const_iterator find_const(const Key &k) const noexcept {
        auto [node, pos] = find_raw(k);
        return const_iterator(node, pos);
    }

    template <class Key>
    [[nodiscard]] bool contains_key(const Key &k) const noexcept {
        return find_const(k) != end();
    }

    template <class Key>
    [[nodiscard]] usize count_key(const Key &k) const noexcept {
        if constexpr (!is_multi) {
            return contains_key(k) ? 1 : 0;
        } else {
            auto [first, last] = equal_range_const(k);
            usize n = 0;
            for (; first != last; ++first) {
                ++n;
            }
            return n;
        }
    }

    template <class Key>
    [[nodiscard]] Pair<iterator, iterator> equal_range_mut(const Key &k) noexcept {
        if constexpr (!is_multi) {
            iterator it = lower_bound_mut(k);
            if (it != end() && !less_keys(k, Params::key_of(*it))) {
                iterator next = it;
                ++next;
                return Pair<iterator, iterator>{it, next};
            }
            return Pair<iterator, iterator>{it, it};
        } else {
            return Pair<iterator, iterator>{lower_bound_mut(k), upper_bound_mut(k)};
        }
    }

    template <class Key>
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range_const(const Key &k) const noexcept {
        if constexpr (!is_multi) {
            const_iterator it = lower_bound_const(k);
            if (it != end() && !less_keys(k, Params::key_of(*it))) {
                const_iterator next = it;
                ++next;
                return Pair<const_iterator, const_iterator>{it, next};
            }
            return Pair<const_iterator, const_iterator>{it, it};
        } else {
            return Pair<const_iterator, const_iterator>{lower_bound_const(k), upper_bound_const(k)};
        }
    }

    Pair<iterator, bool> insert_unique(value_type &&val) noexcept {
        const key_type &k = Params::key_of(val);
        if (root_ == nullptr) {
            return Pair<iterator, bool>{insert_into_empty(loia::move(val)), true};
        }
        Node *cur = root_;
        for (;;) {
            const u16 idx = node_lower_bound(cur, k);
            if (idx < cur->count && !less_keys(k, Params::key_of(slot_ref_const(cur, idx)))) {
                return Pair<iterator, bool>{iterator(cur, idx), false};
            }
            if (cur->is_leaf) {
                return Pair<iterator, bool>{insert_at_leaf(cur, idx, loia::move(val)), true};
            }
            cur = child_mut(cur, idx);
        }
    }

    iterator insert_multi(value_type &&val) noexcept {
        const key_type &k = Params::key_of(val);
        if (root_ == nullptr) {
            return insert_into_empty(loia::move(val));
        }
        Node *cur = root_;
        for (;;) {
            const u16 idx = node_upper_bound(cur, k);
            if (cur->is_leaf) {
                return insert_at_leaf(cur, idx, loia::move(val));
            }
            cur = child_mut(cur, idx);
        }
    }

    iterator insert_hint_unique(const_iterator hint, value_type &&val) noexcept {
        if (root_ == nullptr) {
            return insert_into_empty(loia::move(val));
        }
        const key_type &k = Params::key_of(val);
        const const_iterator end_it = end();
        if (hint != end_it) {
            const key_type &hint_k = Params::key_of(*hint);
            if (less_keys(k, hint_k)) {
                if (hint == begin()) {
                    return insert_at_leaf(leftmost_, 0, loia::move(val));
                }
                const_iterator prev = hint;
                --prev;
                const key_type &prev_k = Params::key_of(*prev);
                if (less_keys(prev_k, k)) {
                    if (hint.node_->is_leaf) {
                        return insert_at_leaf(const_cast<Node *>(hint.node_), hint.pos_, loia::move(val));
                    }
                    return insert_at_leaf(const_cast<Node *>(prev.node_), prev.node_->count, loia::move(val));
                }
                if (!less_keys(k, prev_k)) {
                    return iterator(const_cast<Node *>(prev.node_), prev.pos_);
                }
            } else if (!less_keys(hint_k, k)) {
                return iterator(const_cast<Node *>(hint.node_), hint.pos_);
            }
        } else {
            const key_type &max_k = Params::key_of(slot_ref_const(rightmost_, static_cast<u16>(rightmost_->count - 1)));
            if (less_keys(max_k, k)) {
                return insert_at_leaf(rightmost_, rightmost_->count, loia::move(val));
            }
            if (!less_keys(k, max_k)) {
                return iterator(rightmost_, static_cast<u16>(rightmost_->count - 1));
            }
        }
        return insert_unique(loia::move(val)).first;
    }

    iterator insert_hint_multi(const_iterator hint, value_type &&val) noexcept {
        if (root_ == nullptr) {
            return insert_into_empty(loia::move(val));
        }
        const key_type &k = Params::key_of(val);
        const const_iterator end_it = end();
        const bool before_hint = (hint == end_it) || !less_keys(Params::key_of(*hint), k);
        if (before_hint) {
            if (hint == begin()) {
                return insert_at_leaf(leftmost_, 0, loia::move(val));
            }
            const_iterator prev = hint;
            --prev;
            if (!less_keys(k, Params::key_of(*prev))) {
                if (hint.node_->is_leaf) {
                    return insert_at_leaf(const_cast<Node *>(hint.node_), hint.pos_, loia::move(val));
                }
                return insert_at_leaf(const_cast<Node *>(prev.node_), prev.node_->count, loia::move(val));
            }
        }
        return insert_multi(loia::move(val));
    }

    template <class KeyArg, class MakeValueFn>
    Pair<iterator, bool> try_emplace_unique(const KeyArg &k, MakeValueFn &&make_value) {
        if (root_ == nullptr) {
            value_type staged = make_value();
            return Pair<iterator, bool>{insert_into_empty(loia::move(staged)), true};
        }
        Node *cur = root_;
        for (;;) {
            const u16 idx = node_lower_bound(cur, k);
            if (idx < cur->count && !less_keys(k, Params::key_of(slot_ref_const(cur, idx)))) {
                return Pair<iterator, bool>{iterator(cur, idx), false};
            }
            if (cur->is_leaf) {
                value_type staged = make_value();
                return Pair<iterator, bool>{insert_at_leaf(cur, idx, loia::move(staged)), true};
            }
            cur = child_mut(cur, idx);
        }
    }

    template <class KeyArg, class MakeValueFn>
    iterator try_emplace_hint_unique(const_iterator hint, const KeyArg &k, MakeValueFn &&make_value) {
        if (root_ == nullptr) {
            value_type staged = make_value();
            return insert_into_empty(loia::move(staged));
        }
        const const_iterator end_it = end();
        if (hint != end_it) {
            const key_type &hint_k = Params::key_of(*hint);
            if (less_keys(k, hint_k)) {
                if (hint == begin()) {
                    value_type staged = make_value();
                    return insert_at_leaf(leftmost_, 0, loia::move(staged));
                }
                const_iterator prev = hint;
                --prev;
                const key_type &prev_k = Params::key_of(*prev);
                if (less_keys(prev_k, k)) {
                    value_type staged = make_value();
                    if (hint.node_->is_leaf) {
                        return insert_at_leaf(const_cast<Node *>(hint.node_), hint.pos_, loia::move(staged));
                    }
                    return insert_at_leaf(const_cast<Node *>(prev.node_), prev.node_->count, loia::move(staged));
                }
                if (!less_keys(k, prev_k)) {
                    return iterator(const_cast<Node *>(prev.node_), prev.pos_);
                }
            } else if (!less_keys(hint_k, k)) {
                return iterator(const_cast<Node *>(hint.node_), hint.pos_);
            }
        } else {
            const key_type &max_k = Params::key_of(slot_ref_const(rightmost_, static_cast<u16>(rightmost_->count - 1)));
            if (less_keys(max_k, k)) {
                value_type staged = make_value();
                return insert_at_leaf(rightmost_, rightmost_->count, loia::move(staged));
            }
            if (!less_keys(k, max_k)) {
                return iterator(rightmost_, static_cast<u16>(rightmost_->count - 1));
            }
        }
        return try_emplace_unique(k, loia::forward<MakeValueFn>(make_value)).first;
    }

    iterator erase_pos(const_iterator it) noexcept {
        detail::debug_assert(it.node_ != nullptr && it.pos_ < it.node_->count);
        Node *node = const_cast<Node *>(it.node_);
        const u16 pos = it.pos_;

        Node *leaf = nullptr;
        Node *c_node = nullptr;
        u16 c_pos = 0;

        if (node->is_leaf) {
            const_iterator next_it = it;
            ++next_it;
            if (next_it != end()) {
                c_node = const_cast<Node *>(next_it.node_);
                c_pos = next_it.pos_;
            }
            destroy_slot(node, pos);
            const u16 tail = static_cast<u16>(node->count - pos - 1);
            if (tail > 0) {
                relocate_slots_forward(node, static_cast<u16>(pos + 1), tail, node, pos);
            }
            --node->count;
            --size_;
            if (c_node == node) {
                --c_pos;
            }
            leaf = node;
        } else {
            Node *succ = child_mut(node, static_cast<u16>(pos + 1));
            while (!succ->is_leaf) {
                succ = child_mut(succ, 0);
            }
            destroy_slot(node, pos);
            relocate_slot(succ, 0, node, pos);
            const u16 tail = static_cast<u16>(succ->count - 1);
            if (tail > 0) {
                relocate_slots_forward(succ, 1, tail, succ, 0);
            }
            --succ->count;
            --size_;
            // The immediate successor now sits at (node, pos).
            c_node = node;
            c_pos = pos;
            leaf = succ;
        }

        if (leaf == root_) {
            if (leaf->count == 0) {
                free_node(leaf);
                root_ = nullptr;
                leftmost_ = nullptr;
                rightmost_ = nullptr;
                return end();
            }
            return c_node != nullptr ? iterator(c_node, c_pos) : end();
        }

        if (leaf->count < kMinSlots) {
            rebalance_after_erase(leaf, c_node, c_pos);
        }
        return c_node != nullptr ? iterator(c_node, c_pos) : end();
    }

    iterator erase_range(const_iterator first, const_iterator last) noexcept {
        if (first == last) {
            return iterator(const_cast<Node *>(first.node_), first.pos_);
        }
        if (first == cbegin() && last == cend()) {
            clear();
            return end();
        }
        usize count = 0;
        for (const_iterator cur = first; cur != last; ++cur) {
            ++count;
        }
        iterator it(const_cast<Node *>(first.node_), first.pos_);
        for (usize i = 0; i < count; ++i) {
            it = erase_pos(it);
        }
        return it;
    }

    template <class Key>
    usize erase_key(const Key &k) noexcept {
        if constexpr (!is_multi) {
            iterator it = find_mut(k);
            if (it == end()) return 0;
            loia::ignore = erase_pos(it);
            return 1;
        } else {
            auto [first, last] = equal_range_mut(k);
            usize count = 0;
            for (iterator cur = first; cur != last; ++cur) {
                ++count;
            }
            iterator it = first;
            for (usize i = 0; i < count; ++i) {
                it = erase_pos(it);
            }
            return count;
        }
    }

    template <class Pred>
    usize erase_if_pred(Pred &&pred) {
        usize removed = 0;
        iterator it = begin();
        while (it != end()) {
            if (static_cast<bool>(pred(*it))) {
                it = erase_pos(it);
                ++removed;
            } else {
                ++it;
            }
        }
        return removed;
    }

    void merge_unique(BTree &source) noexcept {
        if (this == loia::addressof(source)) return;
        const_iterator it = source.begin();
        while (it != source.end()) {
            const key_type &k = Params::key_of(*it);
            if (root_ == nullptr) {
                value_type &src_val = slot_ref(const_cast<Node *>(it.node_), it.pos_);
                loia::ignore = insert_into_empty(loia::move(src_val));
                it = source.erase_pos(it);
                continue;
            }
            Node *cur = root_;
            u16 idx = 0;
            bool exists = false;
            for (;;) {
                idx = node_lower_bound(cur, k);
                if (idx < cur->count && !less_keys(k, Params::key_of(slot_ref_const(cur, idx)))) {
                    exists = true;
                    break;
                }
                if (cur->is_leaf) break;
                cur = child_mut(cur, idx);
            }
            if (exists) {
                ++it;
            } else {
                value_type &src_val = slot_ref(const_cast<Node *>(it.node_), it.pos_);
                loia::ignore = insert_at_leaf(cur, idx, loia::move(src_val));
                it = source.erase_pos(it);
            }
        }
    }

    void merge_multi(BTree &source) noexcept {
        if (this == loia::addressof(source)) return;
        const_iterator it = source.begin();
        while (it != source.end()) {
            const key_type &k = Params::key_of(*it);
            if (root_ == nullptr) {
                value_type &src_val = slot_ref(const_cast<Node *>(it.node_), it.pos_);
                loia::ignore = insert_into_empty(loia::move(src_val));
                it = source.erase_pos(it);
                continue;
            }
            Node *cur = root_;
            u16 idx = 0;
            for (;;) {
                idx = node_upper_bound(cur, k);
                if (cur->is_leaf) break;
                cur = child_mut(cur, idx);
            }
            value_type &src_val = slot_ref(const_cast<Node *>(it.node_), it.pos_);
            loia::ignore = insert_at_leaf(cur, idx, loia::move(src_val));
            it = source.erase_pos(it);
        }
    }

    [[nodiscard]] bool equals(const BTree &other) const noexcept {
        if (size_ != other.size_) return false;
        const_iterator a = begin();
        const_iterator b = other.begin();
        const const_iterator a_end = end();
        for (; a != a_end; ++a, ++b) {
            if (!static_cast<bool>(*a == *b)) return false;
        }
        return true;
    }

    [[nodiscard]] bool less_than(const BTree &other) const noexcept {
        const_iterator a = begin();
        const_iterator b = other.begin();
        const const_iterator a_end = end();
        const const_iterator b_end = other.end();
        for (; a != a_end && b != b_end; ++a, ++b) {
            if (static_cast<bool>(*a < *b)) return true;
            if (static_cast<bool>(*b < *a)) return false;
        }
        return a == a_end && b != b_end;
    }

private:
    template <class A, class B>
    [[nodiscard]] bool less_keys(const A &a, const B &b) const noexcept {
        return static_cast<bool>(comp_(a, b));
    }

    static void *slot_raw(Node *n, u16 i) noexcept {
        return static_cast<void *>(static_cast<LeafNode *>(n)->storage + static_cast<usize>(i) * sizeof(value_type));
    }

    static const void *slot_raw_const(const Node *n, u16 i) noexcept {
        return static_cast<const void *>(static_cast<const LeafNode *>(n)->storage + static_cast<usize>(i) * sizeof(value_type));
    }

    template <class... Args>
    static value_type *construct_slot(Node *n, u16 i, Args &&...args) noexcept(is_nothrow_constructible_v<value_type, Args...>) {
        return ::new (slot_raw(n, i), detail::PlacementTag{}) value_type(loia::forward<Args>(args)...);
    }

    static value_type *slot_ptr(Node *n, u16 i) noexcept {
        return __builtin_launder(
            reinterpret_cast<value_type *>(static_cast<LeafNode *>(n)->storage + static_cast<usize>(i) * sizeof(value_type)));
    }

    static const value_type *slot_ptr_const(const Node *n, u16 i) noexcept {
        return __builtin_launder(
            reinterpret_cast<const value_type *>(static_cast<const LeafNode *>(n)->storage + static_cast<usize>(i) * sizeof(value_type)));
    }

    static value_type &slot_ref(Node *n, u16 i) noexcept { return *slot_ptr(n, i); }

    static const value_type &slot_ref_const(const Node *n, u16 i) noexcept { return *slot_ptr_const(n, i); }

    static void destroy_slot(Node *n, u16 i) noexcept { loia::destroy_at(slot_ptr(n, i)); }

    static void destroy_slots(Node *n, u16 from, u16 count) noexcept {
        if constexpr (!is_trivially_destructible_v<value_type>) {
            for (u16 k = 0; k < count; ++k) {
                destroy_slot(n, static_cast<u16>(from + k));
            }
        }
    }

    static void relocate_slot(Node *src, u16 src_i, Node *dst,
                              u16 dst_i) noexcept(TriviallyRelocatable<value_type> || is_nothrow_move_constructible_v<value_type>) {
        if (src == dst && src_i == dst_i) return;
        if constexpr (TriviallyRelocatable<value_type>) {
            __builtin_memmove(slot_raw(dst, dst_i), slot_raw_const(src, src_i), sizeof(value_type));
        } else {
            construct_slot(dst, dst_i, loia::move(slot_ref(src, src_i)));
            destroy_slot(src, src_i);
        }
    }

    static void relocate_slots_forward(Node *src, u16 src_from, u16 count, Node *dst, u16 dst_from) noexcept {
        if (count == 0) return;
        if (src == dst && src_from == dst_from) return;
        if constexpr (TriviallyRelocatable<value_type>) {
            __builtin_memmove(slot_raw(dst, dst_from), slot_raw_const(src, src_from), static_cast<usize>(count) * sizeof(value_type));
        } else {
            for (u16 k = 0; k < count; ++k) {
                construct_slot(dst, static_cast<u16>(dst_from + k), loia::move(slot_ref(src, static_cast<u16>(src_from + k))));
                destroy_slot(src, static_cast<u16>(src_from + k));
            }
        }
    }

    static void relocate_slots_backward(Node *src, u16 src_from, u16 count, Node *dst, u16 dst_from) noexcept {
        if (count == 0) return;
        if (src == dst && src_from == dst_from) return;
        if constexpr (TriviallyRelocatable<value_type>) {
            __builtin_memmove(slot_raw(dst, dst_from), slot_raw_const(src, src_from), static_cast<usize>(count) * sizeof(value_type));
        } else {
            for (u16 k = count; k > 0; --k) {
                const u16 off = static_cast<u16>(k - 1);
                construct_slot(dst, static_cast<u16>(dst_from + off), loia::move(slot_ref(src, static_cast<u16>(src_from + off))));
                destroy_slot(src, static_cast<u16>(src_from + off));
            }
        }
    }

    static Node **children_mut(Node *n) noexcept {
        detail::debug_assert(!n->is_leaf);
        return static_cast<InternalNode *>(n)->children;
    }

    static Node *child_mut(Node *n, u16 i) noexcept { return children_mut(n)[i]; }

    static Node *child_const(const Node *n, u16 i) noexcept {
        detail::debug_assert(!n->is_leaf);
        return static_cast<const InternalNode *>(n)->children[i];
    }

    static void set_child(Node *parent, u16 idx, Node *ch) noexcept {
        children_mut(parent)[idx] = ch;
        ch->parent = parent;
        ch->pos_in_parent = idx;
    }

    static Node *alloc_leaf() noexcept {
        void *mem = loia::alloc_bytes(sizeof(LeafNode), alignof(LeafNode));
        if (!mem) loia::oom_abort();
        LeafNode *n = loia::construct_at(static_cast<LeafNode *>(mem));
        n->is_leaf = true;
        return n;
    }

    static Node *alloc_internal() noexcept {
        void *mem = loia::alloc_bytes(sizeof(InternalNode), alignof(InternalNode));
        if (!mem) loia::oom_abort();
        InternalNode *n = loia::construct_at(static_cast<InternalNode *>(mem));
        n->is_leaf = false;
        return n;
    }

    static void free_node(Node *n) noexcept {
        if (n->is_leaf) {
            LeafNode *leaf = static_cast<LeafNode *>(n);
            loia::destroy_at(leaf);
            loia::free_bytes(leaf, sizeof(LeafNode), alignof(LeafNode));
        } else {
            InternalNode *internal = static_cast<InternalNode *>(n);
            loia::destroy_at(internal);
            loia::free_bytes(internal, sizeof(InternalNode), alignof(InternalNode));
        }
    }

    static void destroy_subtree(Node *n) noexcept {
        if (!n->is_leaf) {
            for (u16 i = 0; i <= n->count; ++i) {
                destroy_subtree(child_mut(n, i));
            }
        }
        destroy_slots(n, 0, n->count);
        free_node(n);
    }

    static usize recount_subtree(const Node *n) noexcept {
        if (n == nullptr) return 0;
        usize total = n->count;
        if (!n->is_leaf) {
            for (u16 i = 0; i <= n->count; ++i) {
                total += recount_subtree(child_const(n, i));
            }
        }
        return total;
    }

    static Node *clone_subtree(const Node *src, Node *parent) {
        Node *dst = src->is_leaf ? alloc_leaf() : alloc_internal();
        dst->parent = parent;
        dst->pos_in_parent = src->pos_in_parent;
        u16 copied_slots = 0;
        u16 copied_children = 0;
        auto guard = loia::make_defer([dst, &copied_slots, &copied_children]() noexcept {
            if (!dst->is_leaf) {
                for (u16 i = 0; i < copied_children; ++i) {
                    destroy_subtree(child_mut(dst, i));
                }
            }
            destroy_slots(dst, 0, copied_slots);
            free_node(dst);
        });
        for (; copied_slots < src->count; ++copied_slots) {
            construct_slot(dst, copied_slots, slot_ref_const(src, copied_slots));
        }
        dst->count = src->count;
        if (!src->is_leaf) {
            const u16 num_children = static_cast<u16>(src->count + 1);
            for (; copied_children < num_children; ++copied_children) {
                Node *ch = clone_subtree(child_const(src, copied_children), dst);
                set_child(dst, copied_children, ch);
            }
        }
        guard.dismiss();
        return dst;
    }

    static Node *leftmost_of(Node *n) noexcept {
        while (n != nullptr && !n->is_leaf) {
            n = child_mut(n, 0);
        }
        return n;
    }

    static Node *rightmost_of(Node *n) noexcept {
        while (n != nullptr && !n->is_leaf) {
            n = child_mut(n, n->count);
        }
        return n;
    }

    template <class Key>
    static constexpr bool kCheapLinearKey =
        (is_arithmetic_v<key_type> || is_pointer_v<key_type> || is_enum_v<key_type>) &&
        (is_arithmetic_v<remove_cvref_t<Key>> || is_pointer_v<remove_cvref_t<Key>> || is_enum_v<remove_cvref_t<Key>>) &&
        (SameAs<key_compare, KeyLess<key_type>> || SameAs<key_compare, Less>);

    template <class Key>
    [[nodiscard]] u16 node_lower_bound(const Node *n, const Key &k) const noexcept {
        const u16 count = n->count;
        if constexpr (kCheapLinearKey<Key>) {
            if (count <= 8) {
                u16 idx = 0;
                for (u16 i = 0; i < count; ++i) {
                    idx += static_cast<u16>(less_keys(Params::key_of(slot_ref_const(n, i)), k));
                }
                return idx;
            }
        }
        u16 lo = 0;
        u16 len = count;
        while (len > 0) {
            const u16 half = static_cast<u16>(len >> 1);
            const u16 mid = static_cast<u16>(lo + half);
            const bool go_right = less_keys(Params::key_of(slot_ref_const(n, mid)), k);
            lo = go_right ? static_cast<u16>(mid + 1) : lo;
            len = go_right ? static_cast<u16>(len - half - 1) : half;
        }
        return lo;
    }

    template <class Key>
    [[nodiscard]] u16 node_upper_bound(const Node *n, const Key &k) const noexcept {
        const u16 count = n->count;
        if constexpr (kCheapLinearKey<Key>) {
            if (count <= 8) {
                u16 idx = 0;
                for (u16 i = 0; i < count; ++i) {
                    idx += static_cast<u16>(!less_keys(k, Params::key_of(slot_ref_const(n, i))));
                }
                return idx;
            }
        }
        u16 lo = 0;
        u16 len = count;
        while (len > 0) {
            const u16 half = static_cast<u16>(len >> 1);
            const u16 mid = static_cast<u16>(lo + half);
            const bool go_right = !less_keys(k, Params::key_of(slot_ref_const(n, mid)));
            lo = go_right ? static_cast<u16>(mid + 1) : lo;
            len = go_right ? static_cast<u16>(len - half - 1) : half;
        }
        return lo;
    }

    template <class Key>
    [[nodiscard]] Pair<Node *, u16> lower_bound_raw(const Key &k) const noexcept {
        Node *cur = root_;
        Node *best_node = rightmost_;
        u16 best_pos = rightmost_ ? rightmost_->count : u16{0};
        while (cur != nullptr) {
            const u16 idx = node_lower_bound(cur, k);
            if (idx < cur->count) {
                best_node = cur;
                best_pos = idx;
                if constexpr (!is_multi) {
                    if (!less_keys(k, Params::key_of(slot_ref_const(cur, idx)))) {
                        return Pair<Node *, u16>{cur, idx};
                    }
                }
            }
            if (cur->is_leaf) break;
            cur = child_const(cur, idx);
        }
        return Pair<Node *, u16>{best_node, best_pos};
    }

    template <class Key>
    [[nodiscard]] Pair<Node *, u16> upper_bound_raw(const Key &k) const noexcept {
        Node *cur = root_;
        Node *best_node = rightmost_;
        u16 best_pos = rightmost_ ? rightmost_->count : u16{0};
        while (cur != nullptr) {
            const u16 idx = node_upper_bound(cur, k);
            if (idx < cur->count) {
                best_node = cur;
                best_pos = idx;
            }
            if (cur->is_leaf) break;
            cur = child_const(cur, idx);
        }
        return Pair<Node *, u16>{best_node, best_pos};
    }

    template <class Key>
    [[nodiscard]] Pair<Node *, u16> find_raw(const Key &k) const noexcept {
        if constexpr (!is_multi) {
            Node *cur = root_;
            while (cur != nullptr) {
                const u16 idx = node_lower_bound(cur, k);
                if (idx < cur->count && !less_keys(k, Params::key_of(slot_ref_const(cur, idx)))) {
                    return Pair<Node *, u16>{cur, idx};
                }
                if (cur->is_leaf) break;
                cur = child_const(cur, idx);
            }
            return Pair<Node *, u16>{rightmost_, rightmost_ ? rightmost_->count : u16{0}};
        } else {
            auto [node, pos] = lower_bound_raw(k);
            if (node != nullptr && pos < node->count && !less_keys(k, Params::key_of(slot_ref_const(node, pos)))) {
                return Pair<Node *, u16>{node, pos};
            }
            return Pair<Node *, u16>{rightmost_, rightmost_ ? rightmost_->count : u16{0}};
        }
    }

    iterator insert_into_empty(value_type &&val) noexcept {
        Node *leaf = alloc_leaf();
        construct_slot(leaf, 0, loia::move(val));
        leaf->count = 1;
        root_ = leaf;
        leftmost_ = leaf;
        rightmost_ = leaf;
        size_ = 1;
        return iterator(leaf, 0);
    }

    void insert_slot_nonfull_leaf(Node *leaf, u16 pos, value_type &&val) noexcept {
        detail::debug_assert(leaf->is_leaf && leaf->count < kMaxSlots && pos <= leaf->count);
        const u16 old_count = leaf->count;
        const u16 tail = static_cast<u16>(old_count - pos);
        if (tail > 0) {
            relocate_slots_backward(leaf, pos, tail, leaf, static_cast<u16>(pos + 1));
        }
        construct_slot(leaf, pos, loia::move(val));
        leaf->count = static_cast<u16>(old_count + 1);
    }

    void insert_slot_nonfull_internal(Node *node, u16 pos, value_type &&sep, Node *right_child) noexcept {
        detail::debug_assert(!node->is_leaf && node->count < kMaxSlots && pos <= node->count);
        const u16 old_count = node->count;
        const u16 tail = static_cast<u16>(old_count - pos);
        if (tail > 0) {
            relocate_slots_backward(node, pos, tail, node, static_cast<u16>(pos + 1));
        }
        construct_slot(node, pos, loia::move(sep));
        Node **ch = children_mut(node);
        for (u16 i = old_count; i > pos; --i) {
            set_child(node, static_cast<u16>(i + 1), ch[i]);
        }
        set_child(node, static_cast<u16>(pos + 1), right_child);
        node->count = static_cast<u16>(old_count + 1);
    }

    iterator insert_at_leaf(Node *leaf, u16 pos, value_type &&val) noexcept {
        detail::debug_assert(leaf->is_leaf && pos <= leaf->count);
        if (leaf->count < kMaxSlots) {
            insert_slot_nonfull_leaf(leaf, pos, loia::move(val));
            ++size_;
            return iterator(leaf, pos);
        }
        // Split full leaf: left keeps [0..kMinSlots), median = [kMinSlots], right gets [kMinSlots+1..kMaxSlots).
        Node *right = alloc_leaf();
        constexpr u16 kMid = static_cast<u16>(kMinSlots);

        Optional<value_type> median(in_place, loia::move(slot_ref(leaf, kMid)));
        destroy_slot(leaf, kMid);
        relocate_slots_forward(leaf, static_cast<u16>(kMid + 1), kMid, right, 0);
        leaf->count = kMid;
        right->count = kMid;

        Node *target_leaf = nullptr;
        u16 target_pos = 0;
        if (pos <= kMid) {
            target_leaf = leaf;
            target_pos = pos;
        } else {
            target_leaf = right;
            target_pos = static_cast<u16>(pos - (kMid + 1));
        }
        insert_slot_nonfull_leaf(target_leaf, target_pos, loia::move(val));

        // Ancestor splits never move slots inside leaf or right, so (target_leaf, target_pos) remains valid.
        insert_into_parent(leaf, median, right);
        if (rightmost_ == leaf) {
            rightmost_ = right;
        }
        ++size_;
        return iterator(target_leaf, target_pos);
    }

    void insert_into_parent(Node *left, Optional<value_type> &sep, Node *right) noexcept {
        for (;;) {
            Node *parent = left->parent;
            if (parent == nullptr) {
                Node *new_root = alloc_internal();
                construct_slot(new_root, 0, loia::move(*sep));
                new_root->count = 1;
                set_child(new_root, 0, left);
                set_child(new_root, 1, right);
                root_ = new_root;
                return;
            }
            const u16 ins_idx = left->pos_in_parent;
            if (parent->count < kMaxSlots) {
                insert_slot_nonfull_internal(parent, ins_idx, loia::move(*sep), right);
                return;
            }
            // Split full internal parent node.
            Node *new_right = alloc_internal();
            constexpr u16 kMid = static_cast<u16>(kMinSlots);

            Optional<value_type> parent_median(in_place, loia::move(slot_ref(parent, kMid)));
            destroy_slot(parent, kMid);
            relocate_slots_forward(parent, static_cast<u16>(kMid + 1), kMid, new_right, 0);
            for (u16 i = 0; i <= kMid; ++i) {
                set_child(new_right, i, child_mut(parent, static_cast<u16>(kMid + 1 + i)));
            }
            parent->count = kMid;
            new_right->count = kMid;

            if (ins_idx <= kMid) {
                insert_slot_nonfull_internal(parent, ins_idx, loia::move(*sep), right);
            } else {
                const u16 r_idx = static_cast<u16>(ins_idx - (kMid + 1));
                insert_slot_nonfull_internal(new_right, r_idx, loia::move(*sep), right);
            }

            // Destroy + move-construct sep so non-assignable value_type works across multi-level splits.
            sep.emplace(loia::move(*parent_median));
            left = parent;
            right = new_right;
        }
    }

    void borrow_from_left(Node *parent, u16 idx, Node *&c_node, u16 &c_pos) noexcept {
        Node *left = child_mut(parent, static_cast<u16>(idx - 1));
        Node *cur = child_mut(parent, idx);

        if (cur->count > 0) {
            relocate_slots_backward(cur, 0, cur->count, cur, 1);
        }
        relocate_slot(parent, static_cast<u16>(idx - 1), cur, 0);
        relocate_slot(left, static_cast<u16>(left->count - 1), parent, static_cast<u16>(idx - 1));

        if (c_node == cur) {
            ++c_pos;
        } else if (c_node == parent && c_pos == idx - 1) {
            c_node = cur;
            c_pos = 0;
        } else if (c_node == left && c_pos == left->count - 1) {
            c_node = parent;
            c_pos = static_cast<u16>(idx - 1);
        }

        if (!cur->is_leaf) {
            Node **cur_ch = children_mut(cur);
            for (u16 i = static_cast<u16>(cur->count + 1); i > 0; --i) {
                set_child(cur, i, cur_ch[i - 1]);
            }
            set_child(cur, 0, child_mut(left, left->count));
        }

        ++cur->count;
        --left->count;
    }

    void borrow_from_right(Node *parent, u16 idx, Node *&c_node, u16 &c_pos) noexcept {
        Node *cur = child_mut(parent, idx);
        Node *right = child_mut(parent, static_cast<u16>(idx + 1));

        relocate_slot(parent, idx, cur, cur->count);
        relocate_slot(right, 0, parent, idx);
        if (right->count > 1) {
            relocate_slots_forward(right, 1, static_cast<u16>(right->count - 1), right, 0);
        }

        if (c_node == parent && c_pos == idx) {
            c_node = cur;
            c_pos = cur->count;
        } else if (c_node == right) {
            if (c_pos == 0) {
                c_node = parent;
                c_pos = idx;
            } else {
                --c_pos;
            }
        }

        if (!cur->is_leaf) {
            set_child(cur, static_cast<u16>(cur->count + 1), child_mut(right, 0));
            Node **right_ch = children_mut(right);
            for (u16 i = 0; i < right->count; ++i) {
                set_child(right, i, right_ch[i + 1]);
            }
        }

        ++cur->count;
        --right->count;
    }

    void merge_children(Node *parent, u16 left_idx, Node *&c_node, u16 &c_pos) noexcept {
        Node *left = child_mut(parent, left_idx);
        Node *right = child_mut(parent, static_cast<u16>(left_idx + 1));
        const u16 old_left = left->count;
        const u16 right_cnt = right->count;

        relocate_slot(parent, left_idx, left, old_left);
        if (right_cnt > 0) {
            relocate_slots_forward(right, 0, right_cnt, left, static_cast<u16>(old_left + 1));
        }
        const u16 parent_tail = static_cast<u16>(parent->count - left_idx - 1);
        if (parent_tail > 0) {
            relocate_slots_forward(parent, static_cast<u16>(left_idx + 1), parent_tail, parent, left_idx);
        }

        if (c_node == parent) {
            if (c_pos == left_idx) {
                c_node = left;
                c_pos = old_left;
            } else if (c_pos > left_idx) {
                --c_pos;
            }
        } else if (c_node == right) {
            c_node = left;
            c_pos = static_cast<u16>(old_left + 1 + c_pos);
        }

        if (!left->is_leaf) {
            for (u16 i = 0; i <= right_cnt; ++i) {
                set_child(left, static_cast<u16>(old_left + 1 + i), child_mut(right, i));
            }
        }
        Node **parent_ch = children_mut(parent);
        for (u16 i = static_cast<u16>(left_idx + 1); i < parent->count; ++i) {
            set_child(parent, i, parent_ch[i + 1]);
        }

        left->count = static_cast<u16>(old_left + 1 + right_cnt);
        --parent->count;

        if (rightmost_ == right) {
            rightmost_ = left;
        }
        free_node(right);
    }

    void rebalance_after_erase(Node *cur, Node *&c_node, u16 &c_pos) noexcept {
        while (cur != root_ && cur->count < kMinSlots) {
            Node *parent = cur->parent;
            const u16 idx = cur->pos_in_parent;
            if (idx > 0 && child_mut(parent, static_cast<u16>(idx - 1))->count > kMinSlots) {
                borrow_from_left(parent, idx, c_node, c_pos);
                return;
            }
            if (idx < parent->count && child_mut(parent, static_cast<u16>(idx + 1))->count > kMinSlots) {
                borrow_from_right(parent, idx, c_node, c_pos);
                return;
            }
            if (idx > 0) {
                merge_children(parent, static_cast<u16>(idx - 1), c_node, c_pos);
            } else {
                merge_children(parent, idx, c_node, c_pos);
            }
            if (parent == root_) {
                if (parent->count == 0) {
                    Node *new_root = child_mut(parent, 0);
                    new_root->parent = nullptr;
                    new_root->pos_in_parent = 0;
                    free_node(parent);
                    root_ = new_root;
                }
                return;
            }
            cur = parent;
        }
    }

    Node *root_ = nullptr;
    Node *leftmost_ = nullptr;
    Node *rightmost_ = nullptr;
    usize size_ = 0;
    LOIA_NO_UNIQUE_ADDRESS key_compare comp_{};
};

} // namespace detail::btree_detail

template <class K, class V, class Compare = detail::btree_detail::DefaultLess<K>>
class BTreeMap {
    using Impl = detail::btree_detail::BTree<detail::btree_detail::MapParams<K, V, Compare, false>>;
    friend struct detail::BTreeDebugAccess;

public:
    using key_type = K;
    using mapped_type = V;
    using value_type = Pair<K, V>;
    using key_compare = Compare;
    using size_type = usize;
    using difference_type = isize;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = value_type *;
    using const_pointer = const value_type *;
    using iterator = typename Impl::iterator;
    using const_iterator = typename Impl::const_iterator;
    using reverse_iterator = typename Impl::reverse_iterator;
    using const_reverse_iterator = typename Impl::const_reverse_iterator;

    struct value_compare {
        Compare comp{};

        constexpr bool operator()(const value_type &a, const value_type &b) const noexcept {
            return static_cast<bool>(comp(a.first, b.first));
        }
    };

    constexpr BTreeMap() noexcept(is_nothrow_default_constructible_v<Compare>)
        requires(is_default_constructible_v<Compare>)
    = default;

    constexpr explicit BTreeMap(const Compare &comp) noexcept(is_nothrow_copy_constructible_v<Compare>) : tree_(comp) {}

    template <class InputIt>
        requires(detail::btree_detail::InputIterLike<InputIt>)
    BTreeMap(InputIt first, InputIt last, const Compare &comp = Compare()) : tree_(comp) {
        insert(first, last);
    }

    template <usize N>
        requires(is_copy_constructible_v<value_type>)
    BTreeMap(const value_type (&arr)[N], const Compare &comp = Compare()) : tree_(comp) {
        insert(arr, arr + N);
    }

    [[nodiscard]] static BTreeMap from_span(Span<const value_type> s, const Compare &comp = Compare())
        requires(is_copy_constructible_v<value_type>)
    {
        return BTreeMap(s.begin(), s.end(), comp);
    }

    BTreeMap(const BTreeMap &)
        requires(is_copy_constructible_v<value_type> && is_copy_constructible_v<Compare>)
    = default;
    BTreeMap &operator=(const BTreeMap &)
        requires(is_copy_constructible_v<value_type> && is_copy_constructible_v<Compare>)
    = default;
    BTreeMap(BTreeMap &&) noexcept = default;
    BTreeMap &operator=(BTreeMap &&) noexcept = default;
    ~BTreeMap() noexcept = default;

    [[nodiscard]] iterator begin() noexcept [[clang::lifetimebound]] { return tree_.begin(); }

    [[nodiscard]] const_iterator begin() const noexcept [[clang::lifetimebound]] { return tree_.begin(); }

    [[nodiscard]] iterator end() noexcept [[clang::lifetimebound]] { return tree_.end(); }

    [[nodiscard]] const_iterator end() const noexcept [[clang::lifetimebound]] { return tree_.end(); }

    [[nodiscard]] const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return tree_.cbegin(); }

    [[nodiscard]] const_iterator cend() const noexcept [[clang::lifetimebound]] { return tree_.cend(); }

    [[nodiscard]] reverse_iterator rbegin() noexcept [[clang::lifetimebound]] { return tree_.rbegin(); }

    [[nodiscard]] const_reverse_iterator rbegin() const noexcept [[clang::lifetimebound]] { return tree_.rbegin(); }

    [[nodiscard]] reverse_iterator rend() noexcept [[clang::lifetimebound]] { return tree_.rend(); }

    [[nodiscard]] const_reverse_iterator rend() const noexcept [[clang::lifetimebound]] { return tree_.rend(); }

    [[nodiscard]] const_reverse_iterator crbegin() const noexcept [[clang::lifetimebound]] { return tree_.crbegin(); }

    [[nodiscard]] const_reverse_iterator crend() const noexcept [[clang::lifetimebound]] { return tree_.crend(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return tree_.empty(); }

    [[nodiscard]] constexpr usize size() const noexcept { return tree_.size(); }

    [[nodiscard]] static constexpr usize max_size() noexcept { return Impl::max_size(); }

    void clear() noexcept { tree_.clear(); }

    [[nodiscard]] constexpr key_compare key_comp() const { return tree_.comp(); }

    [[nodiscard]] constexpr value_compare value_comp() const { return value_compare{tree_.comp()}; }

    [[nodiscard]] iterator lower_bound(const K &k) noexcept [[clang::lifetimebound]] { return tree_.lower_bound_mut(k); }

    [[nodiscard]] const_iterator lower_bound(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.lower_bound_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator lower_bound(const Key &k) noexcept [[clang::lifetimebound]] {
        return tree_.lower_bound_mut(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator lower_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.lower_bound_const(k);
    }

    [[nodiscard]] iterator upper_bound(const K &k) noexcept [[clang::lifetimebound]] { return tree_.upper_bound_mut(k); }

    [[nodiscard]] const_iterator upper_bound(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.upper_bound_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator upper_bound(const Key &k) noexcept [[clang::lifetimebound]] {
        return tree_.upper_bound_mut(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator upper_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.upper_bound_const(k);
    }

    [[nodiscard]] Pair<iterator, iterator> equal_range(const K &k) noexcept [[clang::lifetimebound]] { return tree_.equal_range_mut(k); }

    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const K &k) const noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_const(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<iterator, iterator> equal_range(const Key &k) noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_mut(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_const(k);
    }

    [[nodiscard]] iterator find(const K &k) noexcept [[clang::lifetimebound]] { return tree_.find_mut(k); }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.find_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator find(const Key &k) noexcept [[clang::lifetimebound]] {
        return tree_.find_mut(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator find(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.find_const(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return tree_.contains_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] bool contains(const Key &k) const noexcept {
        return tree_.contains_key(k);
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return tree_.count_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] usize count(const Key &k) const noexcept {
        return tree_.count_key(k);
    }

    [[nodiscard]] V &at(const K &k) noexcept [[clang::lifetimebound]] {
        iterator it = tree_.find_mut(k);
        if (it == end()) __builtin_trap();
        return it->second;
    }

    [[nodiscard]] const V &at(const K &k) const noexcept [[clang::lifetimebound]] {
        const_iterator it = tree_.find_const(k);
        if (it == end()) __builtin_trap();
        return it->second;
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] V &at(const Key &k) noexcept [[clang::lifetimebound]] {
        iterator it = tree_.find_mut(k);
        if (it == end()) __builtin_trap();
        return it->second;
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const V &at(const Key &k) const noexcept [[clang::lifetimebound]] {
        const_iterator it = tree_.find_const(k);
        if (it == end()) __builtin_trap();
        return it->second;
    }

    [[nodiscard]] Optional<V &> get(const K &k) noexcept [[clang::lifetimebound]] {
        iterator it = tree_.find_mut(k);
        if (it == end()) return nullopt;
        return it->second;
    }

    [[nodiscard]] Optional<const V &> get(const K &k) const noexcept [[clang::lifetimebound]] {
        const_iterator it = tree_.find_const(k);
        if (it == end()) return nullopt;
        return it->second;
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Optional<V &> get(const Key &k) noexcept [[clang::lifetimebound]] {
        iterator it = tree_.find_mut(k);
        if (it == end()) return nullopt;
        return it->second;
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Optional<const V &> get(const Key &k) const noexcept [[clang::lifetimebound]] {
        const_iterator it = tree_.find_const(k);
        if (it == end()) return nullopt;
        return it->second;
    }

    V &operator[](const K &k) [[clang::lifetimebound]] requires(is_copy_constructible_v<K> &&is_default_constructible_v<V>) {
        return try_emplace(k).first->second;
    }

    V &operator[](K &&k) [[clang::lifetimebound]] requires(is_move_constructible_v<K> &&is_default_constructible_v<V>) {
        return try_emplace(loia::move(k)).first->second;
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && is_constructible_v<K, Key &&> &&
                 is_default_constructible_v<V>)
    V &operator[](Key &&k) [[clang::lifetimebound]] {
        if constexpr (detail::btree_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return try_emplace(K(loia::forward<Key>(k))).first->second;
        } else {
            return try_emplace(loia::forward<Key>(k)).first->second;
        }
    }

    Pair<iterator, bool> insert(const value_type &val)
        requires(is_copy_constructible_v<value_type>)
    {
        value_type staged(val);
        return tree_.insert_unique(loia::move(staged));
    }

    Pair<iterator, bool> insert(value_type &&val) noexcept
        requires(is_move_constructible_v<value_type>)
    {
        value_type staged(loia::move(val));
        return tree_.insert_unique(loia::move(staged));
    }

    template <class P>
        requires(detail::btree_detail::PairLikeFor<P, K, V>)
    Pair<iterator, bool> insert(P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return tree_.insert_unique(loia::move(staged));
    }

    iterator insert(const_iterator hint, const value_type &val)
        requires(is_copy_constructible_v<value_type>)
    {
        value_type staged(val);
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    iterator insert(const_iterator hint, value_type &&val) noexcept
        requires(is_move_constructible_v<value_type>)
    {
        value_type staged(loia::move(val));
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    template <class P>
        requires(detail::btree_detail::PairLikeFor<P, K, V>)
    iterator insert(const_iterator hint, P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    template <class InputIt>
        requires(detail::btree_detail::InputIterLike<InputIt>)
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            auto &&elem = *first;
            value_type staged{K(loia::forward<decltype(elem)>(elem).first), V(loia::forward<decltype(elem)>(elem).second)};
            loia::ignore = tree_.insert_unique(loia::move(staged));
        }
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    Pair<iterator, bool> emplace(KArg &&k, VArg &&v) {
        value_type staged{K(loia::forward<KArg>(k)), V(loia::forward<VArg>(v))};
        return tree_.insert_unique(loia::move(staged));
    }

    template <class P>
        requires(detail::btree_detail::PairLikeFor<P, K, V>)
    Pair<iterator, bool> emplace(P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return tree_.insert_unique(loia::move(staged));
    }

    template <class... Args>
        requires(sizeof...(Args) != 2 && !(sizeof...(Args) == 1 && (detail::btree_detail::PairLikeFor<Args, K, V> && ...)) &&
                 is_constructible_v<value_type, Args &&...>)
    Pair<iterator, bool> emplace(Args &&...args) {
        value_type staged(loia::forward<Args>(args)...);
        return tree_.insert_unique(loia::move(staged));
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    iterator emplace_hint(const_iterator hint, KArg &&k, VArg &&v) {
        value_type staged{K(loia::forward<KArg>(k)), V(loia::forward<VArg>(v))};
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    template <class P>
        requires(detail::btree_detail::PairLikeFor<P, K, V>)
    iterator emplace_hint(const_iterator hint, P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    template <class... Args>
        requires(sizeof...(Args) != 2 && !(sizeof...(Args) == 1 && (detail::btree_detail::PairLikeFor<Args, K, V> && ...)) &&
                 is_constructible_v<value_type, Args &&...>)
    iterator emplace_hint(const_iterator hint, Args &&...args) {
        value_type staged(loia::forward<Args>(args)...);
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    template <class... Args>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(const K &k, Args &&...args) {
        return tree_.try_emplace_unique(k, [&]() { return value_type{k, V(loia::forward<Args>(args)...)}; });
    }

    template <class... Args>
        requires(is_move_constructible_v<K> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(K &&k, Args &&...args) {
        return tree_.try_emplace_unique(k, [&]() { return value_type{loia::move(k), V(loia::forward<Args>(args)...)}; });
    }

    template <class Key, class... Args>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && !is_convertible_v<Key &&, iterator> &&
                 !is_convertible_v<Key &&, const_iterator> && is_constructible_v<K, Key &&> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(Key &&k, Args &&...args) {
        if constexpr (detail::btree_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return try_emplace(K(loia::forward<Key>(k)), loia::forward<Args>(args)...);
        } else {
            return tree_.try_emplace_unique(k, [&]() { return value_type{K(loia::forward<Key>(k)), V(loia::forward<Args>(args)...)}; });
        }
    }

    template <class... Args>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator hint, const K &k, Args &&...args) {
        return tree_.try_emplace_hint_unique(hint, k, [&]() { return value_type{k, V(loia::forward<Args>(args)...)}; });
    }

    template <class... Args>
        requires(is_move_constructible_v<K> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator hint, K &&k, Args &&...args) {
        return tree_.try_emplace_hint_unique(hint, k, [&]() { return value_type{loia::move(k), V(loia::forward<Args>(args)...)}; });
    }

    template <class Key, class... Args>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && is_constructible_v<K, Key &&> &&
                 is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator hint, Key &&k, Args &&...args) {
        if constexpr (detail::btree_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return try_emplace(hint, K(loia::forward<Key>(k)), loia::forward<Args>(args)...);
        } else {
            return tree_.try_emplace_hint_unique(hint, k,
                                                 [&]() { return value_type{K(loia::forward<Key>(k)), V(loia::forward<Args>(args)...)}; });
        }
    }

    template <class M>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(const K &k, M &&v) {
        auto [it, inserted] = tree_.try_emplace_unique(k, [&]() { return value_type{k, V(loia::forward<M>(v))}; });
        if (!inserted) {
            it->second = loia::forward<M>(v);
        }
        return Pair<iterator, bool>{it, inserted};
    }

    template <class M>
        requires(is_move_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(K &&k, M &&v) {
        auto [it, inserted] = tree_.try_emplace_unique(k, [&]() { return value_type{loia::move(k), V(loia::forward<M>(v))}; });
        if (!inserted) {
            it->second = loia::forward<M>(v);
        }
        return Pair<iterator, bool>{it, inserted};
    }

    template <class Key, class M>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && is_constructible_v<K, Key &&> &&
                 is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(Key &&k, M &&v) {
        if constexpr (detail::btree_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return insert_or_assign(K(loia::forward<Key>(k)), loia::forward<M>(v));
        } else {
            auto [it, inserted] =
                tree_.try_emplace_unique(k, [&]() { return value_type{K(loia::forward<Key>(k)), V(loia::forward<M>(v))}; });
            if (!inserted) {
                it->second = loia::forward<M>(v);
            }
            return Pair<iterator, bool>{it, inserted};
        }
    }

    template <class M>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator hint, const K &k, M &&v) {
        bool inserted = false;
        iterator it = tree_.try_emplace_hint_unique(hint, k, [&]() {
            inserted = true;
            return value_type{k, V(loia::forward<M>(v))};
        });
        if (!inserted) {
            it->second = loia::forward<M>(v);
        }
        return it;
    }

    template <class M>
        requires(is_move_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator hint, K &&k, M &&v) {
        bool inserted = false;
        iterator it = tree_.try_emplace_hint_unique(hint, k, [&]() {
            inserted = true;
            return value_type{loia::move(k), V(loia::forward<M>(v))};
        });
        if (!inserted) {
            it->second = loia::forward<M>(v);
        }
        return it;
    }

    template <class Key, class M>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && is_constructible_v<K, Key &&> &&
                 is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator hint, Key &&k, M &&v) {
        if constexpr (detail::btree_detail::NeedsArithmeticKeyMaterialization<K, Key>) {
            return insert_or_assign(hint, K(loia::forward<Key>(k)), loia::forward<M>(v));
        } else {
            bool inserted = false;
            iterator it = tree_.try_emplace_hint_unique(hint, k, [&]() {
                inserted = true;
                return value_type{K(loia::forward<Key>(k)), V(loia::forward<M>(v))};
            });
            if (!inserted) {
                it->second = loia::forward<M>(v);
            }
            return it;
        }
    }

    iterator erase(iterator pos) noexcept { return tree_.erase_pos(pos); }

    iterator erase(const_iterator pos) noexcept { return tree_.erase_pos(pos); }

    iterator erase(const_iterator first, const_iterator last) noexcept { return tree_.erase_range(first, last); }

    usize erase(const K &k) noexcept { return tree_.erase_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && !is_convertible_v<Key &&, iterator> &&
                 !is_convertible_v<Key &&, const_iterator>)
    usize erase(const Key &k) noexcept {
        return tree_.erase_key(k);
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        return tree_.erase_if_pred(pred);
    }

    void merge(BTreeMap &source) noexcept { tree_.merge_unique(source.tree_); }

    void swap(BTreeMap &other) noexcept(noexcept(tree_.swap(other.tree_))) { tree_.swap(other.tree_); }

    friend bool operator==(const BTreeMap &lhs, const BTreeMap &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return lhs.tree_.equals(rhs.tree_);
    }

    friend bool operator!=(const BTreeMap &lhs, const BTreeMap &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return !lhs.tree_.equals(rhs.tree_);
    }

    friend bool operator<(const BTreeMap &lhs, const BTreeMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return lhs.tree_.less_than(rhs.tree_);
    }

    friend bool operator<=(const BTreeMap &lhs, const BTreeMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return !rhs.tree_.less_than(lhs.tree_);
    }

    friend bool operator>(const BTreeMap &lhs, const BTreeMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return rhs.tree_.less_than(lhs.tree_);
    }

    friend bool operator>=(const BTreeMap &lhs, const BTreeMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return !lhs.tree_.less_than(rhs.tree_);
    }

private:
    Impl tree_{};
};

template <class K, class V, class Compare>
inline void swap(BTreeMap<K, V, Compare> &lhs, BTreeMap<K, V, Compare> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class V, class Compare>
struct IsTriviallyRelocatable<BTreeMap<K, V, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

template <class K, class Compare = detail::btree_detail::DefaultLess<K>>
class BTreeSet {
    using Impl = detail::btree_detail::BTree<detail::btree_detail::SetParams<K, Compare, false>>;
    friend struct detail::BTreeDebugAccess;

public:
    using key_type = K;
    using value_type = K;
    using key_compare = Compare;
    using value_compare = Compare;
    using size_type = usize;
    using difference_type = isize;
    using reference = const K &;
    using const_reference = const K &;
    using pointer = const K *;
    using const_pointer = const K *;
    using iterator = typename Impl::const_iterator;
    using const_iterator = typename Impl::const_iterator;
    using reverse_iterator = typename Impl::const_reverse_iterator;
    using const_reverse_iterator = typename Impl::const_reverse_iterator;

    constexpr BTreeSet() noexcept(is_nothrow_default_constructible_v<Compare>)
        requires(is_default_constructible_v<Compare>)
    = default;

    constexpr explicit BTreeSet(const Compare &comp) noexcept(is_nothrow_copy_constructible_v<Compare>) : tree_(comp) {}

    template <class InputIt>
        requires(detail::btree_detail::InputIterLike<InputIt>)
    BTreeSet(InputIt first, InputIt last, const Compare &comp = Compare()) : tree_(comp) {
        insert(first, last);
    }

    template <usize N>
        requires(is_copy_constructible_v<K>)
    BTreeSet(const K (&arr)[N], const Compare &comp = Compare()) : tree_(comp) {
        insert(arr, arr + N);
    }

    [[nodiscard]] static BTreeSet from_span(Span<const K> s, const Compare &comp = Compare())
        requires(is_copy_constructible_v<K>)
    {
        return BTreeSet(s.begin(), s.end(), comp);
    }

    BTreeSet(const BTreeSet &)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<Compare>)
    = default;
    BTreeSet &operator=(const BTreeSet &)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<Compare>)
    = default;
    BTreeSet(BTreeSet &&) noexcept = default;
    BTreeSet &operator=(BTreeSet &&) noexcept = default;
    ~BTreeSet() noexcept = default;

    [[nodiscard]] const_iterator begin() const noexcept [[clang::lifetimebound]] { return tree_.begin(); }

    [[nodiscard]] const_iterator end() const noexcept [[clang::lifetimebound]] { return tree_.end(); }

    [[nodiscard]] const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return tree_.cbegin(); }

    [[nodiscard]] const_iterator cend() const noexcept [[clang::lifetimebound]] { return tree_.cend(); }

    [[nodiscard]] const_reverse_iterator rbegin() const noexcept [[clang::lifetimebound]] { return tree_.rbegin(); }

    [[nodiscard]] const_reverse_iterator rend() const noexcept [[clang::lifetimebound]] { return tree_.rend(); }

    [[nodiscard]] const_reverse_iterator crbegin() const noexcept [[clang::lifetimebound]] { return tree_.crbegin(); }

    [[nodiscard]] const_reverse_iterator crend() const noexcept [[clang::lifetimebound]] { return tree_.crend(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return tree_.empty(); }

    [[nodiscard]] constexpr usize size() const noexcept { return tree_.size(); }

    [[nodiscard]] static constexpr usize max_size() noexcept { return Impl::max_size(); }

    void clear() noexcept { tree_.clear(); }

    [[nodiscard]] constexpr key_compare key_comp() const { return tree_.comp(); }

    [[nodiscard]] constexpr value_compare value_comp() const { return tree_.comp(); }

    [[nodiscard]] const_iterator lower_bound(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.lower_bound_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator lower_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.lower_bound_const(k);
    }

    [[nodiscard]] const_iterator upper_bound(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.upper_bound_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator upper_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.upper_bound_const(k);
    }

    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const K &k) const noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_const(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_const(k);
    }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.find_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator find(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.find_const(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return tree_.contains_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] bool contains(const Key &k) const noexcept {
        return tree_.contains_key(k);
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return tree_.count_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] usize count(const Key &k) const noexcept {
        return tree_.count_key(k);
    }

    Pair<iterator, bool> insert(const K &val)
        requires(is_copy_constructible_v<K>)
    {
        K staged(val);
        return tree_.insert_unique(loia::move(staged));
    }

    Pair<iterator, bool> insert(K &&val) noexcept
        requires(is_move_constructible_v<K>)
    {
        K staged(loia::move(val));
        return tree_.insert_unique(loia::move(staged));
    }

    iterator insert(const_iterator hint, const K &val)
        requires(is_copy_constructible_v<K>)
    {
        K staged(val);
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    iterator insert(const_iterator hint, K &&val) noexcept
        requires(is_move_constructible_v<K>)
    {
        K staged(loia::move(val));
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    template <class InputIt>
        requires(detail::btree_detail::InputIterLike<InputIt>)
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            K staged(*first);
            loia::ignore = tree_.insert_unique(loia::move(staged));
        }
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    Pair<iterator, bool> emplace(Args &&...args) {
        K staged(loia::forward<Args>(args)...);
        return tree_.insert_unique(loia::move(staged));
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    iterator emplace_hint(const_iterator hint, Args &&...args) {
        K staged(loia::forward<Args>(args)...);
        return tree_.insert_hint_unique(hint, loia::move(staged));
    }

    iterator erase(const_iterator pos) noexcept { return tree_.erase_pos(pos); }

    iterator erase(const_iterator first, const_iterator last) noexcept { return tree_.erase_range(first, last); }

    usize erase(const K &k) noexcept { return tree_.erase_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && !is_convertible_v<Key &&, const_iterator>)
    usize erase(const Key &k) noexcept {
        return tree_.erase_key(k);
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        return tree_.erase_if_pred(pred);
    }

    void merge(BTreeSet &source) noexcept { tree_.merge_unique(source.tree_); }

    void swap(BTreeSet &other) noexcept(noexcept(tree_.swap(other.tree_))) { tree_.swap(other.tree_); }

    friend bool operator==(const BTreeSet &lhs, const BTreeSet &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return lhs.tree_.equals(rhs.tree_);
    }

    friend bool operator!=(const BTreeSet &lhs, const BTreeSet &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return !lhs.tree_.equals(rhs.tree_);
    }

    friend bool operator<(const BTreeSet &lhs, const BTreeSet &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return lhs.tree_.less_than(rhs.tree_);
    }

    friend bool operator<=(const BTreeSet &lhs, const BTreeSet &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return !rhs.tree_.less_than(lhs.tree_);
    }

    friend bool operator>(const BTreeSet &lhs, const BTreeSet &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return rhs.tree_.less_than(lhs.tree_);
    }

    friend bool operator>=(const BTreeSet &lhs, const BTreeSet &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return !lhs.tree_.less_than(rhs.tree_);
    }

private:
    Impl tree_{};
};

template <class K, class Compare>
inline void swap(BTreeSet<K, Compare> &lhs, BTreeSet<K, Compare> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class Compare>
struct IsTriviallyRelocatable<BTreeSet<K, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

template <class K, class V, class Compare = detail::btree_detail::DefaultLess<K>>
class BTreeMultiMap {
    using Impl = detail::btree_detail::BTree<detail::btree_detail::MapParams<K, V, Compare, true>>;
    friend struct detail::BTreeDebugAccess;

public:
    using key_type = K;
    using mapped_type = V;
    using value_type = Pair<K, V>;
    using key_compare = Compare;
    using size_type = usize;
    using difference_type = isize;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = value_type *;
    using const_pointer = const value_type *;
    using iterator = typename Impl::iterator;
    using const_iterator = typename Impl::const_iterator;
    using reverse_iterator = typename Impl::reverse_iterator;
    using const_reverse_iterator = typename Impl::const_reverse_iterator;

    struct value_compare {
        Compare comp{};

        constexpr bool operator()(const value_type &a, const value_type &b) const noexcept {
            return static_cast<bool>(comp(a.first, b.first));
        }
    };

    constexpr BTreeMultiMap() noexcept(is_nothrow_default_constructible_v<Compare>)
        requires(is_default_constructible_v<Compare>)
    = default;

    constexpr explicit BTreeMultiMap(const Compare &comp) noexcept(is_nothrow_copy_constructible_v<Compare>) : tree_(comp) {}

    template <class InputIt>
        requires(detail::btree_detail::InputIterLike<InputIt>)
    BTreeMultiMap(InputIt first, InputIt last, const Compare &comp = Compare()) : tree_(comp) {
        insert(first, last);
    }

    template <usize N>
        requires(is_copy_constructible_v<value_type>)
    BTreeMultiMap(const value_type (&arr)[N], const Compare &comp = Compare()) : tree_(comp) {
        insert(arr, arr + N);
    }

    [[nodiscard]] static BTreeMultiMap from_span(Span<const value_type> s, const Compare &comp = Compare())
        requires(is_copy_constructible_v<value_type>)
    {
        return BTreeMultiMap(s.begin(), s.end(), comp);
    }

    BTreeMultiMap(const BTreeMultiMap &)
        requires(is_copy_constructible_v<value_type> && is_copy_constructible_v<Compare>)
    = default;
    BTreeMultiMap &operator=(const BTreeMultiMap &)
        requires(is_copy_constructible_v<value_type> && is_copy_constructible_v<Compare>)
    = default;
    BTreeMultiMap(BTreeMultiMap &&) noexcept = default;
    BTreeMultiMap &operator=(BTreeMultiMap &&) noexcept = default;
    ~BTreeMultiMap() noexcept = default;

    [[nodiscard]] iterator begin() noexcept [[clang::lifetimebound]] { return tree_.begin(); }

    [[nodiscard]] const_iterator begin() const noexcept [[clang::lifetimebound]] { return tree_.begin(); }

    [[nodiscard]] iterator end() noexcept [[clang::lifetimebound]] { return tree_.end(); }

    [[nodiscard]] const_iterator end() const noexcept [[clang::lifetimebound]] { return tree_.end(); }

    [[nodiscard]] const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return tree_.cbegin(); }

    [[nodiscard]] const_iterator cend() const noexcept [[clang::lifetimebound]] { return tree_.cend(); }

    [[nodiscard]] reverse_iterator rbegin() noexcept [[clang::lifetimebound]] { return tree_.rbegin(); }

    [[nodiscard]] const_reverse_iterator rbegin() const noexcept [[clang::lifetimebound]] { return tree_.rbegin(); }

    [[nodiscard]] reverse_iterator rend() noexcept [[clang::lifetimebound]] { return tree_.rend(); }

    [[nodiscard]] const_reverse_iterator rend() const noexcept [[clang::lifetimebound]] { return tree_.rend(); }

    [[nodiscard]] const_reverse_iterator crbegin() const noexcept [[clang::lifetimebound]] { return tree_.crbegin(); }

    [[nodiscard]] const_reverse_iterator crend() const noexcept [[clang::lifetimebound]] { return tree_.crend(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return tree_.empty(); }

    [[nodiscard]] constexpr usize size() const noexcept { return tree_.size(); }

    [[nodiscard]] static constexpr usize max_size() noexcept { return Impl::max_size(); }

    void clear() noexcept { tree_.clear(); }

    [[nodiscard]] constexpr key_compare key_comp() const { return tree_.comp(); }

    [[nodiscard]] constexpr value_compare value_comp() const { return value_compare{tree_.comp()}; }

    [[nodiscard]] iterator lower_bound(const K &k) noexcept [[clang::lifetimebound]] { return tree_.lower_bound_mut(k); }

    [[nodiscard]] const_iterator lower_bound(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.lower_bound_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator lower_bound(const Key &k) noexcept [[clang::lifetimebound]] {
        return tree_.lower_bound_mut(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator lower_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.lower_bound_const(k);
    }

    [[nodiscard]] iterator upper_bound(const K &k) noexcept [[clang::lifetimebound]] { return tree_.upper_bound_mut(k); }

    [[nodiscard]] const_iterator upper_bound(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.upper_bound_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator upper_bound(const Key &k) noexcept [[clang::lifetimebound]] {
        return tree_.upper_bound_mut(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator upper_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.upper_bound_const(k);
    }

    [[nodiscard]] Pair<iterator, iterator> equal_range(const K &k) noexcept [[clang::lifetimebound]] { return tree_.equal_range_mut(k); }

    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const K &k) const noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_const(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<iterator, iterator> equal_range(const Key &k) noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_mut(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_const(k);
    }

    [[nodiscard]] iterator find(const K &k) noexcept [[clang::lifetimebound]] { return tree_.find_mut(k); }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.find_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] iterator find(const Key &k) noexcept [[clang::lifetimebound]] {
        return tree_.find_mut(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator find(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.find_const(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return tree_.contains_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] bool contains(const Key &k) const noexcept {
        return tree_.contains_key(k);
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return tree_.count_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] usize count(const Key &k) const noexcept {
        return tree_.count_key(k);
    }

    iterator insert(const value_type &val)
        requires(is_copy_constructible_v<value_type>)
    {
        value_type staged(val);
        return tree_.insert_multi(loia::move(staged));
    }

    iterator insert(value_type &&val) noexcept
        requires(is_move_constructible_v<value_type>)
    {
        value_type staged(loia::move(val));
        return tree_.insert_multi(loia::move(staged));
    }

    template <class P>
        requires(detail::btree_detail::PairLikeFor<P, K, V>)
    iterator insert(P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return tree_.insert_multi(loia::move(staged));
    }

    iterator insert(const_iterator hint, const value_type &val)
        requires(is_copy_constructible_v<value_type>)
    {
        value_type staged(val);
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    iterator insert(const_iterator hint, value_type &&val) noexcept
        requires(is_move_constructible_v<value_type>)
    {
        value_type staged(loia::move(val));
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    template <class P>
        requires(detail::btree_detail::PairLikeFor<P, K, V>)
    iterator insert(const_iterator hint, P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    template <class InputIt>
        requires(detail::btree_detail::InputIterLike<InputIt>)
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            auto &&elem = *first;
            value_type staged{K(loia::forward<decltype(elem)>(elem).first), V(loia::forward<decltype(elem)>(elem).second)};
            loia::ignore = tree_.insert_multi(loia::move(staged));
        }
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    iterator emplace(KArg &&k, VArg &&v) {
        value_type staged{K(loia::forward<KArg>(k)), V(loia::forward<VArg>(v))};
        return tree_.insert_multi(loia::move(staged));
    }

    template <class P>
        requires(detail::btree_detail::PairLikeFor<P, K, V>)
    iterator emplace(P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return tree_.insert_multi(loia::move(staged));
    }

    template <class... Args>
        requires(sizeof...(Args) != 2 && !(sizeof...(Args) == 1 && (detail::btree_detail::PairLikeFor<Args, K, V> && ...)) &&
                 is_constructible_v<value_type, Args &&...>)
    iterator emplace(Args &&...args) {
        value_type staged(loia::forward<Args>(args)...);
        return tree_.insert_multi(loia::move(staged));
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    iterator emplace_hint(const_iterator hint, KArg &&k, VArg &&v) {
        value_type staged{K(loia::forward<KArg>(k)), V(loia::forward<VArg>(v))};
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    template <class P>
        requires(detail::btree_detail::PairLikeFor<P, K, V>)
    iterator emplace_hint(const_iterator hint, P &&p) {
        value_type staged{K(loia::forward<P>(p).first), V(loia::forward<P>(p).second)};
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    template <class... Args>
        requires(sizeof...(Args) != 2 && !(sizeof...(Args) == 1 && (detail::btree_detail::PairLikeFor<Args, K, V> && ...)) &&
                 is_constructible_v<value_type, Args &&...>)
    iterator emplace_hint(const_iterator hint, Args &&...args) {
        value_type staged(loia::forward<Args>(args)...);
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    iterator erase(iterator pos) noexcept { return tree_.erase_pos(pos); }

    iterator erase(const_iterator pos) noexcept { return tree_.erase_pos(pos); }

    iterator erase(const_iterator first, const_iterator last) noexcept { return tree_.erase_range(first, last); }

    usize erase(const K &k) noexcept { return tree_.erase_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && !is_convertible_v<Key &&, iterator> &&
                 !is_convertible_v<Key &&, const_iterator>)
    usize erase(const Key &k) noexcept {
        return tree_.erase_key(k);
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        return tree_.erase_if_pred(pred);
    }

    void merge(BTreeMultiMap &source) noexcept { tree_.merge_multi(source.tree_); }

    void swap(BTreeMultiMap &other) noexcept(noexcept(tree_.swap(other.tree_))) { tree_.swap(other.tree_); }

    friend bool operator==(const BTreeMultiMap &lhs, const BTreeMultiMap &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return lhs.tree_.equals(rhs.tree_);
    }

    friend bool operator!=(const BTreeMultiMap &lhs, const BTreeMultiMap &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return !lhs.tree_.equals(rhs.tree_);
    }

    friend bool operator<(const BTreeMultiMap &lhs, const BTreeMultiMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return lhs.tree_.less_than(rhs.tree_);
    }

    friend bool operator<=(const BTreeMultiMap &lhs, const BTreeMultiMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return !rhs.tree_.less_than(lhs.tree_);
    }

    friend bool operator>(const BTreeMultiMap &lhs, const BTreeMultiMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return rhs.tree_.less_than(lhs.tree_);
    }

    friend bool operator>=(const BTreeMultiMap &lhs, const BTreeMultiMap &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return !lhs.tree_.less_than(rhs.tree_);
    }

private:
    Impl tree_{};
};

template <class K, class V, class Compare>
inline void swap(BTreeMultiMap<K, V, Compare> &lhs, BTreeMultiMap<K, V, Compare> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class V, class Compare>
struct IsTriviallyRelocatable<BTreeMultiMap<K, V, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

template <class K, class Compare = detail::btree_detail::DefaultLess<K>>
class BTreeMultiSet {
    using Impl = detail::btree_detail::BTree<detail::btree_detail::SetParams<K, Compare, true>>;
    friend struct detail::BTreeDebugAccess;

public:
    using key_type = K;
    using value_type = K;
    using key_compare = Compare;
    using value_compare = Compare;
    using size_type = usize;
    using difference_type = isize;
    using reference = const K &;
    using const_reference = const K &;
    using pointer = const K *;
    using const_pointer = const K *;
    using iterator = typename Impl::const_iterator;
    using const_iterator = typename Impl::const_iterator;
    using reverse_iterator = typename Impl::const_reverse_iterator;
    using const_reverse_iterator = typename Impl::const_reverse_iterator;

    constexpr BTreeMultiSet() noexcept(is_nothrow_default_constructible_v<Compare>)
        requires(is_default_constructible_v<Compare>)
    = default;

    constexpr explicit BTreeMultiSet(const Compare &comp) noexcept(is_nothrow_copy_constructible_v<Compare>) : tree_(comp) {}

    template <class InputIt>
        requires(detail::btree_detail::InputIterLike<InputIt>)
    BTreeMultiSet(InputIt first, InputIt last, const Compare &comp = Compare()) : tree_(comp) {
        insert(first, last);
    }

    template <usize N>
        requires(is_copy_constructible_v<K>)
    BTreeMultiSet(const K (&arr)[N], const Compare &comp = Compare()) : tree_(comp) {
        insert(arr, arr + N);
    }

    [[nodiscard]] static BTreeMultiSet from_span(Span<const K> s, const Compare &comp = Compare())
        requires(is_copy_constructible_v<K>)
    {
        return BTreeMultiSet(s.begin(), s.end(), comp);
    }

    BTreeMultiSet(const BTreeMultiSet &)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<Compare>)
    = default;
    BTreeMultiSet &operator=(const BTreeMultiSet &)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<Compare>)
    = default;
    BTreeMultiSet(BTreeMultiSet &&) noexcept = default;
    BTreeMultiSet &operator=(BTreeMultiSet &&) noexcept = default;
    ~BTreeMultiSet() noexcept = default;

    [[nodiscard]] const_iterator begin() const noexcept [[clang::lifetimebound]] { return tree_.begin(); }

    [[nodiscard]] const_iterator end() const noexcept [[clang::lifetimebound]] { return tree_.end(); }

    [[nodiscard]] const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return tree_.cbegin(); }

    [[nodiscard]] const_iterator cend() const noexcept [[clang::lifetimebound]] { return tree_.cend(); }

    [[nodiscard]] const_reverse_iterator rbegin() const noexcept [[clang::lifetimebound]] { return tree_.rbegin(); }

    [[nodiscard]] const_reverse_iterator rend() const noexcept [[clang::lifetimebound]] { return tree_.rend(); }

    [[nodiscard]] const_reverse_iterator crbegin() const noexcept [[clang::lifetimebound]] { return tree_.crbegin(); }

    [[nodiscard]] const_reverse_iterator crend() const noexcept [[clang::lifetimebound]] { return tree_.crend(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return tree_.empty(); }

    [[nodiscard]] constexpr usize size() const noexcept { return tree_.size(); }

    [[nodiscard]] static constexpr usize max_size() noexcept { return Impl::max_size(); }

    void clear() noexcept { tree_.clear(); }

    [[nodiscard]] constexpr key_compare key_comp() const { return tree_.comp(); }

    [[nodiscard]] constexpr value_compare value_comp() const { return tree_.comp(); }

    [[nodiscard]] const_iterator lower_bound(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.lower_bound_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator lower_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.lower_bound_const(k);
    }

    [[nodiscard]] const_iterator upper_bound(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.upper_bound_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator upper_bound(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.upper_bound_const(k);
    }

    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const K &k) const noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_const(k);
    }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] Pair<const_iterator, const_iterator> equal_range(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.equal_range_const(k);
    }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return tree_.find_const(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] const_iterator find(const Key &k) const noexcept [[clang::lifetimebound]] {
        return tree_.find_const(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return tree_.contains_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] bool contains(const Key &k) const noexcept {
        return tree_.contains_key(k);
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return tree_.count_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key>)
    [[nodiscard]] usize count(const Key &k) const noexcept {
        return tree_.count_key(k);
    }

    iterator insert(const K &val)
        requires(is_copy_constructible_v<K>)
    {
        K staged(val);
        return tree_.insert_multi(loia::move(staged));
    }

    iterator insert(K &&val) noexcept
        requires(is_move_constructible_v<K>)
    {
        K staged(loia::move(val));
        return tree_.insert_multi(loia::move(staged));
    }

    iterator insert(const_iterator hint, const K &val)
        requires(is_copy_constructible_v<K>)
    {
        K staged(val);
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    iterator insert(const_iterator hint, K &&val) noexcept
        requires(is_move_constructible_v<K>)
    {
        K staged(loia::move(val));
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    template <class InputIt>
        requires(detail::btree_detail::InputIterLike<InputIt>)
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            K staged(*first);
            loia::ignore = tree_.insert_multi(loia::move(staged));
        }
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    iterator emplace(Args &&...args) {
        K staged(loia::forward<Args>(args)...);
        return tree_.insert_multi(loia::move(staged));
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    iterator emplace_hint(const_iterator hint, Args &&...args) {
        K staged(loia::forward<Args>(args)...);
        return tree_.insert_hint_multi(hint, loia::move(staged));
    }

    iterator erase(const_iterator pos) noexcept { return tree_.erase_pos(pos); }

    iterator erase(const_iterator first, const_iterator last) noexcept { return tree_.erase_range(first, last); }

    usize erase(const K &k) noexcept { return tree_.erase_key(k); }

    template <class Key>
        requires(detail::btree_detail::TransparentComparable<Compare, K, Key> && !is_convertible_v<Key &&, const_iterator>)
    usize erase(const Key &k) noexcept {
        return tree_.erase_key(k);
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        return tree_.erase_if_pred(pred);
    }

    void merge(BTreeMultiSet &source) noexcept { tree_.merge_multi(source.tree_); }

    void swap(BTreeMultiSet &other) noexcept(noexcept(tree_.swap(other.tree_))) { tree_.swap(other.tree_); }

    friend bool operator==(const BTreeMultiSet &lhs, const BTreeMultiSet &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return lhs.tree_.equals(rhs.tree_);
    }

    friend bool operator!=(const BTreeMultiSet &lhs, const BTreeMultiSet &rhs) noexcept
        requires(NothrowEqComparable<value_type>)
    {
        return !lhs.tree_.equals(rhs.tree_);
    }

    friend bool operator<(const BTreeMultiSet &lhs, const BTreeMultiSet &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return lhs.tree_.less_than(rhs.tree_);
    }

    friend bool operator<=(const BTreeMultiSet &lhs, const BTreeMultiSet &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return !rhs.tree_.less_than(lhs.tree_);
    }

    friend bool operator>(const BTreeMultiSet &lhs, const BTreeMultiSet &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return rhs.tree_.less_than(lhs.tree_);
    }

    friend bool operator>=(const BTreeMultiSet &lhs, const BTreeMultiSet &rhs) noexcept
        requires(NothrowLtComparable<value_type>)
    {
        return !lhs.tree_.less_than(rhs.tree_);
    }

private:
    Impl tree_{};
};

template <class K, class Compare>
inline void swap(BTreeMultiSet<K, Compare> &lhs, BTreeMultiSet<K, Compare> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class Compare>
struct IsTriviallyRelocatable<BTreeMultiSet<K, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

} // namespace loia

#undef LOIA_NO_UNIQUE_ADDRESS
