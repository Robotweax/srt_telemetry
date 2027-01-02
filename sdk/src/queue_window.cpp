#include <robotweax/srt_telemetry_queue_window.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>
#include <vector>

static_assert(sizeof(robotweax_srt_telemetry_queue_state_v1) == 40,
              "queue state layout is part of the ABI");
static_assert(sizeof(robotweax_srt_telemetry_queue_mode) == sizeof(int),
              "queue mode enum must be int-sized");

namespace
{

constexpr std::size_t kDefaultLeafSize = 8;
constexpr std::size_t kAutoMinCapacity = 64;
constexpr std::size_t kMaxCapacity = std::size_t{1} << 24;
constexpr std::int64_t kSafeSumLimit = std::numeric_limits<std::int64_t>::max() / 4;

struct Block
{
    std::int64_t total = 0; /* T */
    std::int64_t pref = 0;  /* P */
    std::int64_t suff = 0;  /* S */
    std::int64_t best = 0;  /* M */
};

constexpr Block zero_block() noexcept
{
    return {0, 0, 0, 0};
}

constexpr Block leaf_block(const std::int64_t x) noexcept
{
    const auto m = x > 0 ? x : 0;
    return {x, m, m, m};
}

constexpr Block join_block(const Block a, const Block b) noexcept
{
    const auto ap = a.total + b.pref;
    const auto bs = b.total + a.suff;
    const auto cross = a.suff + b.pref;
    const auto m = a.best > b.best ? a.best : b.best;
    return {
        a.total + b.total,
        a.pref > ap ? a.pref : ap,
        b.suff > bs ? b.suff : bs,
        m > cross ? m : cross,
    };
}

Block slice_summary(const std::int64_t *arr, const std::size_t start, const std::size_t end) noexcept
{
    std::int64_t total = 0;
    std::int64_t pref = 0;
    std::int64_t suff = 0;
    std::int64_t best = 0;
    for (std::size_t i = start; i < end; ++i)
    {
        const auto x = arr[i];
        total += x;
        if (total > pref)
        {
            pref = total;
        }
        const auto next_s = suff + x;
        suff = next_s > 0 ? next_s : 0;
        if (suff > best)
        {
            best = suff;
        }
    }
    return {total, pref, suff, best};
}

std::int64_t max_abs_for_capacity(const std::size_t capacity) noexcept
{
    const auto cap = kSafeSumLimit / static_cast<std::int64_t>(capacity);
    return cap > 0 ? cap : 1;
}

bool abs_exceeds(const std::int64_t x, const std::int64_t limit) noexcept
{
    return x > limit || x < -limit;
}

bool valid_state_out(const robotweax_srt_telemetry_queue_state_v1 *state) noexcept
{
    return state->struct_size >= sizeof(*state) &&
           state->abi_version == ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
}

} // namespace

struct robotweax_srt_telemetry_queue_window
{
    std::size_t capacity = 0;
    std::size_t count = 0;
    std::size_t head = 0; /* Next write position in [0, capacity). */
    robotweax_srt_telemetry_queue_mode mode = ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_SCALAR;
    std::size_t leaf_size = 1;
    std::size_t num_leaves = 0;
    std::size_t tree_size = 0; /* Power of 2 >= num_leaves */
    std::int64_t max_abs_delta = 1;
    std::vector<std::int64_t> arr;
    std::vector<Block> tree; /* 2 * tree_size in TREE mode */
    std::size_t extra_bytes = 0;

    void update_slot(const std::size_t slot, const std::int64_t value) noexcept
    {
        arr[slot] = value;
        if (mode != ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE)
        {
            return;
        }
        const auto leaf = slot / leaf_size;
        auto pos = tree_size + leaf;
        if (leaf_size == 1)
        {
            tree[pos] = leaf_block(value);
        }
        else
        {
            const auto start = leaf * leaf_size;
            const auto end = std::min(start + leaf_size, capacity);
            tree[pos] = slice_summary(arr.data(), start, end);
        }
        for (pos >>= 1u; pos >= 1u; pos >>= 1u)
        {
            tree[pos] = join_block(tree[2u * pos], tree[2u * pos + 1u]);
        }
    }

