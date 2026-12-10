#include "telemetry_format.h"

#include <stdarg.h>
#include <stdio.h>

static bool append(char *buffer, size_t capacity, size_t *length, const char *format, ...)
{
    if (*length >= capacity) {
        return false;
    }
    va_list arguments;
    va_start(arguments, format);
    const int written = vsnprintf(buffer + *length, capacity - *length, format, arguments);
    va_end(arguments);
    if (written < 0 || (size_t)written >= capacity - *length) {
        return false;
    }
    *length += (size_t)written;
    return true;
}

static bool append_bool_field(char *buffer, size_t capacity, size_t *length,
                              bool valid, const char *name, bool value)
{
    return valid ? append(buffer, capacity, length, "\"%s\":%s", name, value ? "true" : "false")
                 : append(buffer, capacity, length, "\"%s\":null", name);
}

int telemetry_format_json(char *buffer, size_t capacity, const TelemetryData *data)
{
    if (buffer == NULL || capacity == 0U || data == NULL ||
        data->device_id == NULL || data->boot_id == NULL || data->actual_output == NULL) {
        return -1;
    }

    const TelemetryEnvironment *environment = &data->environment;
    const TelemetryMotion *motion = &data->motion;
    size_t length = 0U;

    bool ok = append(buffer, capacity, &length,
                     "{\"device_id\":\"%s\",\"boot_id\":\"%s\",\"seq\":%lu,\"uptime_ms\":%lu,",
                     data->device_id, data->boot_id,
                     (unsigned long)data->seq, (unsigned long)data->uptime_ms);

    ok = ok && (environment->temperature_valid
                    ? append(buffer, capacity, &length, "\"temperature_c\":%.2f,",
                             (double)environment->temperature_c)
                    : append(buffer, capacity, &length, "\"temperature_c\":null,"));
    ok = ok && (environment->humidity_valid
                    ? append(buffer, capacity, &length, "\"humidity_pct\":%.2f,",
                             (double)environment->humidity_pct)
                    : append(buffer, capacity, &length, "\"humidity_pct\":null,"));
    ok = ok && (environment->light_valid
                    ? append(buffer, capacity, &length, "\"light_raw\":%u,",
                             (unsigned)environment->light_raw)
                    : append(buffer, capacity, &length, "\"light_raw\":null,"));
    ok = ok && (environment->light_valid && data->publish_lux
                    ? append(buffer, capacity, &length, "\"light_lux\":%.2f,",
                             (double)environment->light_lux)
                    : append(buffer, capacity, &length, "\"light_lux\":null,"));
    ok = ok && (environment->proximity_valid
                    ? append(buffer, capacity, &length, "\"proximity_raw\":%u,",
                             (unsigned)environment->proximity_raw)
                    : append(buffer, capacity, &length, "\"proximity_raw\":null,"));

    ok = ok && (motion->valid
                    ? append(buffer, capacity, &length, "\"accel_x_g\":%.3f,",
                             (double)motion->accel_x_g)
                    : append(buffer, capacity, &length, "\"accel_x_g\":null,"));
    ok = ok && (motion->valid
                    ? append(buffer, capacity, &length, "\"accel_y_g\":%.3f,",
                             (double)motion->accel_y_g)
                    : append(buffer, capacity, &length, "\"accel_y_g\":null,"));
    ok = ok && (motion->valid
                    ? append(buffer, capacity, &length, "\"accel_z_g\":%.3f,",
                             (double)motion->accel_z_g)
                    : append(buffer, capacity, &length, "\"accel_z_g\":null,"));
    ok = ok && (motion->valid
                    ? append(buffer, capacity, &length, "\"gyro_x_dps\":%.2f,",
                             (double)motion->gyro_x_dps)
                    : append(buffer, capacity, &length, "\"gyro_x_dps\":null,"));
    ok = ok && (motion->valid
                    ? append(buffer, capacity, &length, "\"gyro_y_dps\":%.2f,",
                             (double)motion->gyro_y_dps)
                    : append(buffer, capacity, &length, "\"gyro_y_dps\":null,"));
    ok = ok && (motion->valid
                    ? append(buffer, capacity, &length, "\"gyro_z_dps\":%.2f,",
                             (double)motion->gyro_z_dps)
                    : append(buffer, capacity, &length, "\"gyro_z_dps\":null,"));
    ok = ok && (motion->valid
                    ? append(buffer, capacity, &length, "\"pitch_deg\":%.2f,",
                             (double)motion->pitch_deg)
                    : append(buffer, capacity, &length, "\"pitch_deg\":null,"));
    ok = ok && (motion->valid
                    ? append(buffer, capacity, &length, "\"roll_deg\":%.2f,",
                             (double)motion->roll_deg)
                    : append(buffer, capacity, &length, "\"roll_deg\":null,"));
    ok = ok && append_bool_field(buffer, capacity, &length, motion->valid,
                                 "motion_event", motion->motion_event);
    ok = ok && append(buffer, capacity, &length, ",\"actual_output\":\"%s\"}",
                      data->actual_output);

    return ok ? (int)length : -1;
}

int status_format_json(char *buffer, size_t capacity, const char *device_id,
                       const char *state, bool wifi_connected, bool mqtt_connected,
                       const char *actual_output, const char *fault_code)
{
    if (buffer == NULL || capacity == 0U || device_id == NULL ||
        state == NULL || actual_output == NULL) {
        return -1;
    }

    size_t length = 0U;
    bool ok = append(buffer, capacity, &length,
                     "{\"device_id\":\"%s\",\"state\":\"%s\","
                     "\"wifi_connected\":%s,\"mqtt_connected\":%s,\"actual_output\":\"%s\"",
                     device_id, state, wifi_connected ? "true" : "false",
                     mqtt_connected ? "true" : "false", actual_output);
    if (ok && fault_code != NULL) {
        ok = append(buffer, capacity, &length, ",\"fault_code\":\"%s\"", fault_code);
    }
    ok = ok && append(buffer, capacity, &length, "}");
    return ok ? (int)length : -1;
}

int ack_format_json(char *buffer, size_t capacity, const char *device_id,
                    const char *command_id, bool accepted, const char *actual_state,
                    const char *reason)
{
    if (buffer == NULL || capacity == 0U || device_id == NULL ||
        command_id == NULL || actual_state == NULL) {
        return -1;
    }

    size_t length = 0U;
    bool ok = append(buffer, capacity, &length,
                     "{\"device_id\":\"%s\",\"command_id\":\"%s\","
                     "\"accepted\":%s,\"actual_state\":\"%s\"",
                     device_id, command_id, accepted ? "true" : "false", actual_state);
    if (ok && reason != NULL) {
        ok = append(buffer, capacity, &length, ",\"reason\":\"%s\"", reason);
    }
    ok = ok && append(buffer, capacity, &length, "}");
    return ok ? (int)length : -1;
}

int boot_id_format(char *buffer, size_t capacity, const char *device_id, uint32_t entropy)
{
    if (buffer == NULL || capacity == 0U || device_id == NULL) {
        return -1;
    }
    const int written = snprintf(buffer, capacity, "%s-%08lx", device_id,
                                 (unsigned long)entropy);
    if (written < 0 || (size_t)written >= capacity) {
        return -1;
    }
    return written;
}
