#include <robotweax/srt_telemetry_queue_window.h>
#include <robotweax/srt_telemetry_sampler.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

namespace
{

#define CHECK(cond)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            std::fprintf(stderr, "CHECK FAILED at %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (0)

robotweax_srt_telemetry_queue_state_v1 init_state()
{
    robotweax_srt_telemetry_queue_state_v1 st{};
    st.struct_size = sizeof(st);
    st.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    return st;
}

std::pair<std::int64_t, std::int64_t> scalar_fold(const std::vector<std::int64_t> &xs,
                                                   const std::size_t start, const std::size_t end)
{
    std::int64_t q = 0;
    std::int64_t peak = 0;
    for (std::size_t i = start; i < end; ++i)
    {
        q += xs[i];
        if (q < 0)
        {
            q = 0;
        }
        if (q > peak)
        {
            peak = q;
        }
    }
    return {q, peak};
}

std::uint64_t xorshift64(std::uint64_t &s)
{
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return s;
}

void test_lean_hand_checks_and_crossover()
{
    robotweax_srt_telemetry_queue_window *w = nullptr;
    CHECK(robotweax_srt_telemetry_queue_window_create(
              16, ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_AUTO, 0, &w) == ROBOTWEAX_SRT_TELEMETRY_OK);
    auto st = init_state();
    CHECK(robotweax_srt_telemetry_queue_window_query(w, &st) == ROBOTWEAX_SRT_TELEMETRY_OK);
    CHECK(st.active_mode == ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_SCALAR);
    robotweax_srt_telemetry_queue_window_destroy(w);

    CHECK(robotweax_srt_telemetry_queue_window_create(
              128, ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_AUTO, 0, &w) == ROBOTWEAX_SRT_TELEMETRY_OK);
    const std::int64_t seq[4] = {1, -1, 1, -1};
    for (auto x : seq)
    {
        CHECK(robotweax_srt_telemetry_queue_window_push(w, x, &st) == ROBOTWEAX_SRT_TELEMETRY_OK);
    }
    CHECK(st.active_mode == ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE);
    CHECK(st.queue == 0 && st.peak == 1 && st.sample_count == 4);

    /* Lean hand check: replace index 1 with +1 -> (2, 3). */
    CHECK(robotweax_srt_telemetry_queue_window_update(w, 1, 1, &st) == ROBOTWEAX_SRT_TELEMETRY_OK);
    CHECK(st.queue == 2 && st.peak == 3);

    /* Range [0, 2) is [1, 1] -> (2, 2). */
    CHECK(robotweax_srt_telemetry_queue_window_query_range(w, 0, 2, &st) ==
          ROBOTWEAX_SRT_TELEMETRY_OK);
    CHECK(st.queue == 2 && st.peak == 2 && st.sample_count == 2);

    /* Overflow rejection. */
    CHECK(robotweax_srt_telemetry_queue_window_push(w, std::numeric_limits<std::int64_t>::max(),
                                                    &st) ==
          ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT);
    robotweax_srt_telemetry_queue_window_destroy(w);
}

void test_differential_ring_and_ranges()
{
    std::uint64_t rng = 0x20270102ULL;
    const std::size_t caps[] = {1, 7, 8, 9, 63, 64, 65, 300};
    for (auto cap : caps)
    {
        robotweax_srt_telemetry_queue_window *w = nullptr;
        CHECK(robotweax_srt_telemetry_queue_window_create(
                  cap, ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_AUTO, 0, &w) ==
              ROBOTWEAX_SRT_TELEMETRY_OK);

        std::vector<std::int64_t> stream;
        const std::size_t steps = cap * 2 + 25;
        for (std::size_t s = 0; s < steps; ++s)
        {
            const auto d = static_cast<std::int64_t>(xorshift64(rng) % 41) - 20;
            stream.push_back(d);
            auto st = init_state();
            CHECK(robotweax_srt_telemetry_queue_window_push(w, d, &st) ==
                  ROBOTWEAX_SRT_TELEMETRY_OK);

            const auto active = std::min(stream.size(), cap);
            const auto base = stream.size() - active;
            const auto [eq, ep] = scalar_fold(stream, base, stream.size());
            CHECK(st.queue == eq && st.peak == ep && st.sample_count == active);

            /* Check recent and subrange queries */
            const auto k = active > 1 ? active / 2 : 1;
            CHECK(robotweax_srt_telemetry_queue_window_query_recent(w, k, &st) ==
                  ROBOTWEAX_SRT_TELEMETRY_OK);
            const auto [rq, rp] = scalar_fold(stream, stream.size() - k, stream.size());
            CHECK(st.queue == rq && st.peak == rp && st.sample_count == k);

            const auto a = static_cast<std::size_t>(xorshift64(rng) % active);
            const auto b = a + static_cast<std::size_t>(xorshift64(rng) % (active - a + 1));
            CHECK(robotweax_srt_telemetry_queue_window_query_range(w, a, b, &st) ==
                  ROBOTWEAX_SRT_TELEMETRY_OK);
            const auto [gq, gp] = scalar_fold(stream, base + a, base + b);
            CHECK(st.queue == gq && st.peak == gp && st.sample_count == (b - a));
        }

        /* Point correction in wrapped ring */
        const auto active = std::min(stream.size(), cap);
        const auto base = stream.size() - active;
        for (int u = 0; u < 10; ++u)
        {
            const auto idx = static_cast<std::size_t>(xorshift64(rng) % active);
            const auto nv = static_cast<std::int64_t>(xorshift64(rng) % 41) - 20;
            stream[base + idx] = nv;
            auto st = init_state();
            CHECK(robotweax_srt_telemetry_queue_window_update(w, idx, nv, &st) ==
                  ROBOTWEAX_SRT_TELEMETRY_OK);
            const auto [eq, ep] = scalar_fold(stream, base, stream.size());
            CHECK(st.queue == eq && st.peak == ep);
        }

        CHECK(robotweax_srt_telemetry_queue_window_reset(w) == ROBOTWEAX_SRT_TELEMETRY_OK);
        CHECK(robotweax_srt_telemetry_queue_window_size(w) == 0);
        robotweax_srt_telemetry_queue_window_destroy(w);
    }
}

struct MockBufferSource
{
    double send_buffer_seconds = 0.0;
    bool reset = false;
    bool gap = false;
};

robotweax_srt_telemetry_error mock_sample(void *source_data, const std::uint64_t observed_unix,
                                          const std::uint64_t mono,
                                          robotweax_srt_telemetry_source_output_v1 *out)
{
    auto *src = static_cast<MockBufferSource *>(source_data);
    out->raw.observed_at_unix_nano = observed_unix;
    out->raw.sample_monotonic_nano = mono;
    out->raw.provider = ROBOTWEAX_SRT_TELEMETRY_PROVIDER_ROBOTWEAX_SRT;
    out->raw.available_fields = src->send_buffer_seconds < 0
                                    ? 0 : ROBOTWEAX_SRT_TELEMETRY_FIELD_SEND_BUFFER_SECONDS;
    out->raw.send_buffer_seconds = src->send_buffer_seconds;
    out->delta.interval_nano = src->gap ? UINT64_C(3'000'000'000) : UINT64_C(1'000'000'000);
    out->delta.quality_flags = src->reset ? ROBOTWEAX_SRT_TELEMETRY_QUALITY_COUNTER_RESET : 0;
    return ROBOTWEAX_SRT_TELEMETRY_OK;
}

void test_sampler_history_backlog_integration()
{
    robotweax_srt_telemetry_sampler_config_v1 cfg{};
    robotweax_srt_telemetry_sampler_config_default(&cfg);
    cfg.period_nano = UINT64_C(1'000'000'000);
    cfg.windows.expected_period_nano = UINT64_C(1'000'000'000);
    cfg.windows.window_count = 1;
    cfg.windows.window_nano[0] = UINT64_C(1'000'000'000);
    cfg.windows.percentile_metrics = 0;

    robotweax_srt_telemetry_sampler *sampler = nullptr;
    CHECK(robotweax_srt_telemetry_sampler_create(&cfg, &sampler) == ROBOTWEAX_SRT_TELEMETRY_OK);

    /* 200-second history triggers TREE(leaf=8) automatically. */
    CHECK(robotweax_srt_telemetry_sampler_enable_history(sampler, 200) ==
          ROBOTWEAX_SRT_TELEMETRY_OK);

    MockBufferSource mock{};
    robotweax_srt_telemetry_source_config_v1 scfg{};
    scfg.struct_size = sizeof(scfg);
    scfg.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    scfg.sample = mock_sample;
    scfg.source_data = &mock;
    scfg.role = ROBOTWEAX_SRT_TELEMETRY_ENDPOINT_ROLE_SENDER;

    std::uint64_t sid = 0;
    CHECK(robotweax_srt_telemetry_sampler_add_source(sampler, &scfg, &sid) ==
          ROBOTWEAX_SRT_TELEMETRY_OK);

    /* Feed 250 seconds: burst to 0.850 s around t=20..30s (later rolls out of 200s window),
     * smaller burst to 0.320 s around t=220..225s, then drains back to 0.050 s. */
    const std::uint64_t base_unix = UINT64_C(1'800'000'000'000'000'000);
    for (std::uint64_t sec = 0; sec <= 250; ++sec)
    {
        if (sec >= 20 && sec <= 30)
        {
            mock.send_buffer_seconds = 0.050 + 0.080 * static_cast<double>(sec - 20); /* peak 0.850 s */
        }
        else if (sec >= 220 && sec <= 225)
        {
            mock.send_buffer_seconds = 0.050 + 0.054 * static_cast<double>(sec - 220); /* peak 0.320 s */
        }
        else
        {
            mock.send_buffer_seconds = 0.050;
        }
        CHECK(robotweax_srt_telemetry_sampler_tick(
                  sampler, base_unix + sec * UINT64_C(1'000'000'000),
                  (sec + 1) * UINT64_C(1'000'000'000)) == ROBOTWEAX_SRT_TELEMETRY_OK);
    }

    /* Full 200s window: early 850 ms burst rolled out; recent 270 ms climb remains (320 - 50). */
    auto st_all = init_state();
    CHECK(robotweax_srt_telemetry_sampler_history_backlog_peak(sampler, sid, 0, &st_all) ==
          ROBOTWEAX_SRT_TELEMETRY_OK);
    CHECK(st_all.active_mode == ROBOTWEAX_SRT_TELEMETRY_QUEUE_MODE_TREE);
    CHECK(st_all.sample_count == 200);
    CHECK(st_all.peak == 270);
    CHECK(st_all.queue == 0);

    /* Last 10 seconds (t=240..249): flat at 50 ms -> climb peak == 0. */
    auto st_10 = init_state();
    CHECK(robotweax_srt_telemetry_sampler_history_backlog_peak(sampler, sid, 10, &st_10) ==
          ROBOTWEAX_SRT_TELEMETRY_OK);
    CHECK(st_10.sample_count == 10);
    CHECK(st_10.peak == 0 && st_10.queue == 0);

    // Reconfigure an existing source. The first closed record after reset
    // belongs to the preceding tick, so first flush that tick.
    std::uint64_t clock = 251;
    auto tick = [&](double value) {
        mock.send_buffer_seconds = value;
        CHECK(robotweax_srt_telemetry_sampler_tick(
                  sampler, base_unix + clock * UINT64_C(1'000'000'000),
                  (clock + 1) * UINT64_C(1'000'000'000)) == ROBOTWEAX_SRT_TELEMETRY_OK);
        ++clock;
    };
    auto expect = [&](size_t k, size_t count, int64_t q, int64_t peak) {
        auto state = init_state();
        CHECK(robotweax_srt_telemetry_sampler_history_backlog_peak(sampler, sid, k, &state) ==
              ROBOTWEAX_SRT_TELEMETRY_OK);
        CHECK(state.sample_count == count && state.queue == q && state.peak == peak);
    };
    for (size_t capacity : {2u, 64u})
    {
        tick(0.050);
        CHECK(robotweax_srt_telemetry_sampler_enable_history(sampler, capacity) ==
              ROBOTWEAX_SRT_TELEMETRY_OK);
        expect(0, 0, 0, 0);
        tick(0.050);
        expect(0, 1, 0, 0);
        tick(0.320);
        expect(0, 2, 0, 0);
        tick(0.320);
        expect(1, 1, 0, 0);
        expect(2, 2, 270, 270);
        tick(0.320);
        expect(2, 2, 0, 0);
        if (capacity == 2)
        {
            expect(0, 2, 0, 0);
            CHECK(robotweax_srt_telemetry_sampler_history_backlog_peak(sampler, sid, 3, &st_all) ==
                  ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT);
        }
    }
    tick(0.010);
    tick(0.110);
    tick(-1.0); // missing field
    tick(0.500);
    expect(3, 3, 0, 100);
    tick(0.560);
    tick(0.560);
    expect(5, 5, 60, 100);
    expect(3, 3, 60, 60);

    for (bool reset : {true, false})
    {
        tick(0.010);
        tick(0.110);
        mock.reset = reset;
        mock.gap = !reset;
        tick(0.500);
        mock.reset = mock.gap = false;
        tick(0.560);
        tick(0.560);
        expect(4, 4, 60, 100);
        expect(2, 2, 60, 60);
    }

    CHECK(robotweax_srt_telemetry_sampler_enable_history_ex(sampler, 3, 2) ==
          ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT);
    CHECK(robotweax_srt_telemetry_sampler_enable_history_ex(sampler, 3, 0) ==
          ROBOTWEAX_SRT_TELEMETRY_OK);
    tick(0.100);
    robotweax_srt_telemetry_compact_record_v1 record{};
    size_t copied = 0;
    CHECK(robotweax_srt_telemetry_sampler_history_read(sampler, sid, 0, &record, 1, &copied) ==
          ROBOTWEAX_SRT_TELEMETRY_OK);
    CHECK(copied == 1);
    CHECK(robotweax_srt_telemetry_sampler_history_backlog_peak(sampler, sid, 0, &st_all) ==
          ROBOTWEAX_SRT_TELEMETRY_NOT_FOUND);
    std::uint64_t sid2 = 0;
    CHECK(robotweax_srt_telemetry_sampler_add_source(sampler, &scfg, &sid2) ==
          ROBOTWEAX_SRT_TELEMETRY_OK);
    CHECK(robotweax_srt_telemetry_sampler_history_backlog_peak(sampler, sid2, 0, &st_all) ==
          ROBOTWEAX_SRT_TELEMETRY_NOT_FOUND);

    /* Disabling history returns NOT_FOUND cleanly. */
    CHECK(robotweax_srt_telemetry_sampler_enable_history(sampler, 0) == ROBOTWEAX_SRT_TELEMETRY_OK);
    CHECK(robotweax_srt_telemetry_sampler_history_backlog_peak(sampler, sid, 0, &st_all) ==
          ROBOTWEAX_SRT_TELEMETRY_NOT_FOUND);

    robotweax_srt_telemetry_sampler_destroy(sampler);
}

} // namespace

int main()
{
    test_lean_hand_checks_and_crossover();
    test_differential_ring_and_ranges();
    test_sampler_history_backlog_integration();
    std::printf("srt_telemetry queue_window tests PASSED.\n");
    return 0;
}
