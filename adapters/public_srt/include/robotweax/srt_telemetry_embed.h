#ifndef ROBOTWEAX_SRT_TELEMETRY_EMBED_H
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_H

/* Embedding SRT Telemetry in an SRT application with a handful of lines
 * (library RobotweaxSRTTelemetry::embed). One object runs everything a host
 * would otherwise wire up itself: the sampler with health, history and event
 * journal, the HTTP server with the built-in dashboard, /metrics and the API,
 * an optional OTLP exporter, and per socket the statistics session and the
 * connection monitor (connection state, settings and events).
 *
 *   #include <robotweax/srt_telemetry_public_srt_host.h> // in a file using srt.h
 *
 *   robotweax_srt_telemetry_embed *telemetry = NULL;
 *   robotweax_srt_telemetry_host_embed_start("0.0.0.0:9810,token_file=/etc/srt/token", "my-app",
 *                                            &telemetry);
 *   ...
 *   robotweax_srt_telemetry_embed_attach(telemetry, socket, ROBOTWEAX_SRT_TELEMETRY_ENDPOINT_ROLE_SENDER,
 *                                        NULL, 0);                 // once the socket is set up
 *   robotweax_srt_telemetry_embed_detach(telemetry, socket);     // before srt_close(socket)
 *   ...
 *   robotweax_srt_telemetry_embed_stop(telemetry);
 *
 * attach, detach and stop accept a NULL embed and then do nothing, so a host
 * can call them whether or not telemetry was enabled.
 *
 * A detached socket stays on the dashboard as "connection lost" (Failing)
 * for linger_seconds, then disappears. A socket attached during the linger
 * with the same role and labels continues that source (one row, continuous
 * history): a reconnection, or the next attempt while the peer is down.
 * Hosts with several simultaneous connections of one role should label
 * them apart (e.g. by stream), or two peers can share a row.
 * See docs/architecture/embedding.md. */

#include <robotweax/srt_telemetry_public_srt.h>
#include <robotweax/srt_telemetry_public_srt_connection.h>
#include <robotweax/srt_telemetry_public_srt_group.h>

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#if defined(ROBOTWEAX_SRT_TELEMETRY_EMBED_SHARED)
#if defined(ROBOTWEAX_SRT_TELEMETRY_EMBED_BUILDING)
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_API __declspec(dllexport)
#else
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_API __declspec(dllimport)
#endif
#else
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_API
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_API __attribute__((visibility("default")))
#else
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

#define ROBOTWEAX_SRT_TELEMETRY_EMBED_TEXT_CAPACITY 256u
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_SHORT_TEXT_CAPACITY 64u
/* Host labels (embed config and attach together); the embed adds stream
 * (from name), provider and, when captured, stream_id, and for connection
 * groups group and path, within the sampler's 10 labels. */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_MAX_HOST_LABELS 5u

/* embed_config_v1.recording_schema */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA1 1u
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA2 2u
/* 1alpha2 plus what pairs both ends of a session (srt_telemetry#57). */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA3 3u
/* 1alpha3 plus the observer node and instance (srt_telemetry#60). */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA4 4u
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA5 5u

