#ifndef ROBOTWEAX_SRT_TELEMETRY_QUEUE_WINDOW_H
#define ROBOTWEAX_SRT_TELEMETRY_QUEUE_WINDOW_H

/* (T, P, S, M) sliding-window queue & peak tracker.
 *
 * Maintains exact reflected queue depth and peak over a chronological window
 * of signed deltas x[0..n-1]:
 *
 *   q_{i+1}    = max(0, q_i + x_i)
 *   peak_{i+1} = max(peak_i, q_{i+1})
 *
 * Every internal segment node stores the 4-integer monoid (T, P, S, M)
 * (total, max prefix, max suffix, max contiguous sum) proven equivalent to the
 * sequential scalar fold in the TPSM 1.1.0 Lean 4.12.0 model. This C++
 * implementation is differentially tested. All memory is allocated at creation;
 * push, update and query never allocate. */

#include <robotweax/srt_telemetry.h>

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    typedef enum robotweax_srt_telemetry_queue_mode ROBOTWEAX_SRT_TELEMETRY_ENUM_INT
    {
        /* Automatically uses SCALAR for tiny windows (capacity < 64) and TREE
         * (leaf_size = 8) for larger sliding windows. */
        ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_AUTO = 0,
        ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_SCALAR = 1,
        ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE = 2
    } robotweax_srt_telemetry_queue_mode;

    typedef struct robotweax_srt_telemetry_queue_state_v1
    {
        uint32_t struct_size;
        uint32_t abi_version;
        /* Reflected queue depth at the end of the queried span (>= 0). */
        int64_t queue;
        /* Maximum reflected queue depth attained anywhere in the span (>= queue). */
        int64_t peak;
        /* Number of samples covered by the query. */
        uint64_t sample_count;
        /* Execution backend active for the window (SCALAR or TREE). */
        robotweax_srt_telemetry_queue_mode active_mode;
        uint32_t reserved;
    } robotweax_srt_telemetry_queue_state_v1;

    typedef struct robotweax_srt_telemetry_queue_window robotweax_srt_telemetry_queue_window;

    /* Allocates a bounded chronological window holding up to capacity deltas.
     * Pass leaf_size == 0 for the tuned default (8). */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_queue_window_create(size_t capacity,
                                                robotweax_srt_telemetry_queue_mode mode,
                                                size_t leaf_size,
                                                robotweax_srt_telemetry_queue_window **window);

    ROBOTWEAX_SRT_TELEMETRY_API void
    robotweax_srt_telemetry_queue_window_destroy(robotweax_srt_telemetry_queue_window *window);

    /* Clears all samples without reallocating. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_queue_window_reset(robotweax_srt_telemetry_queue_window *window);

    /* Appends one delta to the chronological ring (overwriting the oldest when
     * full) in O(log capacity). If state != NULL, fills the full-window state. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_queue_window_push(robotweax_srt_telemetry_queue_window *window,
                                              int64_t delta,
                                              robotweax_srt_telemetry_queue_state_v1 *state);

    /* Replaces the delta at chronological index [0, size) in O(log capacity). */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_queue_window_update(robotweax_srt_telemetry_queue_window *window,
                                                size_t chronological_index, int64_t new_delta,
                                                robotweax_srt_telemetry_queue_state_v1 *state);

    /* Queries the exact (queue, peak) over all retained samples in O(log capacity). */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_queue_window_query(const robotweax_srt_telemetry_queue_window *window,
                                               robotweax_srt_telemetry_queue_state_v1 *state);

    /* Queries the exact (queue, peak) over the most recent last_k samples
     * (0 means all retained samples) in O(log capacity). */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_queue_window_query_recent(
        const robotweax_srt_telemetry_queue_window *window, size_t last_k,
        robotweax_srt_telemetry_queue_state_v1 *state);

    /* Queries the exact (queue, peak) over chronological half-open [start, end)
     * in O(log capacity). */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_queue_window_query_range(
        const robotweax_srt_telemetry_queue_window *window, size_t start, size_t end,
        robotweax_srt_telemetry_queue_state_v1 *state);

    ROBOTWEAX_SRT_TELEMETRY_API size_t
    robotweax_srt_telemetry_queue_window_size(const robotweax_srt_telemetry_queue_window *window);

    ROBOTWEAX_SRT_TELEMETRY_API size_t robotweax_srt_telemetry_queue_window_capacity(
        const robotweax_srt_telemetry_queue_window *window);

    ROBOTWEAX_SRT_TELEMETRY_API size_t robotweax_srt_telemetry_queue_window_extra_bytes(
        const robotweax_srt_telemetry_queue_window *window);

#ifdef __cplusplus
}
#endif

#endif
