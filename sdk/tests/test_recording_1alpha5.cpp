/* Recording schema 1alpha5: 1alpha4 plus the recorder epoch (recordingId,
 * firstSampleOrdinal) and the route receiver binding (bindingRef, CP-C1 r14
 * erratum E-5). With --jsonl DIR the test writes recordings with and without
 * a binding for test_recording_schema.py. */

#include <robotweax/srt_telemetry.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{
int failures = 0;

void check(const bool pass, const std::string &message)
{
    if (!pass)
    {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

std::string field(const std::string &line, const std::string &name)
{
    const auto key = "\"" + name + "\":";
    const auto at = line.find(key);
    if (at == std::string::npos)
        return "<absent>";
    const auto start = at + key.size();
    auto end = start;
    if (line[start] == '"')
        end = line.find('"', start + 1) + 1;
    else
        while (end < line.size() && line[end] != ',' && line[end] != '}')
            ++end;
    return line.substr(start, end - start);
}

int collect(void *user, const char *line, const std::size_t size)
{
    static_cast<std::vector<std::string> *>(user)->emplace_back(line, size);
    return 0;
}

constexpr std::uint64_t second = 1'000'000'000;

void push(robotweax_srt_telemetry_recorder *recorder, const std::uint64_t n)
{
    robotweax_srt_telemetry_raw_sample_v1 raw{};
    raw.struct_size = sizeof(raw);
    raw.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    raw.provider = ROBOTWEAX_SRT_TELEMETRY_PROVIDER_ROBOTWEAX_SRT;
    raw.observed_at_unix_nano = 1'800'000'000 * second + n * second / 10;
    raw.sample_monotonic_nano = 5 * second + n * second / 10;
    robotweax_srt_telemetry_delta_v1 delta{};
    delta.struct_size = sizeof(delta);
    delta.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    robotweax_srt_telemetry_recorder_connection_v1 connection{};
    connection.struct_size = sizeof(connection);
    connection.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    connection.available = 1;
    connection.connection_age_nano = second + n * second / 10;
    check(robotweax_srt_telemetry_recorder_push_sample_v1(recorder, &raw, &delta, nullptr, &connection) ==
              ROBOTWEAX_SRT_TELEMETRY_OK,
          "push");
}

robotweax_srt_telemetry_jsonl_export_v5_options options(const char *binding)
{
    robotweax_srt_telemetry_jsonl_export_v5_options o{};
    o.struct_size = sizeof(o);
    o.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    o.group_id = -1;
    o.peer_group_id = -1;
    o.session_ref = "sess-1";
    o.observer_node = "edge-fra-2";
    o.observer_instance = "4f1c0a9e7b2d4c31a0e9f8d7c6b5a493";
    o.binding_ref = binding;
    return o;
}

std::vector<std::string> export_v5(robotweax_srt_telemetry_recorder *recorder,
                                   const robotweax_srt_telemetry_jsonl_export_v5_options &o,
                                   robotweax_srt_telemetry_error *error = nullptr)
{
    robotweax_srt_telemetry_jsonl_export_config_v1 c{};
    c.struct_size = sizeof(c);
    c.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    c.stream_id = "cam-9";
    c.flow_id = "live/cam-9#7";
    c.provider_version = "0.3.1";
    c.provider_revision = "test";
    c.build_profile = "test";
    c.role = ROBOTWEAX_SRT_TELEMETRY_ENDPOINT_ROLE_RECEIVER;
    c.configured_provider = ROBOTWEAX_SRT_TELEMETRY_PROVIDER_ROBOTWEAX_SRT;
    std::vector<std::string> lines;
    const auto e = robotweax_srt_telemetry_recorder_export_jsonl_v5(recorder, &c, &o, collect, &lines);
    if (error != nullptr)
        *error = e;
    else
        check(e == ROBOTWEAX_SRT_TELEMETRY_OK, "export_jsonl_v5 succeeds");
    return lines;
}

bool epoch_like(const std::string &value)
{
    if (value.size() != 34 || value.front() != '"' || value.back() != '"')
        return false;
    for (std::size_t i = 1; i < 33; ++i)
        if (!((value[i] >= '0' && value[i] <= '9') || (value[i] >= 'a' && value[i] <= 'f')))
            return false;
    return true;
}

void write_file(const std::string &path, const std::vector<std::string> &lines)
{
    std::ofstream out(path, std::ios::binary);
    for (const auto &line : lines)
        out << line;
}
} // namespace

int main(int argc, char **argv)
{
    const std::string jsonl_dir = argc > 2 && std::string(argv[1]) == "--jsonl" ? argv[2] : "";
    robotweax_srt_telemetry_recorder *recorder = nullptr;
    check(robotweax_srt_telemetry_recorder_create(8, &recorder) == ROBOTWEAX_SRT_TELEMETRY_OK, "create");
    for (std::uint64_t n = 0; n < 3; ++n)
        push(recorder, n);

    /* The binding and the epoch, beside every 1alpha4 field. */
    auto lines = export_v5(recorder, options("br_0123456789abcdef0123456789abcdef"));
    const auto epoch = field(lines[0], "recordingId");
    check(lines.size() == 4 && field(lines[0], "schemaVersion") == "\"1alpha5\"" && epoch_like(epoch) &&
              field(lines[0], "firstSampleOrdinal") == "\"0\"" &&
              field(lines[0], "bindingRef") == "\"br_0123456789abcdef0123456789abcdef\"" &&
              field(lines[0], "observerNode") == "\"edge-fra-2\"" && field(lines[0], "sessionRef") == "\"sess-1\"" &&
              field(lines[0], "overwrittenCount") == "0" && field(lines[0], "connectedAtUnixNano") != "null",
          "1alpha5 header with a binding: " + lines[0]);
    check(field(lines[1], "schemaVersion") == "\"1alpha5\"" && field(lines[1], "connectionAgeNano") != "null" &&
              field(lines[1], "recordingId") == "<absent>" && field(lines[1], "bindingRef") == "<absent>",
          "1alpha5 samples are 1alpha4 samples; the header alone carries the new fields: " + lines[1]);
    if (!jsonl_dir.empty())
        write_file(jsonl_dir + "/binding.jsonl", lines);

    /* No binding: null. The epoch is the recorder's, the same on every export. */
    lines = export_v5(recorder, options(nullptr));
    check(field(lines[0], "bindingRef") == "null" && field(lines[0], "recordingId") == epoch,
          "no binding: null, same epoch: " + lines[0]);
    if (!jsonl_dir.empty())
        write_file(jsonl_dir + "/unbound.jsonl", lines);

    /* A full ring: the first kept sample's push number. */
    for (std::uint64_t n = 3; n < 11; ++n)
        push(recorder, n);
    lines = export_v5(recorder, options(nullptr));
    check(lines.size() == 9 && field(lines[0], "firstSampleOrdinal") == "\"3\"" &&
              field(lines[0], "overwrittenCount") == "3" && field(lines[0], "recordingId") == epoch,
          "first kept sample of a full ring: " + lines[0]);

    /* A clear starts a new epoch and counts from 0 again. */
    robotweax_srt_telemetry_recorder_clear(recorder);
    push(recorder, 0);
    lines = export_v5(recorder, options(nullptr));
    const auto cleared = field(lines[0], "recordingId");
    check(epoch_like(cleared) && cleared != epoch && field(lines[0], "firstSampleOrdinal") == "\"0\"",
          "a clear draws a new epoch: " + lines[0]);
    /* Two recorders never share an epoch. */
    robotweax_srt_telemetry_recorder *other = nullptr;
    check(robotweax_srt_telemetry_recorder_create(8, &other) == ROBOTWEAX_SRT_TELEMETRY_OK, "create other");
    push(other, 0);
    const auto other_lines = export_v5(other, options(nullptr));
    check(field(other_lines[0], "recordingId") != cleared && epoch_like(field(other_lines[0], "recordingId")),
          "another recorder has another epoch");
    robotweax_srt_telemetry_recorder_destroy(other);

    /* The binding is refused, never shortened: empty, a control byte, 257 bytes. */
    const std::string long_value(257, 'b');
    const std::string max_value(256, 'b');
    for (const char *bad : {"", "br\t1", "br\n1", long_value.c_str()})
    {
        robotweax_srt_telemetry_error error = ROBOTWEAX_SRT_TELEMETRY_OK;
        const auto out = export_v5(recorder, options(bad), &error);
        check(error == ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT && out.empty(),
              "binding refused: " + std::to_string(std::string(bad).size()) + " bytes");
    }
    robotweax_srt_telemetry_error error = ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT;
    lines = export_v5(recorder, options(max_value.c_str()), &error);
    check(error == ROBOTWEAX_SRT_TELEMETRY_OK && field(lines[0], "bindingRef") == "\"" + max_value + "\"",
          "256 bytes are accepted");
    lines = export_v5(recorder, options("br \"x\" \\ y"), &error);
    check(error == ROBOTWEAX_SRT_TELEMETRY_OK && lines[0].find("\"bindingRef\":\"br \\\"x\\\" \\\\ y\"") !=
                                                     std::string::npos,
          "a binding is JSON-escaped: " + lines[0]);
    /* The 1alpha4 rules still apply. */
    auto bad_observer = options(nullptr);
    bad_observer.observer_node = "null";
    static_cast<void>(export_v5(recorder, bad_observer, &error));
    check(error == ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT, "the observer grammar holds in 1alpha5");
    auto short_struct = options(nullptr);
    short_struct.struct_size = sizeof(robotweax_srt_telemetry_jsonl_export_v4_options);
    static_cast<void>(export_v5(recorder, short_struct, &error));
    check(error == ROBOTWEAX_SRT_TELEMETRY_ABI_MISMATCH, "v4 options passed as v5 are an ABI mismatch");
    /* Older exports are unchanged: no 1alpha5 field in a 1alpha4 header. */
    robotweax_srt_telemetry_jsonl_export_v4_options v4{};
    v4.struct_size = sizeof(v4);
    v4.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    v4.group_id = -1;
    v4.peer_group_id = -1;
    robotweax_srt_telemetry_jsonl_export_config_v1 c{};
    c.struct_size = sizeof(c);
    c.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    c.stream_id = c.flow_id = c.provider_version = c.provider_revision = c.build_profile = "x";
    c.role = ROBOTWEAX_SRT_TELEMETRY_ENDPOINT_ROLE_RECEIVER;
    c.configured_provider = ROBOTWEAX_SRT_TELEMETRY_PROVIDER_ROBOTWEAX_SRT;
    std::vector<std::string> old;
    check(robotweax_srt_telemetry_recorder_export_jsonl_v4(recorder, &c, &v4, collect, &old) ==
                  ROBOTWEAX_SRT_TELEMETRY_OK &&
              field(old[0], "recordingId") == "<absent>" && field(old[0], "bindingRef") == "<absent>",
          "a 1alpha4 header is unchanged");
    robotweax_srt_telemetry_recorder_destroy(recorder);

    if (failures != 0)
    {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "recording 1alpha5 tests passed\n";
    return 0;
}
