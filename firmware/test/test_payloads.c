#include "telemetry_format.h"

#include <stdio.h>

/* Emits one payload per line for tools/check_payload_schema.py. */
int main(void)
{
    char buffer[1024];
    const TelemetryData telemetry = {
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
            .motion_event = false,
        },
    };
    int length = telemetry_format_json(buffer, sizeof(buffer), &telemetry);
    if (length < 0) return 1;
    printf("%s\n", buffer);

    TelemetryData verified = telemetry;
    verified.publish_lux = true;
    length = telemetry_format_json(buffer, sizeof(buffer), &verified);
    if (length < 0) return 1;
    printf("%s\n", buffer);

    length = status_format_json(buffer, sizeof(buffer), "rt-spark-01", "online",
                                true, true, "OFF", "hardware_unverified");
    if (length < 0) return 1;
    printf("%s\n", buffer);

    length = ack_format_json(buffer, sizeof(buffer), "rt-spark-01", "cmd-1",
                             true, "ON", NULL);
    if (length < 0) return 1;
    printf("%s\n", buffer);
    return 0;
}
