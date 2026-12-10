module loia.containers.hash;

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;

namespace loia::detail {

HashBucket *alloc_zeroed_buckets(usize count) noexcept {
    if (count == 0) return nullptr;
    HashBucket *p = loia::alloc_array<HashBucket>(count);
    if (!p) loia::oom_abort();
    loia::mem_set(p, 0, count * sizeof(HashBucket));
    return p;
}

HashProbeResult find_insert_spot_for_new(const HashBucket *buckets, usize mask, u32 shift, u64 h) noexcept {
    u32 dist_and_fp = dist_and_fp_from_hash(h);
    usize idx = static_cast<usize>(h >> shift);
    while (dist_and_fp <= buckets[idx].dist_and_fingerprint) {
        if (dist_and_fp >= HashBucket::kMaxDistAndFp) __builtin_trap();
        dist_and_fp += HashBucket::kDistInc;
        idx = (idx + 1) & mask;
    }
    return HashProbeResult{idx, dist_and_fp, false};
}

void place_and_shift_up_in(HashBucket *buckets, usize mask, HashBucket bucket, usize idx) noexcept {
    while (buckets[idx].dist_and_fingerprint != 0) {
        loia::swap(bucket, buckets[idx]);
        if (bucket.dist_and_fingerprint >= HashBucket::kMaxDistAndFp) __builtin_trap();
        bucket.dist_and_fingerprint += HashBucket::kDistInc;
        idx = (idx + 1) & mask;
    }
    buckets[idx] = bucket;
}

void erase_bucket_at(HashBucket *buckets, usize mask, usize idx) noexcept {
    usize next_idx = (idx + 1) & mask;
    while (buckets[next_idx].dist_and_fingerprint >= HashBucket::kDistInc * 2U) {
        buckets[idx] = HashBucket{buckets[next_idx].dist_and_fingerprint - HashBucket::kDistInc, buckets[next_idx].value_idx};
        idx = next_idx;
        next_idx = (next_idx + 1) & mask;
    }
    buckets[idx] = HashBucket{0, 0};
}

} // namespace loia::detail
