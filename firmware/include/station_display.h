#ifndef LABSENTINEL_STATION_DISPLAY_H
#define LABSENTINEL_STATION_DISPLAY_H

#include "sensor_port.h"

#include <stdbool.h>
#include <stdint.h>

#define DISPLAY_WIDTH 240U
#define DISPLAY_HEIGHT 240U

typedef struct {
    EnvironmentSample environment;
    MotionSample motion;
    bool environment_fresh;
    bool motion_fresh;
    bool wifi_connected;
    bool mqtt_connected;
    bool output_on;
    bool lux_verified;
    uint32_t audio_rms;
    uint32_t audio_peak;
    uint32_t audio_frequency_hz;
    char clock[12];
} StationDisplaySnapshot;

bool station_display_init(void);
bool station_display_is_ready(void);
void station_display_render(const StationDisplaySnapshot *snapshot);

#endif
