#ifndef ROBOTWEAX_SRT_TELEMETRY_SAMPLER_H
#define ROBOTWEAX_SRT_TELEMETRY_SAMPLER_H

/* Sampler: samples every registered source at a fixed period (100 ms by
 * default), derives metrics, keeps per-source time windows and delivers
 * samples and closed windows through callbacks. It can run its own thread or
 * be driven by the host's loop with sampler_tick.
 *
 * A source is any callback that fills one sample; the core never links an SRT
 * library. The public SRT adapter provides a ready source for its sessions
 * (robotweax_srt_telemetry_public_srt_source_config). */

#include <robotweax/srt_telemetry_export.h>
#include <robotweax/srt_telemetry_health.h>
#include <robotweax/srt_telemetry_history.h>
#include <robotweax/srt_telemetry_metrics.h>
#include <robotweax/srt_telemetry_queue_window.h>

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define ROBOTWEAX_SRT_TELEMETRY_MAX_LABELS 10u
#define ROBOTWEAX_SRT_TELEMETRY_LABEL_KEY_CAPACITY 64u
#define ROBOTWEAX_SRT_TELEMETRY_LABEL_VALUE_CAPACITY 256u

    /* Optional RTT history, separate from every existing sample/metric ABI.
     * availability: 0 unsupported/disabled, 1 getter failed, 2 snapshot.
     * flags: 1 accepted observation, 2 local tracked ACKACK, 4 peer estimate.
     * last_update_source: 0 none, 1 local, 2 peer. UINT64_MAX age is absent.
     * Peer age is local acceptance age, not the unknown peer measurement age.
     * Instantaneous metadata, never read by the health engine or an RTT window;
     * the embed may derive HEALTH_CONTEXT_RTT_MEASURED for a standby from it. */
    typedef struct robotweax_srt_telemetry_rtt_metadata_v1
    {
        uint32_t struct_size;
        uint32_t abi_version;
        uint32_t availability;
        uint32_t flags;
        uint32_t last_update_source;
        int32_t native_result;
        uint32_t smoothed_microseconds;
        uint32_t variation_microseconds;
        uint64_t local_ackack_age_microseconds;
        uint64_t peer_estimate_age_microseconds;
        uint64_t sampled_monotonic_nano;
        uint32_t reserved[2];
    } robotweax_srt_telemetry_rtt_metadata_v1;

    /* Optional Standby RTT observation, separate from normal DATA RTT/health.
     * availability: 0 unsupported/disabled, 1 read failed, 2 snapshot.
     * flags: 1 negotiated, 2 admitted, 4 observed, 8 fresh at capture,
     * 16 retained terminal. outcome: 0 none, 1 pending, 2 measured,
     * 3 timeout, 4 send skipped, 5 paused, 6 ID exhausted, 7 capacity.
     * Outcome is the LAST attempt, not current eligibility/pause/health.
     * RTT is one positive local round trip; samples saturates at UINT64_MAX.
     * UINT64_MAX age is absent (including a backward provider clock read).
     * Freshness is age <= 3 seconds at capture, never DATA-health evidence.
     * Reads/statistics resets do not reset history; new sources forget it. */
    typedef struct robotweax_srt_telemetry_standby_rtt_metadata_v1
    {
        uint32_t struct_size, abi_version, availability, flags;
        uint32_t outcome;
        int32_t native_result;
        uint64_t rtt_microseconds, age_microseconds, samples;
        uint64_t sampled_monotonic_nano;
        uint32_t reserved[2];
    } robotweax_srt_telemetry_standby_rtt_metadata_v1;

    /* Optional local Backup sender snapshot, independent of counter activity.
     * availability: 0 disabled/unsupported, 1 read failed, 2 available.
     * state: 0 unselected, 1 selected. IDs plus generations identify members.
     * Revision counts selection/replacement/clear, not probe changes; modulo
     * 2^64, comparable only within a group generation. Ages: UINT64_MAX absent.
     * Path aliases are best-effort host labels, never connection identities.
     * Instantaneous metadata only; no health, alert or metric-window input. */
    typedef struct robotweax_srt_telemetry_group_send_metadata_v1
    {
        uint32_t struct_size, abi_version, availability, state;
        int32_t native_result, active_member, probe_member;
        uint32_t reserved;
        uint64_t group_generation, active_generation, probe_generation;
        uint64_t authority_revision, active_age_microseconds, probe_age_microseconds;
        uint64_t sampled_monotonic_nano;
        char active_path[64], probe_path[64];
    } robotweax_srt_telemetry_group_send_metadata_v1;

    /* Optional peer metadata of one connected socket (Robotweax SRT 0.3.0).
     *
     * Identity: the implementation name and release the peer reports about
     * itself (SRTO_ROBOTWEAX_PEER_IDENTITY). A diagnostic claim, never
     * authenticated, never a capability. identity_availability: 0 not read
     * (disabled or unsupported), 1 read failed, 2 read. When read,
     * identity_fields 0 means the peer advertised nothing usable (unknown);
     * 0x1 name, 0x2 release (only with a name). Name: 1-32 bytes, first
     * alphanumeric, then alphanumerics, space, '.', '_', '+', '-', no trailing
     * space. Release: 1-64 bytes, first alphanumeric, then alphanumerics, '.',
     * '_', '+', '-'. NUL-terminated, zero after the terminator.
     *
     * Handshake: the peer's HSREQ as a listener saw it during admission
     * (SRTO_ROBOTWEAX_PEER_HANDSHAKE, readable only in srt_listen_callback).
     * handshake_availability: 0 none captured, 2 captured. srt_version as
     * advertised, unvalidated (0x00XXYYZZ when well formed), flags the raw HSREQ word (unknown bits kept),
     * receiver_delay the peer's own SRTO_RCVLATENCY and sender_delay its
     * SRTO_PEERLATENCY in milliseconds, before negotiation took the larger of
     * each side's value. Raw advertisements, not negotiated guarantees.
     *
     * Instantaneous metadata only; no health, alert or metric-window input. */
    typedef struct robotweax_srt_telemetry_peer_metadata_v1
    {
        uint32_t struct_size, abi_version;
        uint32_t identity_availability, identity_fields;
        int32_t identity_native_result;
        uint32_t handshake_availability;
        uint32_t handshake_srt_version, handshake_flags;
        uint32_t handshake_receiver_delay_milliseconds, handshake_sender_delay_milliseconds;
        char identity_name[33];
        char identity_release[65];
        uint8_t padding[2];
        uint32_t reserved[2];
    } robotweax_srt_telemetry_peer_metadata_v1;

