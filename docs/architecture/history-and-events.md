# History and events

Two stores turn the sampler's output into something a dashboard can scroll
back through without a backend. Header: `robotweax/srt_telemetry_history.h`;
sampler integration in `robotweax/srt_telemetry_sampler.h`.

## Compact history

`compact_record_v1` stores one window of one socket in 112 bytes:

| Group | Fields |
| --- | --- |
| Identity | window start, window length, sample count, window quality flags, availability bits, worst health verdict and reason, connection-group bits |
| Throughput | unique sent, retransmitted and unique received bit/s (window rates); link capacity (mean) |
| Path | RTT mean and max |
| Margins | recovery headroom min and mean, send buffer max, receive buffer min, send buffer / drop threshold max, flight / flow window max |
| Counts (window totals) | sender loss, receiver loss, retransmitted, received retransmitted, sender drop, receiver drop, undecryptable, belated, FEC recovered, FEC unrecovered |

Floats keep about 7 significant digits; counts saturate at 2³² − 1.

The `group` field (`COMPACT_GROUP_*`) is 0 except for connection groups. A
group's own row sets `COMPACT_GROUP_ROW` with its usable and expected paths at
the window's end (6 bits each, saturating at 63). A member path sets
`COMPACT_GROUP_CAPPED` when its verdict was capped at Watch during the window,
and `COMPACT_GROUP_STANDBY` when it waited as standby at the window's end. The
HTTP history renders them as `group: {usable_paths, expected_paths}` or
`group: {capped, standby}`.

`sampler_enable_history(sampler, n)` keeps a ring of `n` records per source,
one per closed window of the shortest configured window (1 s by default).
`n = 86,400` holds 24 h at about 9.7 MB of records plus 1.66 MiB for
the backlog index per source. Use `sampler_enable_history_ex(sampler, n, 0)`
for compact history alone. Both calls clear the old history and apply to
current and future sources. The embedding (`history_s=N`) keeps compact
history only, because it offers no backlog-peak query.
`sampler_history_read(sampler, id, since, ...)` returns records in the order
their windows closed, which is time order unless the wall clock stepped back.
It cannot be called from the sampler's own callbacks (`INVALID_STATE`).
A source's history is discarded when it is removed. A host that re-adds a
socket after every reconnect should read the history out first if it wants
to keep it.

## How much did the sender buffer climb?

`sampler_history_backlog_peak(sampler, id, k, &state)` uses the last k closed
records (zero selects all retained records). Both providers use the same
availability bit and compact send-buffer maximum, rounded from seconds to
milliseconds. The first record establishes the baseline. The index reads
only the following k − 1 transitions, including after rollover. For example,
50, 320, 320 ms gives a peak climb of 270 ms across three records and zero
across the last two. The result measures change in window maxima, so it
cannot reconstruct absolute backlog or movement within an individual window.

A missing, nonfinite or out-of-range value (outside 0–86,400 seconds)
ends a run. A sampling gap or counter reset makes the current valid value
a new baseline. Peak is the largest climb within any continuous run. Queue
is the climb from the minimum in the last run, zero if the last record lacks
a valid value. Sample count includes missing records. For coverage checks
read the compact availability and quality flags. Indexing off returns
`NOT_FOUND`. Removing a source or resizing history clears the index.

This derived SDK query adds no fields to compact records or serialized reports.
The implementation is tested against the TPSM 1.1.0 mathematical model.
Its Lean proofs do not cover the sampler or C++ memory management.

## Event journal

`event_journal` is a bounded, thread-safe ring of `event_v1` entries:
timestamps, source ID, kind, severity, previous and current value, a
kind-specific code, and a short printable detail. Each accepted event gets the
next sequence number. A reader keeps the last sequence it has seen and asks for
anything after it, which is how a live UI will poll without missing or
repeating events. A cursor older than the oldest retained event reads from the
oldest one, and the overwritten count says how many were lost. When full, the
oldest events are overwritten and counted. Unknown kinds or severities are
rejected; the detail is kept up to its terminator, with control characters
replaced and the rest zeroed.