    Block raw_range_block(const std::size_t start, const std::size_t end) const noexcept
    {
        if (start >= end)
        {
            return zero_block();
        }
        if (mode != ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE)
        {
            return slice_summary(arr.data(), start, end);
        }
        const auto first_leaf = start / leaf_size;
        const auto last_leaf = (end - 1u) / leaf_size;
        if (first_leaf == last_leaf)
        {
            return slice_summary(arr.data(), start, end);
        }

        Block left_blk = zero_block();
        Block right_blk = zero_block();

        auto l_idx = first_leaf;
        if (start % leaf_size != 0u)
        {
            const auto first_end = std::min((first_leaf + 1u) * leaf_size, capacity);
            left_blk = slice_summary(arr.data(), start, first_end);
            l_idx = first_leaf + 1u;
        }

        const auto last_leaf_end = std::min((last_leaf + 1u) * leaf_size, capacity);
        auto r_idx = last_leaf + 1u;
        if (end < last_leaf_end)
        {
            right_blk = slice_summary(arr.data(), last_leaf * leaf_size, end);
            r_idx = last_leaf;
        }

        Block acc_l = zero_block();
        Block acc_r = zero_block();
        if (l_idx < r_idx)
        {
            auto l = tree_size + l_idx;
            auto r = tree_size + r_idx;
            while (l < r)
            {
                if ((l & 1u) != 0u)
                {
                    acc_l = join_block(acc_l, tree[l++]);
                }
                if ((r & 1u) != 0u)
                {
                    acc_r = join_block(tree[--r], acc_r);
                }
                l >>= 1u;
                r >>= 1u;
            }
        }
        return join_block(join_block(left_blk, join_block(acc_l, acc_r)), right_blk);
    }

    Block chronological_range_block(const std::size_t start, const std::size_t end) const noexcept
    {
        if (start >= end || count == 0)
        {
            return zero_block();
        }
        const auto oldest_slot = (count < capacity) ? std::size_t{0} : head;
        const auto span = end - start;
        const auto phys_start = (oldest_slot + start) % capacity;
        if (phys_start + span <= capacity)
        {
            if (span == capacity && phys_start == 0 && mode == ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE)
            {
                return tree[1];
            }
            return raw_range_block(phys_start, phys_start + span);
        }
        const auto first_part = capacity - phys_start;
        const auto second_part = span - first_part;
        return join_block(raw_range_block(phys_start, capacity), raw_range_block(0, second_part));
    }

    void fill_state(const Block blk, const std::size_t samples,
                    robotweax_srt_telemetry_queue_state_v1 *out) const noexcept
    {
        out->struct_size = sizeof(*out);
        out->abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
        out->queue = blk.suff;
        out->peak = blk.best;
        out->sample_count = samples;
        out->active_mode = mode;
        out->reserved = 0;
    }
};

extern "C" robotweax_srt_telemetry_error robotweax_srt_telemetry_queue_window_create(
    const std::size_t capacity, const robotweax_srt_telemetry_queue_mode mode,
    const std::size_t leaf_size, robotweax_srt_telemetry_queue_window **window)
{
    if (window == nullptr)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    *window = nullptr;
    if (capacity == 0 || capacity > kMaxCapacity)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    const auto mode_int = static_cast<std::int64_t>(mode);
    if (mode_int < ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_AUTO ||
        mode_int > ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    const auto effective_leaf = leaf_size == 0 ? kDefaultLeafSize : leaf_size;
    if (effective_leaf > 4096)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }

    auto *created = new (std::nothrow) robotweax_srt_telemetry_queue_window{};
    if (created == nullptr)
    {
        return ROBOTWEAX_SRT_TELEMETRY_ALLOCATION_FAILURE;
    }
    created->capacity = capacity;
    created->max_abs_delta = max_abs_for_capacity(capacity);
    if (mode == ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_AUTO)
    {
        created->mode = capacity < kAutoMinCapacity ? ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_SCALAR
                                                    : ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE;
    }
    else
    {
        created->mode = mode;
    }
    created->leaf_size =
        created->mode == ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE ? effective_leaf : 1u;

    try
    {
        created->arr.assign(capacity, 0);
        created->extra_bytes = sizeof(robotweax_srt_telemetry_queue_window);
        if (created->mode == ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE)
        {
            created->num_leaves = (capacity + created->leaf_size - 1u) / created->leaf_size;
            std::size_t sz = 1u;
            while (sz < created->num_leaves)
            {
                sz <<= 1u;
            }
            created->tree_size = sz;
            created->tree.assign(2u * sz, zero_block());
            created->extra_bytes += (2u * sz) * sizeof(Block);
        }
    }
    catch (const std::bad_alloc &)
    {
        delete created;
        return ROBOTWEAX_SRT_TELEMETRY_ALLOCATION_FAILURE;
    }

    *window = created;
    return ROBOTWEAX_SRT_TELEMETRY_OK;
}

extern "C" void
robotweax_srt_telemetry_queue_window_destroy(robotweax_srt_telemetry_queue_window *window)
{
    delete window;
}

