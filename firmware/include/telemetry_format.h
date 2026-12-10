#ifndef LABSENTINEL_TELEMETRY_FORMAT_H
#define LABSENTINEL_TELEMETRY_FORMAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Pure JSON builders for the MQTT contract. They are independent of HAL and
 * FreeRTOS so they can be compiled and checked on the host.
 *
 * A field is emitted as JSON null when its validity flag is false. A null is
 * an explicit "no verified value", never a fabricated zero reading.
 */

typedef struct {
    bool temperature_valid;
    bool humidity_valid;
    bool light_valid;
    bool proximity_valid;
    float temperature_c;
    float humidity_pct;
    uint16_t light_raw;
    float light_lux;
    uint16_t proximity_raw;
} TelemetryEnvironment;

typedef struct {
    bool valid;
    float accel_x_g;
    float accel_y_g;
    float accel_z_g;
    float gyro_x_dps;
    float gyro_y_dps;
    float gyro_z_dps;
    float pitch_deg;
    float roll_deg;
    bool motion_event;
} TelemetryMotion;

typedef struct {
    const char *device_id;
    const char *boot_id;
    uint32_t seq;
    uint32_t uptime_ms;
    TelemetryEnvironment environment;
    TelemetryMotion motion;
    const char *actual_output;
    /* False until the AP3216C lux conversion is verified on the board. */
    bool publish_lux;
} TelemetryData;

/* Return the payload length, or -1 when the buffer is too small. */
int telemetry_format_json(char *buffer, size_t capacity, const TelemetryData *data);
int status_format_json(char *buffer, size_t capacity, const char *device_id,
                       const char *state, bool wifi_connected, bool mqtt_connected,
                       const char *actual_output, const char *fault_code);
int ack_format_json(char *buffer, size_t capacity, const char *device_id,
                    const char *command_id, bool accepted, const char *actual_state,
                    const char *reason);

/* "<device_id>-<8 hex digits>"; -1 when the buffer is too small. */
int boot_id_format(char *buffer, size_t capacity, const char *device_id, uint32_t entropy);

#endif