/* embed_config_v1.flags */
/* No HTTP server (OTLP only, or a host that serves the sampler itself). */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_NO_HTTP UINT32_C(1)
/* HTTP server without the built-in dashboard (/metrics and the API only). */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_NO_UI UINT32_C(2)
/* Read SRTO_STREAMID and label each source with it (stream_id). Stream IDs
 * can identify customers or channels, so this is off by default. */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_STREAM_ID_LABEL UINT32_C(4)

    typedef struct robotweax_srt_telemetry_embed_config_v1
    {
        uint32_t struct_size;
        uint32_t abi_version;
        /* The host's SRT library: robotweax_srt_telemetry_host_embed_functions
         * (srt_telemetry_public_srt_host.h) fills these from srt.h. */
        robotweax_srt_telemetry_provider provider;
        uint32_t flags;
        robotweax_srt_telemetry_public_srt_bistats_fn bistats;
        robotweax_srt_telemetry_public_srt_getsockstate_fn getsockstate;
        robotweax_srt_telemetry_public_srt_getrejectreason_fn getrejectreason;
        robotweax_srt_telemetry_public_srt_getsockflag_fn getsockflag;
        /* HTTP server: numeric address, default "127.0.0.1"; port default
         * 9810, 0 picks a free one (embed_http_port). */
        char bind_address[ROBOTWEAX_SRT_TELEMETRY_EMBED_TEXT_CAPACITY];
        uint16_t port;
        uint16_t reserved;
        /* Optional bearer token and allowed host names, as in
         * http_server_config_v1. Without a token, a server bound to every
         * interface answers only requests addressed by IP literal, localhost
         * or one of allowed_hosts. */
        char bearer_token[ROBOTWEAX_SRT_TELEMETRY_EMBED_TEXT_CAPACITY];
        char allowed_hosts[ROBOTWEAX_SRT_TELEMETRY_EMBED_TEXT_CAPACITY];
        /* OTLP/HTTP endpoint, e.g. "http://127.0.0.1:4318"; empty: no OTLP. */
        char otlp_endpoint[ROBOTWEAX_SRT_TELEMETRY_EMBED_TEXT_CAPACITY];
        /* OTLP export interval, default 10000 ms. */
        uint32_t otlp_interval_ms;
        /* History kept per source, default 3600 s (0: none). */
        uint32_t history_seconds;
        /* Event journal entries, default 4096 (0: none). */
        uint32_t journal_capacity;
        /* How long a detached socket stays as "connection lost", default
         * 60 s (0: removed at once). */
        uint32_t linger_seconds;
        /* OTLP service.name, e.g. "srt-live-transmit"; empty: "srt-telemetry". */
        char service_name[ROBOTWEAX_SRT_TELEMETRY_EMBED_TEXT_CAPACITY];
        /* When set, every source gets the label stream=<name> (unless the
         * host labels it otherwise): the name operators know the stream by,
         * e.g. "cam-2". Printable ASCII. */
        char name[ROBOTWEAX_SRT_TELEMETRY_EMBED_TEXT_CAPACITY];
        /* Labels for every source, e.g. {"site", "studio-2"}; copied at
         * start. */
        const robotweax_srt_telemetry_label_v1 *labels;
        size_t label_count;
        /* Recordings (docs/architecture/embedding.md#recordings): when set,
         * an existing, writable directory. Every source keeps its 100 ms
         * samples in a ring of recording_seconds and is written there as one
         * versioned JSONL recording (the bounded recorder's format) by a
         * writer thread when its socket is detached, when it is removed and
         * at stop, which waits for the writes. Empty: no recordings. */
        char recording_directory[ROBOTWEAX_SRT_TELEMETRY_EMBED_TEXT_CAPACITY];
        /* Ring length per source, default 600 s (0 also means 600), at most
         * 36000 s; 488 bytes per sample, allocated at attach. The oldest
         * samples are overwritten and counted in the recording header. */
        uint32_t recording_seconds;
        /* Recording schema: 0 or ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA2
         * (default): the group type and row, each member's state per sample
         * and the health transitions (docs/architecture/embedding.md#recordings),
         * read by SRT Doctor from rule set 0.1.11. Or
         * ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA1 for a reader that
         * accepts only 1alpha1 (the default before srt_telemetry#47 closed).
         * ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA3 adds each sample's
         * connection age, the connection start, the session reference
         * (embed_set_session_ref), group IDs and negotiated path labels: what
         * pairs the two ends' recordings of one session.
         * ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA4 adds the observer
         * that wrote the recording (embed_set_observer_v1).
         * ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_1ALPHA5 adds the recorder
         * epoch (recordingId, firstSampleOrdinal) and the route receiver
         * binding (embed_set_binding_ref) as it was when the recording
         * started: a binding that changes or is cleared on a source that has
         * recorded samples finishes that recording (written as final) and
         * starts the next, so one recording never mixes bindings. Only for a
         * reader that accepts 1alpha5. */
        uint32_t recording_schema;
        /* Recording header metadata, printable ASCII: the SRT library version
         * (robotweax_srt_telemetry_host_embed_functions fills it from srt.h)
         * and its source revision, e.g. a commit. Empty: "unknown". */
        char provider_version[ROBOTWEAX_SRT_TELEMETRY_EMBED_SHORT_TEXT_CAPACITY];
        char provider_revision[ROBOTWEAX_SRT_TELEMETRY_EMBED_SHORT_TEXT_CAPACITY];
        /* Needed only for connection groups (embed_attach_group);
         * robotweax_srt_telemetry_host_embed_functions fills them. */
        robotweax_srt_telemetry_public_srt_group_data_fn group_data;
        robotweax_srt_telemetry_public_srt_getsockname_fn getsockname;
        /* Optional, Robotweax SRT with negotiated path labels (SRT protocol
         * PR #298): robotweax_srt_group_path_data_v1 of the same library as
         * the functions above. Set, a group path is named from the caller's
         * negotiated label ("pathid-<hex>", the same on both sides) when the
         * host's path_name gives no name; the peers must enable labels
         * themselves (SRTO_ROBOTWEAX_PATHID). NULL: host name, token,
         * addresses. Only with provider ROBOTWEAX_SRT, else embed_start
         * returns INVALID_ARGUMENT. robotweax_srt_telemetry_host_embed_path_data
         * (srt_telemetry_public_srt_host.h) fills it where srt.h has it. */
        robotweax_srt_telemetry_public_srt_group_path_data_v1_fn group_path_data;
    } robotweax_srt_telemetry_embed_config_v1;

    /* Defaults as above; the SRT functions are left NULL. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API void
    robotweax_srt_telemetry_embed_config_default(robotweax_srt_telemetry_embed_config_v1 *config);

    /* Applies a command-line style spec to a configuration:
     *
     *   [address:]port[,option...]    e.g. "9810", "0.0.0.0:9810", "[::]:9810,token_file=/run/token"
     *   off                            no HTTP server (with otlp=...)
     *
     * Options: name=NAME (stream label), token=T, token_file=PATH (first
     * line, trimmed), host=NAME (allowed host name; repeatable), otlp=URL,
     * otlp_interval_ms=N, history_s=N, linger_s=N, stream_id (label sources
     * with their stream ID), no_ui, jsonl=DIR (recordings), jsonl_s=N
     * (recording ring), jsonl_schema=1alpha1|1alpha2|1alpha3|1alpha4|1alpha5, provider_revision=REV.
     * A bare port binds 127.0.0.1, ":port" every interface; "off" needs
     * otlp= or jsonl=. INVALID_ARGUMENT names nothing; the spec
     * is short enough to check by eye. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_config_parse(robotweax_srt_telemetry_embed_config_v1 *config,
                                               const char *spec);

    typedef struct robotweax_srt_telemetry_embed robotweax_srt_telemetry_embed;

    /* Starts the sampling thread, the HTTP server and the OTLP exporter.
     * IO_FAILURE when the HTTP port cannot be bound. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_start(const robotweax_srt_telemetry_embed_config_v1 *config,
                                        robotweax_srt_telemetry_embed **embed);

    /* Monitors a socket from now on: call it once the socket is set up
     * (after srt_connect started or srt_accept returned); a connecting
     * socket shows as connecting (as lost when it continues a lost source,
     * until it connects). role: SENDER for a socket that sends
     * media, RECEIVER for one that receives it. labels (copied) describe it,
     * e.g. {"stream", "camera-2"}; the sampler's label rules apply, keys
     * unique also against the embed's labels. INVALID_STATE when the socket
     * is already attached. Thread-safe; NULL embed: OK, nothing done. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_attach(robotweax_srt_telemetry_embed *embed, int32_t socket,
                                         robotweax_srt_telemetry_endpoint_role role,
                                         const robotweax_srt_telemetry_label_v1 *labels, size_t label_count);

    /* A connection group (Broadcast or Main/Backup) to monitor; see
     * docs/architecture/embedding.md#connection-groups. */
    typedef struct robotweax_srt_telemetry_embed_group_v1
    {
        uint32_t struct_size;
        uint32_t abi_version;
        /* The group handle (srt_create_group, or srt_accept with
         * SRTO_GROUPCONNECT). */
        int32_t group;
        robotweax_srt_telemetry_endpoint_role role;
        /* GROUP_TYPE_BROADCAST or GROUP_TYPE_BACKUP. */
        uint32_t group_type;
        /* The paths the group is meant to have, at most 65535; fewer usable
         * paths read as lost redundancy (Watch, or At risk on the last one).
         * 0: the most paths seen usable at once since attach. */
        uint32_t expected_paths;
        /* As for embed_attach; copied. */
        const robotweax_srt_telemetry_label_v1 *labels;
        size_t label_count;
        /* Optional path names, as for the group session: called on the
         * embed's thread under its lock, so it must not call the embed. */
        robotweax_srt_telemetry_public_srt_path_name_fn path_name;
        void *path_name_user_data;
    } robotweax_srt_telemetry_embed_group_v1;

    /* Zeroes group and sets the sizes. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API void
    robotweax_srt_telemetry_embed_group_default(robotweax_srt_telemetry_embed_group_v1 *group);

    /* Monitors a connection group and its members from now on: one source
     * for the group (labels + group=<type>) and one per member path (also
     * path=<name>), sampled together in every tick. A member's verdict is
     * capped at Watch while another path is usable; a member that reconnects
     * on the same path continues that path's row. The group's own verdict
     * combines its counters, the carrying path's grade and its redundancy
     * (health_group_v1). Group events: member_added, member_removed and
     * active_member_changed on the group's source, member_state_changed on
     * the member's. Detach the group with embed_detach (its members go with
     * it) before closing it. INVALID_STATE when the handle is attached or
     * the embed has no group_data/getsockname. Thread-safe; NULL embed: OK. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_attach_group(robotweax_srt_telemetry_embed *embed,
                                               const robotweax_srt_telemetry_embed_group_v1 *group);

    /* Stops reading the socket; call it before srt_close. After it returns
     * the embed makes no further SRT calls on the socket, which stays on
     * the dashboard as lost for linger_seconds. NOT_FOUND for a socket that
     * is not attached. Thread-safe; NULL embed: OK. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_detach(robotweax_srt_telemetry_embed *embed, int32_t socket);

    /* The sampler, for hosts that want more (thresholds, callbacks,
     * rendering). Valid until stop. The embed ticks it: do not start, stop,
     * tick or destroy it, and do not call attach or detach from its
     * callbacks (they run on the embed's thread under its lock). */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_sampler *
    robotweax_srt_telemetry_embed_sampler(robotweax_srt_telemetry_embed *embed);