With `sampler_enable_journal(sampler, capacity)` the sampler keeps its own
journal, read with `sampler_journal_read` from any thread. Replacing or
re-enabling the journal drops its events but continues the sequence numbers,
so readers' cursors stay valid. The sampler records:

| Event | When | Severity |
| --- | --- | --- |
| `source_added` | a source is registered; detail lists its labels, code holds its role | info |
| `source_removed` | a source is removed | info |
| `source_failed` | a source starts failing, or fails with a different error; code holds the native result | error |
| `source_recovered` | a failed source has sampled without failure for 1 s | info |
| `sampling_gap`, `clock_step`, `counter_reset` | a window of the shortest length carries a flag the previous one did not; code holds the window start | warning |

Hosts add their own events with `sampler_record_event`, which is safe from any
thread, including callbacks. For connection changes, the adapter converts a
connection-monitor poll into events with
`robotweax_srt_telemetry_public_srt_connection_events`:

| Event | Values | Severity |
| --- | --- | --- |
| `connected` | previous / current socket state | info |
| `disconnected` | previous / current socket state | warning |
| `rejected` | current = `SRT_REJ_*` reason | error |
| `km_state_changed` | previous / current KM state | warning for no secret, bad secret or bad crypto mode, else info |
| `settings_changed` | code = changed settings fields | info |
| `peer_version_changed` | current = peer version | info |

The embed journals connection-group events (see
[connection groups](embedding.md#connection-groups)):

| Event | On | Values | Severity |
| --- | --- | --- | --- |
| `member_added` | group | code = member socket; detail `path=<name>` | info |
| `member_removed` | group | code = member socket; detail `path=<name>` | warning |
| `member_state_changed` | member | previous / current member state (`SRT_MEMBERSTATUS`); code = member socket; detail with the socket states | warning when broken or not connected, else info |
| `active_member_changed` | group | Backup: previous / current packet-counter-inferred member socket, detail `path=<a> -> <b>`; Broadcast: current = number of carrying paths, detail `carrying=<names>` | info |

Details are cut at 95 characters, so long path names (up to 159) and long
`carrying=` lists are shortened there; the member's row carries the full
name in its `path` label.

With health enabled, the sampler also journals `verdict_changed` (see
[Health engine](health-engine.md)), and each compact record carries the worst
verdict of its window with its reason.

Events describe episodes, not ticks:

- A failing source produces one `source_failed` and, once it has been healthy
  for a second, one `source_recovered`. A source that fails every other tick
  stays one open failure instead of filling the journal. Statistics that
  cannot be turned into metrics count as a failure too.
- A backward clock step flags two windows (the one it closes and the next) but
  produces one `clock_step`. A long overload produces one `sampling_gap`.
- Window events are stamped with the time the window closed, so they sort with
  the events around them.
- The interval that spans an outage shows as a `sampling_gap`, not as a clock
  step.

## Tests

- `robotweax_srt_telemetry_history_tests`: compact conversion (values,
  availability, saturation, 112-byte layout); journal ring (sequences,
  overwrite, read-after including stale cursors, kind and severity
  validation, detail truncation and zeroing, 4 concurrent writers); sampler
  history ring and time filter; source added/failed/recovered/removed, gap and
  host events; sequence continuity across journal replacement; a flapping
  source; a backward clock step. Also clean under TSan and ASan/UBSan.
- `robotweax_srt_telemetry_public_srt_connection_tests`: poll results converted
  to connected, KM warning, settings, disconnected and rejected events.
- `robotweax_srt_telemetry_public_srt_sampler_test` (live, each provider): the
  receiver's history holds its 500 ms records at about 3.3 Mbit/s. When the
  caller closes, the connection monitor's disconnect lands in the sampler
  journal next to both `source_added` events.

Group `active_member_changed` details begin with `inferred; authority=unavailable; `;
packet-counter inference does not prove a sender promotion. The UI labels these
events **Observed data path changed**. No event identifier or binary layout changes.