#define ROBOTWEAX_SRT_TELEMETRY_PEER_IDENTITY_NAME UINT32_C(1)
#define ROBOTWEAX_SRT_TELEMETRY_PEER_IDENTITY_RELEASE UINT32_C(2)

    /* Host label such as {"site", "studio-2"}. Keys: [A-Za-z_][A-Za-z0-9_]*,
     * at most 63 bytes. Values: printable ASCII, at most 255 bytes. Labels are
     * copied when the source is added. */
    typedef struct robotweax_srt_telemetry_label_v1
    {
        const char *key;
        const char *value;
    } robotweax_srt_telemetry_label_v1;

    /* What a source fills on each tick. The sampler zero-initializes it and
     * sets every struct_size/abi_version before the call. */
    typedef struct robotweax_srt_telemetry_source_output_v1
    {
        uint32_t struct_size;
        uint32_t abi_version;
        robotweax_srt_telemetry_raw_sample_v1 raw;
        robotweax_srt_telemetry_delta_v1 delta;
        /* Set has_ext to 1 when ext and ext_delta were filled. */
        uint32_t has_ext;
        /* Provider return code for diagnostics; 0 on success. */
        int32_t native_result;
        robotweax_srt_telemetry_ext_sample_v1 ext;
        robotweax_srt_telemetry_ext_delta_v1 ext_delta;
    } robotweax_srt_telemetry_source_output_v1;

    /* Fills one sample for the given timestamps. Any error other than OK is
     * reported through on_error and the tick continues with other sources.
     * The source's windows still advance, flagged WINDOW_SOURCE_ERROR, so an
     * outage shows up as flagged windows rather than as silence. on_error
     * fires at once for a new error code and at most once per second while
     * the same error repeats. */
    typedef robotweax_srt_telemetry_error (*robotweax_srt_telemetry_source_fn)(
        void *source_data, uint64_t observed_at_unix_nano, uint64_t sample_monotonic_nano,
        robotweax_srt_telemetry_source_output_v1 *output);

    typedef struct robotweax_srt_telemetry_source_config_v1
    {
        uint32_t struct_size;
        uint32_t abi_version;
        robotweax_srt_telemetry_source_fn sample;
        void *source_data;
        robotweax_srt_telemetry_endpoint_role role;
        uint32_t label_count;
        const robotweax_srt_telemetry_label_v1 *labels;
    } robotweax_srt_telemetry_source_config_v1;

    /* Passed to callbacks; pointers are valid only during the callback. */
    typedef struct robotweax_srt_telemetry_source_info_v1
    {
        uint64_t source_id;
        robotweax_srt_telemetry_endpoint_role role;
        uint32_t label_count;
        const robotweax_srt_telemetry_label_v1 *labels;
    } robotweax_srt_telemetry_source_info_v1;

    /* Callbacks run on the sampling thread (or inside sampler_tick) while the
     * sampler holds its internal lock. They must not call sampler functions
     * (such a call returns INVALID_STATE) and must not throw. Do not hold a
     * lock that a callback takes while calling remove_source, stop, tick or
     * destroy, or the two can deadlock. Any callback may be NULL. */
    typedef struct robotweax_srt_telemetry_sampler_callbacks_v1
    {
        void *user_data;
        void (*on_sample)(void *user_data, const robotweax_srt_telemetry_source_info_v1 *source,
                          const robotweax_srt_telemetry_source_output_v1 *output,
                          const robotweax_srt_telemetry_metric_sample_v1 *metrics);
        void (*on_window)(void *user_data, const robotweax_srt_telemetry_source_info_v1 *source,
                          const robotweax_srt_telemetry_window_summary_v1 *window);
        void (*on_error)(void *user_data, const robotweax_srt_telemetry_source_info_v1 *source,
                         robotweax_srt_telemetry_error error, int32_t native_result);
    } robotweax_srt_telemetry_sampler_callbacks_v1;

    typedef struct robotweax_srt_telemetry_sampler_config_v1
    {
        uint32_t struct_size;
        uint32_t abi_version;
        /* Period of the internal thread; also the windows' expected period. */
        uint64_t period_nano;
        robotweax_srt_telemetry_window_config_v1 windows;
        robotweax_srt_telemetry_sampler_callbacks_v1 callbacks;
    } robotweax_srt_telemetry_sampler_config_v1;

    typedef struct robotweax_srt_telemetry_sampler robotweax_srt_telemetry_sampler;

    /* 100 ms period, default windows, no callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_API void
    robotweax_srt_telemetry_sampler_config_default(robotweax_srt_telemetry_sampler_config_v1 *config);

    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_create(
        const robotweax_srt_telemetry_sampler_config_v1 *config,
        robotweax_srt_telemetry_sampler **sampler);

    /* Stops the thread if running, flushes every source's windows (PARTIAL)
     * and frees the sampler. Must not run concurrently with any other call on
     * the same sampler. A call from one of its own callbacks is ignored (the
     * sampler stays alive) because it would deadlock. */
    ROBOTWEAX_SRT_TELEMETRY_API void
    robotweax_srt_telemetry_sampler_destroy(robotweax_srt_telemetry_sampler *sampler);

    /* Thread-safe. The source is sampled from the next tick on. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_add_source(robotweax_srt_telemetry_sampler *sampler,
                                               const robotweax_srt_telemetry_source_config_v1 *source,
                                               uint64_t *source_id);

    /* Thread-safe. Waits for a running tick to finish, flushes the source's
     * windows (PARTIAL) and forgets it. After it returns the source callback
     * is never called again, so the host may destroy its SRT session and close
     * the socket. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_remove_source(robotweax_srt_telemetry_sampler *sampler,
                                                  uint64_t source_id);

    ROBOTWEAX_SRT_TELEMETRY_API size_t
    robotweax_srt_telemetry_sampler_source_count(robotweax_srt_telemetry_sampler *sampler);

    /* Samples every source once with the given timestamps. For hosts with
     * their own loop and for tests. INVALID_STATE while the thread runs. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_tick(robotweax_srt_telemetry_sampler *sampler,
                                         uint64_t observed_at_unix_nano,
                                         uint64_t sample_monotonic_nano);

    /* Starts the sampling thread. Ticks are scheduled on the steady clock at
     * multiples of the period; when a tick overruns, missed ticks are skipped
     * (the windows then flag a sampling gap) rather than bunched together. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_start(robotweax_srt_telemetry_sampler *sampler);

    /* Stops and joins the thread. Windows stay open; a later start continues
     * them. Safe to call from several threads; only one joins, the others
     * return at once. start is refused (INVALID_STATE) until the join is
     * complete. Must not be called from a callback. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_stop(robotweax_srt_telemetry_sampler *sampler);

    /* ---------------------------------------------------- history, events */

    /* Keeps a ring of compact records per source, one per closed window of
     * the shortest configured window (1 s by default). 86,400 records hold
     * 24 h at 1 s, about 9.7 MB plus 1.66 MiB for the index. Applies to current and future
     * sources; calling it again resizes and clears every history. 0 turns
     * history off. A source's history is discarded when it is removed. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_enable_history(robotweax_srt_telemetry_sampler *sampler,
                                                   size_t records_per_source);

    /* Same reset and capacity semantics as enable_history. Pass 0 for
     * compact records only, 1 for the backlog index (enable_history default).
     * Applies to existing and future sources. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_enable_history_ex(robotweax_srt_telemetry_sampler *sampler,
                                                      size_t records_per_source, int index_backlog);

    /* Copies up to capacity records of one source whose window starts at or
     * after since_start_unix_nano, in the order the windows closed (time
     * order unless the wall clock stepped back). Pass 0 for everything.
     * Returns INVALID_STATE from the sampler's own callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_history_read(robotweax_srt_telemetry_sampler *sampler,
                                                 uint64_t source_id,
                                                 uint64_t since_start_unix_nano,
                                                 robotweax_srt_telemetry_compact_record_v1 *records,
                                                 size_t capacity, size_t *count);

    /* Queries the O(log W) (T, P, S, M) reflected send-buffer backlog
     * climb (milliseconds) across the most recent last_k_records closed history
     * windows of one source (pass 0 for all retained history). The first record
     * is the baseline. Values are rounded to milliseconds. Missing or invalid
     * values (outside 0..86400 seconds) end a run. Sampling gaps and counter
     * resets start new runs. Peak spans runs, queue describes the final run.
     * sample_count includes all requested records, including missing ones. Returns
     * NOT_FOUND when the source is unknown or indexing is disabled, and
     * INVALID_STATE from the sampler's own callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_history_backlog_peak(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id, size_t last_k_records,
        robotweax_srt_telemetry_queue_state_v1 *state);

    /* Creates the event journal (capacity events). The sampler then records
     * SOURCE_ADDED/REMOVED/FAILED/RECOVERED and, from the shortest window,
     * SAMPLING_GAP, CLOCK_STEP and COUNTER_RESET (once per episode). Calling
     * it again replaces the journal and drops its events; 0 turns it off.
     * Sequence numbers continue across replacement, so readers' cursors stay
     * valid. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_enable_journal(robotweax_srt_telemetry_sampler *sampler,
                                                   size_t capacity);

    /* Reads the sampler's journal like event_journal_read: events with a
     * sequence greater than after_sequence, oldest first. overwritten
     * (optional) receives how many events the full journal has dropped.
     * Safe from any thread, including callbacks; it does not take the
     * sampler lock. NOT_FOUND without a journal. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_journal_read(robotweax_srt_telemetry_sampler *sampler,
                                                 uint64_t after_sequence,
                                                 robotweax_srt_telemetry_event_v1 *events,
                                                 size_t capacity, size_t *count,
                                                 uint64_t *overwritten);

    /* Adds a host event, e.g. converted from the connection monitor. Safe
     * from any thread, including callbacks. NOT_FOUND without a journal. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_record_event(robotweax_srt_telemetry_sampler *sampler,
                                                 const robotweax_srt_telemetry_event_v1 *event);

    /* ------------------------------------------------------------- health */

    /* Called after a sample when a source's verdict, reason or advice changed.
     * Same rules as the other callbacks. */
    typedef void (*robotweax_srt_telemetry_health_callback)(
        void *user_data, const robotweax_srt_telemetry_source_info_v1 *source,
        const robotweax_srt_telemetry_health_status_v1 *status);

    /* Runs a health engine per source (current and future), with the default
     * health configuration for the source's role. Non-zero enables; zero
     * disables and discards the engines. With health on, verdict changes are
     * journaled (VERDICT_CHANGED) and the compact history records each
     * window's worst verdict. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_enable_health(robotweax_srt_telemetry_sampler *sampler,
                                                  int enabled);

    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_set_health_callback(
        robotweax_srt_telemetry_sampler *sampler, robotweax_srt_telemetry_health_callback callback,
        void *user_data);

    /* Overrides thresholds for every source of a role, current and future. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_set_health_thresholds(
        robotweax_srt_telemetry_sampler *sampler, robotweax_srt_telemetry_endpoint_role role,
        robotweax_srt_telemetry_health_indicator indicator, double watch, double at_risk, double failing);

    /* Connection state and settings for one source, e.g. from the public SRT
     * adapter's robotweax_srt_telemetry_public_srt_health_context. Kept
     * while health is disabled and applied when it is enabled. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_set_health_context(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        const robotweax_srt_telemetry_health_context_v1 *context);

    /* A connection group's paths for one source (the group's own), e.g. from
     * the embedding layer; NULL clears. Kept while health is disabled and
     * applied when it is enabled; see health_group_v1. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_set_health_group(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        const robotweax_srt_telemetry_health_group_v1 *group);

    /* The status after the source's latest sample. NOT_FOUND for an unknown
     * source; INVALID_STATE when health is off or from a callback. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_health_read(robotweax_srt_telemetry_sampler *sampler,
                                                uint64_t source_id,
                                                robotweax_srt_telemetry_health_status_v1 *status);

    /* --------------------------------------------------- snapshots, export */

    /* Copies up to capacity source IDs in ascending order; count receives
     * the number copied. BUFFER_TOO_SMALL when more sources exist. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_source_ids(
        robotweax_srt_telemetry_sampler *sampler, uint64_t *ids, size_t capacity, size_t *count);

    /* One label copied out of the sampler (NUL-terminated). */
    typedef struct robotweax_srt_telemetry_label_copy_v1
    {
        char key[ROBOTWEAX_SRT_TELEMETRY_LABEL_KEY_CAPACITY];
        char value[ROBOTWEAX_SRT_TELEMETRY_LABEL_VALUE_CAPACITY];
    } robotweax_srt_telemetry_label_copy_v1;

    /* A source's role (role may be NULL) and up to capacity of its labels,
     * in the order they were added; count receives the number copied. At
     * most ROBOTWEAX_SRT_TELEMETRY_MAX_LABELS labels exist, so a buffer of
     * that size always suffices. BUFFER_TOO_SMALL when more labels exist
     * (role and the copied labels are still filled, so capacity 0 reads the
     * role alone). NOT_FOUND for an unknown (or removed) source,
     * INVALID_STATE from a sampler callback (where source_info_v1 carries
     * them already); role is untouched on these errors. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_source_labels(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id, robotweax_srt_telemetry_endpoint_role *role,
        robotweax_srt_telemetry_label_copy_v1 *labels, size_t capacity, size_t *count);

    /* The latest closed window of a configured length (0: 10 s if
     * configured, otherwise the shortest). NOT_FOUND before the first one
     * closes; INVALID_ARGUMENT for a length that is not configured. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_window_read(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id, uint64_t window_nano,
        robotweax_srt_telemetry_window_summary_v1 *summary);

    /* The metrics of the latest successful sample. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_latest_metrics(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id, robotweax_srt_telemetry_metric_sample_v1 *metrics);

    /* Renders every source (labels, latest window, lifetime counters,
     * health) in one format; see srt_telemetry_export.h. State is copied
     * under the sampler lock; the writer runs after it is released, once,
     * and may call the sampler. Not from the sampler's own callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_render_to(
        robotweax_srt_telemetry_sampler *sampler, const robotweax_srt_telemetry_render_options_v1 *options,
        robotweax_srt_telemetry_render_writer writer, void *user_data);

    /* As render_to with format RENDER_OTLP_JSON, with resource attributes
     * (e.g. service.name, service.instance.id, deployment.environment). At
     * most 32; keys unique and non-empty; keys and values up to 255 bytes of
     * UTF-8 without control characters. Defaults for the keys not set:
     * service.name "srt-telemetry" and telemetry.sdk.name, .language and
     * .version. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_render_otlp_to(
        robotweax_srt_telemetry_sampler *sampler, const robotweax_srt_telemetry_render_options_v1 *options,
        const robotweax_srt_telemetry_label_v1 *resource_attributes, size_t resource_attribute_count,
        robotweax_srt_telemetry_render_writer writer, void *user_data);

    /* As render_to, into a buffer, NUL-terminated. length receives the
     * output length without the terminator; BUFFER_TOO_SMALL when it does
     * not fit (render again with at least length + 1 bytes; the size can
     * change between calls). */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_render(
        robotweax_srt_telemetry_sampler *sampler, const robotweax_srt_telemetry_render_options_v1 *options,
        char *buffer, size_t capacity, size_t *length);

    /* Copies validated metadata under the sampler lock; NULL clears it.
     * Must not be called from a sampler callback. Removal forgets metadata. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_set_rtt_metadata_v1(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        const robotweax_srt_telemetry_rtt_metadata_v1 *metadata);

    /* Copies validated instantaneous Standby RTT metadata; NULL clears.
     * Thread-safe, forbidden from sampler callbacks. Removal forgets it. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_set_standby_rtt_metadata_v1(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        const robotweax_srt_telemetry_standby_rtt_metadata_v1 *metadata);

    /* Copies the latest optional group observation; NULL clears. Thread-safe,
     * forbidden from sampler callbacks. Existing source/sample ABI unchanged. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_set_group_send_metadata_v1(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        const robotweax_srt_telemetry_group_send_metadata_v1 *metadata);

    /* Copies validated peer metadata (identity and admission handshake);
     * NULL clears. Thread-safe, forbidden from sampler callbacks. Removal
     * forgets it. Existing source/sample ABI unchanged. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_sampler_set_peer_metadata_v1(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        const robotweax_srt_telemetry_peer_metadata_v1 *metadata);

    /* Identity of a source's connection, for the JSON snapshot and the HTTP
     * history (additive fields of srt-telemetry.snapshot.v1).
     *
     * connection_seq: 0 when none was reported; otherwise it grows by one
     * with every new connection of the source, so a reader sees that a
     * source continued over a new connection.
     * session_ref: the host's session reference (as the 1alpha3 recording
     * header's sessionRef), 1-256 bytes of printable ASCII, NUL-terminated,
     * zero after the terminator; all zero when none. Never derived.
     * padding and reserved must be zero. */