/* recording_event_v1.flags */
/* A new version of the file was written, synced, renamed into place and
 * its directory synced. */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_WRITTEN UINT32_C(1)
/* The source took no samples since its last written version, so the file
 * was left as it is (not rewritten). */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_UNCHANGED (UINT32_C(1) << 1)
/* The write failed (directory gone, disk full); the previous version, if
 * any, stays. If only syncing the directory failed, the new version is in
 * place but its rename may not survive a power loss; the next request for
 * the recording writes it again. */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_FAILED (UINT32_C(1) << 2)
/* The source never sampled (an attempt that never connected): no file. */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_EMPTY (UINT32_C(1) << 3)
/* The source is gone (removed after its linger, or at stop): the embed
 * never writes this file again. Set on exactly one event per recording
 * (none only if queueing the final request runs out of memory, which also
 * counts as a failed write). */
#define ROBOTWEAX_SRT_TELEMETRY_EMBED_RECORDING_FINAL (UINT32_C(1) << 4)

    /* One handled write request of a source's recording. */
    typedef struct robotweax_srt_telemetry_embed_recording_event_v1
    {
        uint32_t struct_size;
        uint32_t abi_version;
        uint64_t source_id;
        uint32_t flags;
        uint32_t reserved;
        /* Samples in the file (WRITTEN or UNCHANGED), else 0. */
        uint64_t record_count;
        /* The recording's file path; valid during the callback only. */
        const char *path;
    } robotweax_srt_telemetry_embed_recording_event_v1;

    /* Called on the embed's writer thread after each handled write, in
     * order per source; requests still waiting for the same recording are
     * merged into one write (and one event). It must return quickly and must
     * not call robotweax_srt_telemetry_embed_stop or
     * robotweax_srt_telemetry_embed_set_recording_callback; other embed calls
     * are allowed. Once stop has begun, attach and write_recording return
     * INVALID_STATE and detach does nothing (stop forgets every socket). */
    typedef void (*robotweax_srt_telemetry_embed_recording_callback)(
        void *user_data, const robotweax_srt_telemetry_embed_recording_event_v1 *event);

    /* Sets (NULL clears) the recording callback. When it returns, the
     * previous callback is not running and is not called again, so its
     * user data may be freed. Thread-safe; never from the callback itself
     * (it would wait for itself), nor while holding a lock the callback
     * takes. INVALID_ARGUMENT for a NULL embed. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_set_recording_callback(robotweax_srt_telemetry_embed *embed,
                                                         robotweax_srt_telemetry_embed_recording_callback callback,
                                                         void *user_data);

    /* Writes an attached socket's recording now, without ending its source:
     * the same file and format a detach writes, holding the samples so far.
     * For a group, the group's and every current member's recording (a
     * lingering former member was written when it left). The write runs on
     * the writer thread; the recording callback reports it (not FINAL,
     * unless it merged with the source's removal).
     * Later writes replace the file with longer versions. NOT_FOUND for a
     * socket that is not attached, INVALID_STATE without recordings
     * (recording_directory empty) or once stop has begun. Thread-safe; from
     * the recording callback too, not from sampler callbacks. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_write_recording(robotweax_srt_telemetry_embed *embed, int32_t socket);

    /* Recording file writes done and failed so far (either may be NULL); a
     * source is written at detach, at removal and at stop, and whenever
     * embed_write_recording asks. A write of a source without new samples
     * since its last version is skipped (UNCHANGED, not counted). A failed
     * write (directory gone, disk full) leaves the previous version; the
     * source's next write, if any, tries again. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API void
    robotweax_srt_telemetry_embed_recordings(robotweax_srt_telemetry_embed *embed, uint64_t *written,
                                             uint64_t *failed);

    /* The bound HTTP port, 0 without a server. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API uint16_t
    robotweax_srt_telemetry_embed_http_port(robotweax_srt_telemetry_embed *embed);

    /* Stops everything, writes every recording's final version and waits
     * for it, forgets every socket (the host still closes them) and frees
     * the embed. Must not overlap attach or detach on another thread.
     * NULL: nothing done. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API void robotweax_srt_telemetry_embed_stop(robotweax_srt_telemetry_embed *embed);

    /* Qualify and bind the optional local Backup sender getter. NULL disables
     * and clears observations; resets the comparison baseline, not SRT state.
     * Thread-safe, forbidden from embed/sampler callbacks. Library must remain
     * loaded. No existing configuration ABI or counter-activity meaning changes. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_set_group_send_state_v1(
        robotweax_srt_telemetry_embed *embed,
        robotweax_srt_telemetry_public_srt_group_send_state_v1_fn getter);

    /* Enable only after qualifying this optional getter in the selected SRT
     * build. Serializes with sampling; NULL disables and clears metadata.
     * Existing config/sample ABI layouts are unchanged. Do not call from
     * embedding or sampler callbacks; the selected library must remain loaded. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_set_rtt_data_v1(
        robotweax_srt_telemetry_embed *embed,
        robotweax_srt_telemetry_public_srt_rtt_data_v1_fn getter);

    /* Opt-in after qualifying the selected provider build. NULL disables and
     * clears all observations. Read-only member metadata, never DATA health.
     * Serializes with sampling; forbidden from embed/sampler callbacks.
     * The selected provider library must remain loaded. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_set_standby_rtt_data_v1(
        robotweax_srt_telemetry_embed *embed,
        robotweax_srt_telemetry_public_srt_standby_rtt_data_v1_fn getter);

    /* Peer identity (Robotweax SRT 0.3.0, SRTO_ROBOTWEAX_PEER_IDENTITY): the
     * implementation name and release each connected socket's peer reports
     * about itself, read once per socket after it connects (group members
     * each; a group handle has none) and shown as the snapshot's
     * peer.identity. A diagnostic claim, never authenticated. The peer only
     * advertises when its host enabled SRTO_ROBOTWEAX_IDENTITY_ADVERTISEMENT;
     * otherwise it reads unknown. NULL disables and clears. Must not run from
     * callbacks; the getter's library must stay loaded. See
     * robotweax_srt_telemetry_host_embed_peer_identity. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error robotweax_srt_telemetry_embed_set_peer_identity_v1(
        robotweax_srt_telemetry_embed *embed, robotweax_srt_telemetry_public_srt_peer_identity_v1_fn getter);

    /* Notes the handshake a caller offered, read in the host's
     * srt_listen_callback with SRTO_ROBOTWEAX_PEER_HANDSHAKE (Robotweax SRT
     * 0.3.0; SRT clears it when the callback returns). When the accepted
     * socket (or group member) with this ID is attached, its snapshot shows
     * it as peer.handshake: the caller's SRT version, raw flags and its own
     * configured latencies before negotiation. Safe to call from the listen
     * callback (it takes no lock a tick holds while calling SRT). A noted
     * handshake waits 60 s for its socket; at most 1024 wait. A snapshot
     * without a decoded HSREQ is ignored. The embed must outlive every
     * listen callback that can call this: close those listeners (or remove
     * the callback) before embed_stop. See
     * robotweax_srt_telemetry_host_embed_note_peer_handshake. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error robotweax_srt_telemetry_embed_note_peer_handshake_v1(
        robotweax_srt_telemetry_embed *embed, int32_t socket, const struct ROBOTWEAX_SRT_PeerHandshakeV1_ *handshake,
        size_t size);

    /* Sets the session reference of an attached socket or group (and its
     * members), written as sessionRef in its 1alpha3 recordings: an opaque
     * key both ends of the session agree on, so SRT Doctor can pair their
     * recordings. Printable ASCII, 1..256 bytes; prefer a digest to a raw
     * identifier (Doctor keeps only a digest). NULL clears it. It applies to
     * the whole recording, also samples taken before the call. In 1alpha3
     * each connection is its own recording: a socket or group attached
     * again (continuing a lingering source) starts without one. NOT_FOUND
     * for a socket that is not attached, INVALID_STATE once stop has begun.
     * Thread-safe. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_set_session_ref(robotweax_srt_telemetry_embed *embed, int32_t socket,
                                                 const char *session_ref);

    /* Sets the route receiver binding of an attached socket or group (and
     * its members): binding_ref in the JSON snapshot and the HTTP history,
     * for the control plane's binding of a connection to a route receiver
     * (CP-C1 r14 erratum E-5). Take it only from the control plane (for a
     * relay, the verified ticket or grant), never from what a peer sends.
     * It is an identifier, not a credential: every telemetry reader sees
     * it. It is not written to recordings, Prometheus or OTLP. Printable
     * ASCII, 1..256 bytes, refused rather than truncated; NULL clears it.
     * A socket or group attached again (continuing a lingering source)
     * starts without one, so set it at every admission. NOT_FOUND for a
     * socket that is not attached, INVALID_STATE once stop has begun.
     * Thread-safe. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_set_binding_ref(robotweax_srt_telemetry_embed *embed, int32_t socket,
                                                 const char *binding_ref);

    /* The connection_seq of an attached socket or group: how many times its
     * source has connected (a source continued over a new handle keeps
     * counting). It counts on the first poll that sees the connection, which
     * is attach itself for a socket already connected then (an accepted
     * socket), else a later tick; 0 before that. The snapshot and history
     * show the same value once the sampler has the new identity, which can
     * be a little later. For a host's own logs, such as a relay naming the
     * connection it replaced: read the old socket's value before detaching
     * it, since a detached socket is NOT_FOUND.
     * NOT_FOUND for a socket that is not attached (group members are not
     * attached on their own), INVALID_STATE once stop has begun,
     * INVALID_ARGUMENT for a NULL embed or output. Thread-safe. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_connection_seq(robotweax_srt_telemetry_embed *embed, int32_t socket,
                                                uint64_t *connection_seq);

    /* Notes the group ID a caller proposed, read in the host's
     * srt_listen_callback with SRTO_ROBOTWEAX_PEERGROUP (Robotweax SRT; SRT
     * offers it only there). The accepted group member with this socket ID,
     * and its group, record it as peerGroupId (1alpha3): the caller's
     * groupId, so the two ends' group recordings can be paired. Untrusted
     * metadata, never authorization. Same rules as note_peer_handshake_v1:
     * safe in the listen callback, waits 60 s for its socket, close the
     * listener before embed_stop. peer_group < 0, and a note for a socket
     * attached on its own (not as a group member), are ignored. See
     * robotweax_srt_telemetry_host_embed_note_peer_group. */
    /* Sets the observer written into every 1alpha4 recording started from
     * now on (a recording keeps the values it started with): node, the
     * deployment node the operator assigned to this host, and instance, this
     * process's incarnation. Each is 1..64 bytes of [A-Za-z0-9_.-], not the
     * word "null"; NULL means unknown (null in the header). Telemetry never
     * derives either itself. Set it before the first attach. It reaches the
     * snapshot and HTTP history only after embed_export_observer_v1. Refused values
     * change nothing (INVALID_ARGUMENT); INVALID_STATE once stop has begun.
     * Thread-safe. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_set_observer_v1(robotweax_srt_telemetry_embed *embed, const char *node,
                                                 const char *instance);

    /* enable 1: the JSON snapshot and the HTTP history also name the observer
     * (as set with embed_set_observer_v1, now or later; "observer":{node,
     * instance}); 0 (the default): "observer":null. Off by default because
     * it names the deployment to every reader of those outputs. The embed
     * owns the sampler's observer and source identities: a host's own
     * sampler_set_observer_v1 or sampler_set_source_identity_v1 on
     * embed_sampler is replaced by the embed's next change. Refused values
     * change nothing (INVALID_ARGUMENT); INVALID_STATE once stop has begun.
     * Thread-safe. */
    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_export_observer_v1(robotweax_srt_telemetry_embed *embed, uint32_t enable);

    ROBOTWEAX_SRT_TELEMETRY_EMBED_API robotweax_srt_telemetry_error
    robotweax_srt_telemetry_embed_note_peer_group_v1(robotweax_srt_telemetry_embed *embed, int32_t socket,
                                                    int32_t peer_group);

#ifdef __cplusplus
}
#endif

#endif
