#include "control_logic.h"
#include "motion_detector.h"
#include "telemetry_format.h"

#include <assert.h>
#include <math.h>
#include <string.h>

static void test_payload_builders(void)
{
    TelemetryData data = {
        .device_id = "rt-spark-01",
        .boot_id = "rt-spark-01-1a2b3c4d",
        .seq = 42,
        .uptime_ms = 210000,
        .actual_output = "OFF",
        .publish_lux = false,
        .environment = {
            .temperature_valid = true,
            .humidity_valid = true,
            .light_valid = true,
            .proximity_valid = true,
            .temperature_c = 24.75f,
            .humidity_pct = 51.25f,
            .light_raw = 512,
            .light_lux = 179.2f,
            .proximity_raw = 7,
        },
        .motion = {
            .valid = true,
            .accel_x_g = 0.012f,
            .accel_y_g = -0.004f,
            .accel_z_g = 0.998f,
            .gyro_x_dps = 0.15f,
            .gyro_y_dps = -0.08f,
            .gyro_z_dps = 0.03f,
            .pitch_deg = -0.69f,
            .roll_deg = -0.23f,
            .motion_event = true,
        },
    };
    char payload[1024];
    const int length = telemetry_format_json(payload, sizeof(payload), &data);
    assert(length > 0);
    assert((size_t)length == strlen(payload));
    assert(strstr(payload, "\"seq\":42") != NULL);
    assert(strstr(payload, "\"uptime_ms\":210000") != NULL);
    assert(strstr(payload, "\"temperature_c\":24.75") != NULL);
    assert(strstr(payload, "\"humidity_pct\":51.25") != NULL);
    assert(strstr(payload, "\"light_raw\":512") != NULL);
    assert(strstr(payload, "\"light_lux\":null") != NULL);
    assert(strstr(payload, "\"proximity_raw\":7") != NULL);
    assert(strstr(payload, "\"accel_x_g\":0.012") != NULL);
    assert(strstr(payload, "\"motion_event\":true") != NULL);
    assert(strstr(payload, "nan") == NULL);
    assert(strstr(payload, "inf") == NULL);

    TelemetryData verified_lux = data;
    verified_lux.publish_lux = true;
    assert(telemetry_format_json(payload, sizeof(payload), &verified_lux) > 0);
    assert(strstr(payload, "\"light_raw\":512") != NULL);
    assert(strstr(payload, "\"light_lux\":179.20") != NULL);

    TelemetryData empty = {
        .device_id = "rt-spark-01",
        .boot_id = "rt-spark-01-00000000",
        .seq = 0,
        .uptime_ms = 0,
        .actual_output = "UNKNOWN",
        .publish_lux = true,
    };
    assert(telemetry_format_json(payload, sizeof(payload), &empty) > 0);
    assert(strstr(payload, "\"temperature_c\":null") != NULL);
    assert(strstr(payload, "\"humidity_pct\":null") != NULL);
    assert(strstr(payload, "\"light_raw\":null") != NULL);
    assert(strstr(payload, "\"light_lux\":null") != NULL);
    assert(strstr(payload, "\"proximity_raw\":null") != NULL);
    assert(strstr(payload, "\"accel_z_g\":null") != NULL);
    assert(strstr(payload, "\"motion_event\":null") != NULL);
    assert(strstr(payload, "\"temperature_c\":0.00") == NULL);

    char tiny[16];
    assert(telemetry_format_json(tiny, sizeof(tiny), &data) == -1);

    assert(status_format_json(payload, sizeof(payload), "rt-spark-01", "online", true, true,
                              "OFF", "hardware_unverified") > 0);
    assert(strstr(payload, "\"fault_code\":\"hardware_unverified\"") != NULL);
    assert(status_format_json(payload, sizeof(payload), "rt-spark-01", "online", false, false,
                              "UNKNOWN", NULL) > 0);
    assert(strstr(payload, "fault_code") == NULL);

    assert(ack_format_json(payload, sizeof(payload), "rt-spark-01", "cmd-1", false, "OFF",
                           "queue_full") > 0);
    assert(strstr(payload, "\"accepted\":false") != NULL);
    assert(strstr(payload, "\"reason\":\"queue_full\"") != NULL);
}

static void test_boot_id_format(void)
{
    char identifier[32];
    assert(boot_id_format(identifier, sizeof(identifier), "rt-spark-01", 0x1a2b3c4dU) > 0);
    assert(strcmp(identifier, "rt-spark-01-1a2b3c4d") == 0);
    char tiny[4];
    assert(boot_id_format(tiny, sizeof(tiny), "rt-spark-01", 1U) == -1);
}

static void test_command_parser(void)
{
    IndicatorCommand parsed;
    const char *valid = "{\"command_id\":\"trial-01\",\"command\":\"ON\"}";
    assert(control_parse_command(valid, strlen(valid), &parsed) == COMMAND_PARSE_OK);
    assert(strcmp(parsed.command_id, "trial-01") == 0);
    assert(parsed.requested_state == INDICATOR_ON);
    const char *invalid_state = "{\"command\":\"BLINK\",\"command_id\":\"x\"}";
    const char *extra = "{\"command_id\":\"x\",\"command\":\"ON\",\"extra\":\"y\"}";
    assert(control_parse_command(invalid_state, strlen(invalid_state), &parsed) == COMMAND_PARSE_INVALID);
    assert(control_parse_command(extra, strlen(extra), &parsed) == COMMAND_PARSE_INVALID);
}

static void test_duplicate_and_local_toggle(void)
{
    assert(control_command_is_duplicate("cmd-1", "cmd-1"));
    assert(!control_command_is_duplicate("cmd-2", "cmd-1"));
    assert(control_button_toggle(INDICATOR_OFF) == INDICATOR_ON);
    assert(control_button_toggle(INDICATOR_ON) == INDICATOR_OFF);
}

static void test_motion_threshold_and_wraparound(void)
{
    MotionDetector detector;
    motion_detector_init(&detector, 0.2f, 15.0f, 200U, 500U);
    motion_detector_set_baseline(&detector, 0.0f, 179.0f);
    assert(!motion_detector_update(&detector, 0.0f, -179.0f, 0.05f, 100U));
    assert(!motion_detector_update(&detector, 0.0f, -179.0f, 0.25f, 200U));
    assert(motion_detector_update(&detector, 0.0f, -179.0f, 0.25f, 400U));
    assert(motion_detector_update(&detector, 0.0f, -179.0f, 0.0f, 500U));
    assert(motion_detector_update(&detector, 0.0f, -179.0f, 0.0f, 999U));
    assert(!motion_detector_update(&detector, 0.0f, -179.0f, 0.0f, 1000U));
    assert(!motion_detector_update(&detector, NAN, 0.0f, 0.0f, 1200U));
}

int main(void)
{
    test_command_parser();
    test_duplicate_and_local_toggle();
    test_motion_threshold_and_wraparound();
    test_payload_builders();
    test_boot_id_format();
    return 0;
}

