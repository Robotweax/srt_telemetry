#include <robotweax/srt_telemetry.h>
#include <robotweax/srt_telemetry_sampler.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

_Static_assert(sizeof(robotweax_srt_telemetry_group_send_metadata_v1) == 216,
               "group authority metadata ABI");
_Static_assert(offsetof(robotweax_srt_telemetry_group_send_metadata_v1, authority_revision) == 56,
               "group authority revision offset");
_Static_assert(sizeof(robotweax_srt_telemetry_standby_rtt_metadata_v1) == 64,
               "standby RTT metadata ABI");
_Static_assert(offsetof(robotweax_srt_telemetry_standby_rtt_metadata_v1, rtt_microseconds) == 24,
               "standby RTT offset");
_Static_assert(sizeof(robotweax_srt_telemetry_rtt_metadata_v1) == 64, "RTT metadata ABI");
_Static_assert(sizeof(robotweax_srt_telemetry_peer_metadata_v1) == 148, "peer metadata ABI");
_Static_assert(offsetof(robotweax_srt_telemetry_peer_metadata_v1, identity_name) == 40, "peer name offset");
_Static_assert(offsetof(robotweax_srt_telemetry_peer_metadata_v1, reserved) == 140, "peer reserved offset");
_Static_assert(sizeof(robotweax_srt_telemetry_source_identity_v1) == 288, "source identity ABI");
_Static_assert(offsetof(robotweax_srt_telemetry_source_identity_v1, session_ref) == 16, "session ref offset");
_Static_assert(offsetof(robotweax_srt_telemetry_source_identity_v1, reserved) == 280, "identity reserved offset");
_Static_assert(sizeof(robotweax_srt_telemetry_source_identity_v2) == 544, "source identity v2 ABI");
_Static_assert(offsetof(robotweax_srt_telemetry_source_identity_v2, session_ref) == 16, "v2 session ref offset");
_Static_assert(offsetof(robotweax_srt_telemetry_source_identity_v2, binding_ref) == 273, "v2 binding ref offset");
_Static_assert(offsetof(robotweax_srt_telemetry_source_identity_v2, reserved) == 536, "v2 identity reserved offset");
_Static_assert(sizeof(robotweax_srt_telemetry_observer_v1) == 152, "observer ABI");
_Static_assert(offsetof(robotweax_srt_telemetry_observer_v1, instance) == 73, "observer instance offset");
_Static_assert(offsetof(robotweax_srt_telemetry_observer_v1, reserved) == 144, "observer reserved offset");
_Static_assert(sizeof(robotweax_srt_telemetry_label_copy_v1) == 320, "label copy ABI");
_Static_assert(sizeof(robotweax_srt_telemetry_recorder_member_v1) == 24, "recorder member ABI");
_Static_assert(sizeof(robotweax_srt_telemetry_jsonl_export_v2_options) == 24, "JSONL v2 options ABI");
_Static_assert(sizeof(robotweax_srt_telemetry_recorder_connection_v1) == 24, "recorder connection ABI");
_Static_assert(offsetof(robotweax_srt_telemetry_jsonl_export_v3_options, path_label) == 24, "JSONL v3 label offset");
_Static_assert(offsetof(robotweax_srt_telemetry_jsonl_export_v3_options, group_id) == 56, "JSONL v3 group offset");
_Static_assert(offsetof(robotweax_srt_telemetry_jsonl_export_v3_options, reserved) == 64, "JSONL v3 reserved offset");
_Static_assert(offsetof(robotweax_srt_telemetry_jsonl_export_v3_options, session_ref) == 80,
               "JSONL v3 session reference offset");
_Static_assert(offsetof(robotweax_srt_telemetry_jsonl_export_v4_options, session_ref) ==
                   offsetof(robotweax_srt_telemetry_jsonl_export_v3_options, session_ref),
               "JSONL v4 options extend v3");
_Static_assert(offsetof(robotweax_srt_telemetry_jsonl_export_v5_options, observer_instance) ==
                   offsetof(robotweax_srt_telemetry_jsonl_export_v4_options, observer_instance),
               "JSONL v5 options extend v4");
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(robotweax_srt_telemetry_jsonl_export_v3_options) == 88, "JSONL v3 options ABI");
_Static_assert(sizeof(robotweax_srt_telemetry_jsonl_export_v4_options) == 104, "JSONL v4 options ABI");
_Static_assert(sizeof(robotweax_srt_telemetry_jsonl_export_v5_options) == 112, "JSONL v5 options ABI");
#endif
_Static_assert(offsetof(robotweax_srt_telemetry_rtt_metadata_v1, local_ackack_age_microseconds) ==
                   32,
               "RTT age offset");
