#pragma once

#include "loia/algo.h"
#include "loia/optional.h"
#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/traits.h"
#include "loia/utility.h"
#include "loia/vec.h"

namespace loia {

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
    [[no_unique_address]] Compare comp_{};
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
    [[no_unique_address]] Compare comp_{};
};

template <class K, class V, class Compare>
inline void swap(FlatMap<K, V, Compare> &lhs, FlatMap<K, V, Compare> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class V, class Compare>
struct IsTriviallyRelocatable<FlatMap<K, V, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

} // namespace loia