#define ROBOTWEAX_SRT_TELEMETRY_SOURCE_SESSION_REF_CAPACITY 256u
    typedef struct robotweax_srt_telemetry_source_identity_v1
    {
        uint32_t struct_size, abi_version;
        uint64_t connection_seq;
        char session_ref[ROBOTWEAX_SRT_TELEMETRY_SOURCE_SESSION_REF_CAPACITY + 1];
        uint8_t padding[7];
        uint32_t reserved[2];
    } robotweax_srt_telemetry_source_identity_v1;

    /* Copies a source's connection identity; NULL clears connection_seq and
     * session_ref. binding_ref (identity v2) is left unchanged either way.
     * Thread-safe, forbidden from sampler callbacks. Removal forgets it. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_set_source_identity_v1(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        const robotweax_srt_telemetry_source_identity_v1 *identity);

    /* The identity last set for the source (all zero when none). Thread-safe,
     * forbidden from sampler callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_source_identity_v1(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        robotweax_srt_telemetry_source_identity_v1 *identity);

    /* Version 2 of the connection identity adds binding_ref: the reference
     * that binds the connection to a route receiver (control plane CP-C1 r14
     * erratum E-5). It is an opaque identifier, never a credential, with the
     * same grammar as session_ref: 1-256 bytes of printable ASCII,
     * NUL-terminated, zero after the terminator; all zero when none. Never
     * derived. Every telemetry reader sees it (JSON snapshot, HTTP history);
     * it is not exported to Prometheus or OTLP.
     *
     * The v1 functions keep working: a v1 set, also one that clears with
     * NULL, leaves binding_ref unchanged. A v2 set replaces all three
     * values; NULL clears all of them. A host that sets bindings sets the
     * identity with v2 at every new connection (or clears it), or the
     * previous connection's binding stays current. padding and reserved
     * must be zero. */