_Static_assert(sizeof(robotweax_srt_telemetry_queue_state_v1) == 40, "queue state ABI");

static int accept_jsonl(void *user_data, const char *line, size_t line_size)
{
    size_t *line_count = (size_t *)user_data;
    if (line == NULL || line_size == 0 || line[line_size - 1] != '\n')
    {
        return 1;
    }
    *line_count += 1;
    return 0;
}

static int reject_jsonl(void *user_data, const char *line, size_t line_size)
{
    (void)user_data;
    (void)line;
    (void)line_size;
    return 1;
}

static int test_ext_from_c(void)
{
    robotweax_srt_telemetry_delta_engine *engine = NULL;
    robotweax_srt_telemetry_raw_sample_v1 raw;
    robotweax_srt_telemetry_ext_sample_v1 ext;
    robotweax_srt_telemetry_delta_v1 delta;
    robotweax_srt_telemetry_ext_delta_v1 ext_delta;
    int result = 0;

    memset(&raw, 0, sizeof(raw));
    memset(&ext, 0, sizeof(ext));
    memset(&delta, 0, sizeof(delta));
    memset(&ext_delta, 0, sizeof(ext_delta));
    raw.struct_size = sizeof(raw);
    raw.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    raw.provider = ROBOTWEAX_SRT_TELEMETRY_PROVIDER_HAIVISION_SRT;
    raw.sample_monotonic_nano = 1000;
    ext.struct_size = sizeof(ext);
    ext.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    ext.available_fields = ROBOTWEAX_SRT_TELEMETRY_EXT_FIELD_SENT_NAK_PACKET_TOTAL;
    ext.sent_nak_packet_total = 1;
    delta.struct_size = sizeof(delta);
    delta.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    ext_delta.struct_size = sizeof(ext_delta);
    ext_delta.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;

    if (robotweax_srt_telemetry_delta_engine_create(&engine) != ROBOTWEAX_SRT_TELEMETRY_OK)
    {
        return 20;
    }
    if (robotweax_srt_telemetry_delta_engine_update_ext(engine, &raw, &ext, &delta,
                                                        &ext_delta) != ROBOTWEAX_SRT_TELEMETRY_OK)
    {
        result = 21;
    }
    raw.sample_monotonic_nano = 2000;
    ext.sent_nak_packet_total = 4;
    if (result == 0 &&
        (robotweax_srt_telemetry_delta_engine_update_ext(engine, &raw, &ext, &delta,
                                                         &ext_delta) != ROBOTWEAX_SRT_TELEMETRY_OK ||
         ext_delta.sent_nak_packet_delta != 3 ||
         ext_delta.available_delta_fields != ROBOTWEAX_SRT_TELEMETRY_EXT_FIELD_SENT_NAK_PACKET_TOTAL))
    {
        result = 22;
    }
    robotweax_srt_telemetry_delta_engine_destroy(engine);
    return result;
}

