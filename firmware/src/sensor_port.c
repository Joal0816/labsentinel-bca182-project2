#include "sensor_port.h"
#include "sensors.h"

#include <math.h>
#include <string.h>

static bool s_initialized;

void sensor_port_init(void)
{
    if (!s_initialized) {
        sensors_init();
        s_initialized = true;
    }
}

bool sensor_port_read_environment(EnvironmentSample *sample)
{
    if (sample == NULL) return false;
    SensorSnapshot snapshot;
    if (!sensors_read_environment(&snapshot)) return false;

    sample->temperature_c = (float)snapshot.temperature_c_x10 / 10.0f;
    sample->humidity_pct = (float)snapshot.humidity_pct_x10 / 10.0f;
    sample->temperature_valid = snapshot.temperature_valid;
    sample->humidity_valid = snapshot.humidity_valid;
    return sample->temperature_valid || sample->humidity_valid;
}

bool sensor_port_read_optical(EnvironmentSample *sample)
{
    if (sample == NULL) return false;
    SensorSnapshot snapshot;
    if (!sensors_read_optical(&snapshot)) return false;

    sample->light_raw = snapshot.light_raw;
    sample->light_lux = (float)snapshot.light_lux_x10 / 10.0f;
    sample->proximity_raw = snapshot.proximity;
    sample->light_valid = snapshot.light_valid;
    sample->proximity_valid = snapshot.proximity_valid;
    return sample->light_valid || sample->proximity_valid;
}

bool sensor_port_read_motion(MotionSample *sample)
{
    if (sample == NULL) return false;
    SensorSnapshot snapshot;
    memset(sample, 0, sizeof(*sample));
    if (!sensors_read_motion(&snapshot)) return false;

    sample->accel_x_g = (float)snapshot.accel_raw[0] / 16384.0f;
    sample->accel_y_g = (float)snapshot.accel_raw[1] / 16384.0f;
    sample->accel_z_g = (float)snapshot.accel_raw[2] / 16384.0f;
    sample->gyro_x_dps = (float)snapshot.gyro_raw[0] / 131.0f;
    sample->gyro_y_dps = (float)snapshot.gyro_raw[1] / 131.0f;
    sample->gyro_z_dps = (float)snapshot.gyro_raw[2] / 131.0f;

    const float ax = sample->accel_x_g;
    const float ay = sample->accel_y_g;
    const float az = sample->accel_z_g;
    sample->pitch_deg = atan2f(-ax, sqrtf(ay * ay + az * az)) * 57.2957795f;
    sample->roll_deg = atan2f(ay, az) * 57.2957795f;

    const float magnitude = sqrtf(ax * ax + ay * ay + az * az);
    sample->dynamic_accel_rms_g = fabsf(magnitude - 1.0f);
    sample->motion_event = sample->dynamic_accel_rms_g > 0.20f;
    sample->valid = true;
    return true;
}
