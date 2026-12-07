#pragma once

#include "loia/alloc.h"
#include "loia/optional.h"
#include "loia/span.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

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