int main(void)
{
    /* Every API enum is int-sized in C, as in C++ (ROBOTWEAX_SRT_TELEMETRY_ENUM_INT). */
    if (sizeof(robotweax_srt_telemetry_error) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_provider) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_endpoint_role) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_render_format) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_health_verdict) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_health_indicator) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_health_reason) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_health_knob) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_knob_direction) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_connection_condition) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_event_kind) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_event_severity) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_metric) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_metric_kind) != sizeof(int) ||
        sizeof(robotweax_srt_telemetry_queue_mode) != sizeof(int))
    {
        return 90;
    }

    robotweax_srt_telemetry_delta_engine *engine = NULL;
    if (strcmp(robotweax_srt_telemetry_version(), "0.1.0-alpha.0") != 0)
    {
        return 1;
    }
    if (strcmp(robotweax_srt_telemetry_error_string(ROBOTWEAX_SRT_TELEMETRY_SINK_FAILURE),
               "telemetry sink failure") != 0)
    {
        return 2;
    }
    if (robotweax_srt_telemetry_delta_engine_create(&engine) != ROBOTWEAX_SRT_TELEMETRY_OK)
    {
        return 3;
    }

    robotweax_srt_telemetry_raw_sample_v1 sample = {0};
    sample.struct_size = sizeof(sample);
    sample.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    sample.provider = ROBOTWEAX_SRT_TELEMETRY_PROVIDER_HAIVISION_SRT;
    sample.sample_monotonic_nano = UINT64_C(1);

    robotweax_srt_telemetry_delta_v1 delta = {0};
    delta.struct_size = sizeof(delta);
    delta.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    if (robotweax_srt_telemetry_delta_engine_update(engine, &sample, &delta) !=
        ROBOTWEAX_SRT_TELEMETRY_OK)
    {
        robotweax_srt_telemetry_delta_engine_destroy(engine);
        return 4;
    }
    if ((delta.quality_flags & ROBOTWEAX_SRT_TELEMETRY_QUALITY_FIRST_SAMPLE) == 0)
    {
        robotweax_srt_telemetry_delta_engine_destroy(engine);
        return 5;
    }

    robotweax_srt_telemetry_recorder *recorder = NULL;
    if (robotweax_srt_telemetry_recorder_create(2, &recorder) != ROBOTWEAX_SRT_TELEMETRY_OK)
    {
        robotweax_srt_telemetry_delta_engine_destroy(engine);
        return 6;
    }
    if (robotweax_srt_telemetry_recorder_push(recorder, &sample, &delta) !=
            ROBOTWEAX_SRT_TELEMETRY_OK ||
        robotweax_srt_telemetry_recorder_size(recorder) != 1)
    {
        robotweax_srt_telemetry_recorder_destroy(recorder);
        robotweax_srt_telemetry_delta_engine_destroy(engine);
        return 7;
    }

    robotweax_srt_telemetry_jsonl_export_config_v1 export_config = {0};
    export_config.struct_size = sizeof(export_config);
    export_config.abi_version = ROBOTWEAX_SRT_TELEMETRY_ABI_VERSION;
    export_config.stream_id = "c-api-sender";
    export_config.flow_id = "c-api-flow";
    export_config.provider_version = "1.5.5";
    export_config.provider_revision = "0123456789abcdef";
    export_config.build_profile = "release-test";
    export_config.role = ROBOTWEAX_SRT_TELEMETRY_ENDPOINT_ROLE_SENDER;
    export_config.configured_provider = ROBOTWEAX_SRT_TELEMETRY_PROVIDER_HAIVISION_SRT;
    size_t line_count = 0;
    if (robotweax_srt_telemetry_recorder_export_jsonl(recorder, &export_config, accept_jsonl,
                                                      &line_count) != ROBOTWEAX_SRT_TELEMETRY_OK ||
        line_count != 2)
    {
        robotweax_srt_telemetry_recorder_destroy(recorder);
        robotweax_srt_telemetry_delta_engine_destroy(engine);
        return 8;
    }
    if (robotweax_srt_telemetry_recorder_export_jsonl(recorder, &export_config, reject_jsonl,
                                                      NULL) != ROBOTWEAX_SRT_TELEMETRY_SINK_FAILURE)
    {
        robotweax_srt_telemetry_recorder_destroy(recorder);
        robotweax_srt_telemetry_delta_engine_destroy(engine);
        return 9;
    }

    export_config.flow_id = NULL;
    if (robotweax_srt_telemetry_recorder_export_jsonl(recorder, &export_config, accept_jsonl,
                                                      &line_count) !=
        ROBOTWEAX_SRT_TELEMETRY_INVALID_ARGUMENT)
    {
        robotweax_srt_telemetry_recorder_destroy(recorder);
        robotweax_srt_telemetry_delta_engine_destroy(engine);
        return 10;
    }
    export_config.flow_id = "c-api-flow";
    export_config.struct_size = sizeof(export_config) - 1;
    if (robotweax_srt_telemetry_recorder_export_jsonl(recorder, &export_config, accept_jsonl,
                                                      &line_count) !=
        ROBOTWEAX_SRT_TELEMETRY_ABI_MISMATCH)
    {
        robotweax_srt_telemetry_recorder_destroy(recorder);
        robotweax_srt_telemetry_delta_engine_destroy(engine);
        return 11;
    }

    robotweax_srt_telemetry_recorder_destroy(recorder);
    robotweax_srt_telemetry_delta_engine_destroy(engine);
    return test_ext_from_c();
}