#define ROBOTWEAX_SRT_TELEMETRY_SOURCE_BINDING_REF_CAPACITY 256u
    typedef struct robotweax_srt_telemetry_source_identity_v2
    {
        uint32_t struct_size, abi_version;
        uint64_t connection_seq;
        char session_ref[ROBOTWEAX_SRT_TELEMETRY_SOURCE_SESSION_REF_CAPACITY + 1];
        char binding_ref[ROBOTWEAX_SRT_TELEMETRY_SOURCE_BINDING_REF_CAPACITY + 1];
        uint8_t padding[6];
        uint32_t reserved[2];
    } robotweax_srt_telemetry_source_identity_v2;

    /* Copies a source's connection identity including binding_ref; NULL
     * clears it all. Thread-safe, forbidden from sampler callbacks. Removal
     * forgets it. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_set_source_identity_v2(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        const robotweax_srt_telemetry_source_identity_v2 *identity);

    /* The identity last set for the source, including binding_ref (all zero
     * when none). Thread-safe, forbidden from sampler callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_source_identity_v2(
        robotweax_srt_telemetry_sampler *sampler, uint64_t source_id,
        robotweax_srt_telemetry_source_identity_v2 *identity);

    /* The process that observes the sources (as the 1alpha4 recording
     * header's observerNode and observerInstance), for the JSON snapshot and
     * the HTTP history. Exported only once a host sets it: it names the
     * deployment to every reader of those outputs.
     *
     * node, instance: 1-64 of [A-Za-z0-9_.-], not "null", NUL-terminated,
     * zero after the terminator; all zero when unknown. padding and reserved
     * must be zero. */
#define ROBOTWEAX_SRT_TELEMETRY_OBSERVER_CAPACITY 64u
    typedef struct robotweax_srt_telemetry_observer_v1
    {
        uint32_t struct_size, abi_version;
        char node[ROBOTWEAX_SRT_TELEMETRY_OBSERVER_CAPACITY + 1];
        char instance[ROBOTWEAX_SRT_TELEMETRY_OBSERVER_CAPACITY + 1];
        uint8_t padding[6];
        uint32_t reserved[2];
    } robotweax_srt_telemetry_observer_v1;

    /* Exports this observer from now on; NULL stops exporting it.
     * Thread-safe, forbidden from sampler callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_set_observer_v1(
        robotweax_srt_telemetry_sampler *sampler, const robotweax_srt_telemetry_observer_v1 *observer);

    /* The exported observer; NOT_FOUND when none is exported. Thread-safe,
     * forbidden from sampler callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_API robotweax_srt_telemetry_error robotweax_srt_telemetry_sampler_observer_v1(
        robotweax_srt_telemetry_sampler *sampler, robotweax_srt_telemetry_observer_v1 *observer);

#ifdef __cplusplus
}
#endif

#endif