extern "C" robotweax_srt_telemetry_error
robotweax_srt_telemetry_queue_window_reset(robotweax_srt_telemetry_queue_window *window)
{
    if (window == nullptr)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    std::fill(window->arr.begin(), window->arr.end(), std::int64_t{0});
    if (!window->tree.empty())
    {
        std::fill(window->tree.begin(), window->tree.end(), zero_block());
    }
    window->count = 0;
    window->head = 0;
    return ROBOTWEAX_SRT_TELEMETRY_OK;
}

extern "C" robotweax_srt_telemetry_error robotweax_srt_telemetry_queue_window_push(
    robotweax_srt_telemetry_queue_window *window, const std::int64_t delta,
    robotweax_srt_telemetry_queue_state_v1 *state)
{
    if (window == nullptr)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    if (state != nullptr && !valid_state_out(state))
    {
        return ROBOTWEAX_SRT_TELEMETRY_ABI_MISMATCH;
    }
    if (abs_exceeds(delta, window->max_abs_delta))
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }

    window->update_slot(window->head, delta);
    window->head = (window->head + 1u) % window->capacity;
    if (window->count < window->capacity)
    {
        window->count += 1u;
    }

    if (state != nullptr)
    {
        const auto blk = window->chronological_range_block(0, window->count);
        window->fill_state(blk, window->count, state);
    }
    return ROBOTWEAX_SRT_TELEMETRY_OK;
}

extern "C" robotweax_srt_telemetry_error robotweax_srt_telemetry_queue_window_update(
    robotweax_srt_telemetry_queue_window *window, const std::size_t chronological_index,
    const std::int64_t new_delta, robotweax_srt_telemetry_queue_state_v1 *state)
{
    if (window == nullptr || chronological_index >= window->count)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    if (state != nullptr && !valid_state_out(state))
    {
        return ROBOTWEAX_SRT_TELEMETRY_ABI_MISMATCH;
    }
    if (abs_exceeds(new_delta, window->max_abs_delta))
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }

    const auto oldest_slot = (window->count < window->capacity) ? std::size_t{0} : window->head;
    const auto phys_slot = (oldest_slot + chronological_index) % window->capacity;
    window->update_slot(phys_slot, new_delta);

    if (state != nullptr)
    {
        const auto blk = window->chronological_range_block(0, window->count);
        window->fill_state(blk, window->count, state);
    }
    return ROBOTWEAX_SRT_TELEMETRY_OK;
}

extern "C" robotweax_srt_telemetry_error robotweax_srt_telemetry_queue_window_query(
    const robotweax_srt_telemetry_queue_window *window,
    robotweax_srt_telemetry_queue_state_v1 *state)
{
    return robotweax_srt_telemetry_queue_window_query_recent(window, 0, state);
}

extern "C" robotweax_srt_telemetry_error robotweax_srt_telemetry_queue_window_query_recent(
    const robotweax_srt_telemetry_queue_window *window, const std::size_t last_k,
    robotweax_srt_telemetry_queue_state_v1 *state)
{
    if (window == nullptr || state == nullptr)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    if (!valid_state_out(state))
    {
        return ROBOTWEAX_SRT_TELEMETRY_ABI_MISMATCH;
    }
    if (last_k > window->count)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    const auto span = (last_k == 0) ? window->count : last_k;
    const auto start = window->count - span;
    const auto blk = window->chronological_range_block(start, window->count);
    window->fill_state(blk, span, state);
    return ROBOTWEAX_SRT_TELEMETRY_OK;
}

extern "C" robotweax_srt_telemetry_error robotweax_srt_telemetry_queue_window_query_range(
    const robotweax_srt_telemetry_queue_window *window, const std::size_t start,
    const std::size_t end, robotweax_srt_telemetry_queue_state_v1 *state)
{
    if (window == nullptr || state == nullptr || start > end || end > window->count)
    {
        return ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    }
    if (!valid_state_out(state))
    {
        return ROBOTWEAX_SRT_TELEMETRY_ABI_MISMATCH;
    }
    const auto blk = window->chronological_range_block(start, end);
    window->fill_state(blk, end - start, state);
    return ROBOTWEAX_SRT_TELEMETRY_OK;
}

extern "C" std::size_t
robotweax_srt_telemetry_queue_window_size(const robotweax_srt_telemetry_queue_window *window)
{
    return window != nullptr ? window->count : 0u;
}

extern "C" std::size_t
robotweax_srt_telemetry_queue_window_capacity(const robotweax_srt_telemetry_queue_window *window)
{
    return window != nullptr ? window->capacity : 0u;
}

extern "C" std::size_t
robotweax_srt_telemetry_queue_window_extra_bytes(const robotweax_srt_telemetry_queue_window *window)
{
    return window != nullptr ? window->extra_bytes : 0u;
}
