#include "app_tasks.h"

#include "FreeRTOS.h"
#include "boot_id.h"
#include "control_logic.h"
#include "diag.h"
#include "motion_detector.h"
#include "led_matrix.h"
#include "mqtt_client.h"
#include "queue.h"
#include "rw007.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif
#include "semphr.h"
#include "sensor_port.h"
#include "stm32f4xx_hal.h"
#include "telemetry_format.h"
#include "task.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    CONTROL_SOURCE_REMOTE = 0,
    CONTROL_SOURCE_LOCAL
} ControlSource;

typedef struct {
    IndicatorState requested_state;
    ControlSource source;
    char command_id[37];
} ControlEvent;

typedef struct {
    char command_id[37];
    bool accepted;
    IndicatorState actual_state;
} AckEvent;

typedef struct {
    uint32_t motion_heartbeats;
    uint32_t environment_heartbeats;
    uint32_t control_heartbeats;
    uint32_t communication_heartbeats;
    uint32_t sensor_faults;
    uint32_t command_rejections;
    uint32_t minimum_free_heap;
    UBaseType_t motion_stack_words;
    UBaseType_t environment_stack_words;
    UBaseType_t control_stack_words;
    UBaseType_t communication_stack_words;
} MonitorDiagnostics;

static QueueHandle_t control_queue;
static QueueHandle_t ack_queue;
static QueueHandle_t latest_environment;
static QueueHandle_t latest_motion;
static TaskHandle_t motion_handle;
static TaskHandle_t environment_handle;
static TaskHandle_t control_handle;
static TaskHandle_t communication_handle;
static TaskHandle_t health_handle;
static TaskHandle_t display_handle;
static volatile MonitorDiagnostics diagnostics = {0};
static volatile IndicatorState actual_indicator = INDICATOR_OFF;
static char last_command_id[37];

static const char *indicator_name(IndicatorState state)
{
    return state == INDICATOR_ON ? "ON" : "OFF";
}

static void publish_ack(const char *command_id, bool accepted,
                        IndicatorState state, const char *reason)
{
    if (command_id == NULL || command_id[0] == '\0') return;
    char payload[224];
    const int length = ack_format_json(payload, sizeof(payload), LABSENTINEL_DEVICE,
                                       command_id, accepted, indicator_name(state), reason);
    if (length > 0) {
        (void)mqtt_client_publish_topic_ex(MQTT_TOPIC_ACK, payload, (size_t)length,
                                           true, false);
    }
}

static void on_mqtt_command(const char *payload, size_t length)
{
    const LabsentinelEnqueueResult result =
        labsentinel_enqueue_remote_command(payload, length);
    if (result == LABSENTINEL_ENQUEUE_OK) return;

    IndicatorCommand parsed;
    if (control_parse_command(payload, length, &parsed) == COMMAND_PARSE_OK) {
        publish_ack(parsed.command_id, false, actual_indicator,
                    result == LABSENTINEL_ENQUEUE_FULL ? "queue_full" : "invalid");
    }
}

static void motion_task(void *argument)
{
    (void)argument;
    TickType_t wake = xTaskGetTickCount();
    MotionSample sample = {0};
    MotionDetector detector;
    motion_detector_init(&detector, 0.20f, 15.0f, 200U, 500U);
    for (;;) {
        if (sensor_port_read_motion(&sample) && sample.valid) {
            const uint32_t now_ms =
                (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
            sample.uptime_ms = now_ms;
            if (!detector.baseline_ready) {
                /* Learn the resting baseline only once the board is level
                 * and still, so a reset while being handled cannot stick. */
                if (sample.dynamic_accel_rms_g < 0.05f &&
                    fabsf(sample.pitch_deg) <= 10.0f &&
                    fabsf(sample.roll_deg) <= 10.0f) {
                    motion_detector_set_baseline(&detector, sample.pitch_deg,
                                                 sample.roll_deg);
                }
                sample.motion_event = false;
            } else {
                sample.motion_event = motion_detector_update(
                    &detector, sample.pitch_deg, sample.roll_deg,
                    sample.dynamic_accel_rms_g, now_ms);
            }
            (void)xQueueOverwrite(latest_motion, &sample);
        } else {
            /* Never leave an old sample looking current after a failed read. */
            MotionSample invalid = {0};
            invalid.uptime_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
            (void)xQueueOverwrite(latest_motion, &invalid);
            diagnostics.sensor_faults++;
        }
        diagnostics.motion_heartbeats++;
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(20U));
    }
}

static void display_task(void *argument)
{
    (void)argument;
    TickType_t wake = xTaskGetTickCount();
    uint8_t last_red = 0xFFU;
    uint8_t last_green = 0xFFU;
    uint8_t last_blue = 0xFFU;
    for (;;) {
        MotionSample motion = {0};
        (void)xQueuePeek(latest_motion, &motion, 0U);
        uint8_t red;
        uint8_t green;
        uint8_t blue;
        if (!mqtt_client_connected()) {
            red = 40U; green = 0U; blue = 0U;      /* offline */
        } else if (motion.valid && motion.motion_event) {
            red = 96U; green = 38U; blue = 0U;     /* motion */
        } else if (actual_indicator == INDICATOR_ON) {
            red = 0U; green = 16U; blue = 112U;    /* indicator ON */
        } else {
            red = 0U; green = 24U; blue = 0U;      /* online idle */
        }
        if (red != last_red || green != last_green || blue != last_blue) {
            led_matrix_show(red, green, blue);
            last_red = red;
            last_green = green;
            last_blue = blue;
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(250U));
    }
}

static void environment_task(void *argument)
{
    (void)argument;
    TickType_t wake = xTaskGetTickCount();
    uint32_t sequence = 0U;
    for (;;) {
        EnvironmentSample sample = {0};
        sample.sample_sequence = sequence++;
        sample.uptime_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        const bool environment_ok = sensor_port_read_environment(&sample);
        const bool optical_ok = sensor_port_read_optical(&sample);
        if (environment_ok || optical_ok) {
            (void)xQueueOverwrite(latest_environment, &sample);
        } else {
            /* Replace the last good sample so telemetry reports nulls, not stale data. */
            EnvironmentSample invalid = {0};
            invalid.sample_sequence = sample.sample_sequence;
            invalid.uptime_ms = sample.uptime_ms;
            (void)xQueueOverwrite(latest_environment, &invalid);
            diagnostics.sensor_faults++;
        }
        diagnostics.environment_heartbeats++;
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(2000U));
    }
}

static void control_task(void *argument)
{
    (void)argument;
    ControlEvent event;
    bool button_stable = false;
    bool button_candidate = false;
    TickType_t button_candidate_since = 0U;
    for (;;) {
        const BaseType_t has_remote = xQueueReceive(control_queue, &event, pdMS_TO_TICKS(20U));
        const TickType_t now = xTaskGetTickCount();

        if (has_remote == pdPASS) {
            if (event.source == CONTROL_SOURCE_REMOTE) {
                bool accepted = false;
                const bool duplicate =
                    control_command_is_duplicate(event.command_id, last_command_id);
                if (duplicate) {
                    accepted = true;
                } else {
                    const bool requested_on = event.requested_state == INDICATOR_ON;
                    if (control_port_set_indicator(requested_on)) {
                        actual_indicator = event.requested_state;
                        (void)strncpy(last_command_id, event.command_id,
                                      sizeof(last_command_id) - 1U);
                        accepted = true;
                    } else {
                        diagnostics.command_rejections++;
                    }
                }
                AckEvent ack = {
                    .accepted = accepted,
                    .actual_state = actual_indicator,
                };
                (void)strncpy(ack.command_id, event.command_id,
                              sizeof(ack.command_id) - 1U);
                (void)xQueueSend(ack_queue, &ack, 0U);
            }
        }

        /* Debounce: the raw level must stay changed for 30 ms, and only the
         * released-to-pressed edge toggles the output once per press. */
        const bool raw_pressed = control_port_read_button();
        if (raw_pressed != button_candidate) {
            button_candidate = raw_pressed;
            button_candidate_since = now;
        } else if (button_candidate != button_stable &&
                   (uint32_t)(now - button_candidate_since) >= pdMS_TO_TICKS(30U)) {
            button_stable = button_candidate;
            if (button_stable) {
                const IndicatorState next = control_button_toggle(actual_indicator);
                if (control_port_set_indicator(next == INDICATOR_ON)) {
                    actual_indicator = next;
                }
            }
        }
        diagnostics.control_heartbeats++;
    }
}

static const char *status_fault_code(void)
{
    return diagnostics.sensor_faults > 0U ? "sensor_fault" : NULL;
}

static void publish_status(void)
{
    char payload[224];
    const int length = status_format_json(payload, sizeof(payload), LABSENTINEL_DEVICE,
                                          "online", true, true,
                                          indicator_name(actual_indicator),
                                          status_fault_code());
    if (length > 0) {
        (void)mqtt_client_publish_topic_ex(MQTT_TOPIC_STATUS, payload, (size_t)length,
                                           true, true);
    }
}

static void publish_telemetry(uint32_t *sequence, TickType_t now)
{
    EnvironmentSample environment = {0};
    MotionSample motion = {0};
    const bool have_environment = xQueuePeek(latest_environment, &environment, 0U) == pdPASS;
    const bool have_motion = xQueuePeek(latest_motion, &motion, 0U) == pdPASS;
    const uint32_t now_ms = (uint32_t)(now * portTICK_PERIOD_MS);
    const bool environment_fresh =
        have_environment && (uint32_t)(now_ms - environment.uptime_ms) <= 5000U;
    const bool motion_fresh =
        have_motion && motion.valid && (uint32_t)(now_ms - motion.uptime_ms) <= 1000U;

    TelemetryData data = {
        .device_id = LABSENTINEL_DEVICE,
        .boot_id = boot_id_get(),
        .seq = (*sequence)++,
        .uptime_ms = (uint32_t)(now * portTICK_PERIOD_MS),
        .actual_output = indicator_name(actual_indicator),
#ifdef LABSENTINEL_LUX_VERIFIED
        .publish_lux = true,
#else
        /* AP3216C ALS lux scaling is unverified on this board revision. */
        .publish_lux = false,
#endif
    };
    data.environment = (TelemetryEnvironment){
        .temperature_valid = environment_fresh && environment.temperature_valid,
        .humidity_valid = environment_fresh && environment.humidity_valid,
        .light_valid = environment_fresh && environment.light_valid,
        .proximity_valid = environment_fresh && environment.proximity_valid,
        .temperature_c = environment.temperature_c,
        .humidity_pct = environment.humidity_pct,
        .light_raw = environment.light_raw,
        .light_lux = environment.light_lux,
        .proximity_raw = environment.proximity_raw,
    };
    data.motion = (TelemetryMotion){
        .valid = motion_fresh,
        .accel_x_g = motion.accel_x_g,
        .accel_y_g = motion.accel_y_g,
        .accel_z_g = motion.accel_z_g,
        .gyro_x_dps = motion.gyro_x_dps,
        .gyro_y_dps = motion.gyro_y_dps,
        .gyro_z_dps = motion.gyro_z_dps,
        .pitch_deg = motion.pitch_deg,
        .roll_deg = motion.roll_deg,
        .motion_event = motion.motion_event,
    };

    char payload[768];
    const int length = telemetry_format_json(payload, sizeof(payload), &data);
    if (length > 0) {
        (void)mqtt_client_publish_topic(MQTT_TOPIC_TELEMETRY, payload, (size_t)length);
    }
}

static void communication_task(void *argument)
{
    (void)argument;
    bool was_connected = false;
    bool was_wifi = false;
    bool first_join = true;
    TickType_t last_telemetry = 0U;
    TickType_t last_status = 0U;
    TickType_t last_join = 0U;
    uint32_t sequence = 0U;

    mqtt_client_init();
    mqtt_client_set_command_handler(on_mqtt_command);

    for (;;) {
        rw007_poll();
        if (!rw007_connected() &&
            (first_join ||
             (uint32_t)(xTaskGetTickCount() - last_join) >= pdMS_TO_TICKS(10000U))) {
            first_join = false;
            last_join = xTaskGetTickCount();
            if (rw007_init()) {
                (void)rw007_join();
            }
        }
        if (rw007_connected() && !was_wifi) {
            printf("[WIFI] ip=%s\r\n", rw007_ip());
        }
        was_wifi = rw007_connected();
        mqtt_client_poll();

        const bool connected = mqtt_client_connected();
        const TickType_t now = xTaskGetTickCount();
        if (connected &&
            (!was_connected || last_status == 0U ||
             (uint32_t)(now - last_status) >= pdMS_TO_TICKS(30000U))) {
            publish_status();
            last_status = now;
        }
        was_connected = connected;

        AckEvent ack;
        while (xQueueReceive(ack_queue, &ack, 0U) == pdPASS) {
            publish_ack(ack.command_id, ack.accepted, ack.actual_state, NULL);
        }

        if (connected &&
            (last_telemetry == 0U ||
             (uint32_t)(now - last_telemetry) >= pdMS_TO_TICKS(5000U))) {
            publish_telemetry(&sequence, now);
            last_telemetry = now;
        }

        diagnostics.communication_heartbeats++;
        vTaskDelay(pdMS_TO_TICKS(10U));
    }
}

static void health_task(void *argument)
{
    (void)argument;
    TickType_t wake = xTaskGetTickCount();
    uint32_t seconds = 0U;
    for (;;) {
        diagnostics.minimum_free_heap = xPortGetMinimumEverFreeHeapSize();
        diagnostics.motion_stack_words = uxTaskGetStackHighWaterMark(motion_handle);
        diagnostics.environment_stack_words = uxTaskGetStackHighWaterMark(environment_handle);
        diagnostics.control_stack_words = uxTaskGetStackHighWaterMark(control_handle);
        diagnostics.communication_stack_words = uxTaskGetStackHighWaterMark(communication_handle);
        seconds++;
#if LABSENTINEL_CONSOLE_UART
        if ((seconds % 10U) == 0U) {
            EnvironmentSample environment = {0};
            MotionSample motion = {0};
            (void)xQueuePeek(latest_environment, &environment, 0U);
            (void)xQueuePeek(latest_motion, &motion, 0U);
            printf("[health] t=%lus boot=%s heap=%lu hb=%lu/%lu/%lu/%lu faults=%lu reject=%lu "
                   "stacks=%u/%u/%u/%u env_valid=%u%u%u%u T=%.2f RH=%.2f light=%u prox=%u "
                   "motion=%u/%u pitch=%.2f roll=%.2f out=%s\r\n",
                   (unsigned long)seconds, boot_id_get(),
                   (unsigned long)diagnostics.minimum_free_heap,
                   (unsigned long)diagnostics.motion_heartbeats,
                   (unsigned long)diagnostics.environment_heartbeats,
                   (unsigned long)diagnostics.control_heartbeats,
                   (unsigned long)diagnostics.communication_heartbeats,
                   (unsigned long)diagnostics.sensor_faults,
                   (unsigned long)diagnostics.command_rejections,
                   (unsigned)diagnostics.motion_stack_words,
                   (unsigned)diagnostics.environment_stack_words,
                   (unsigned)diagnostics.control_stack_words,
                   (unsigned)diagnostics.communication_stack_words,
                   (unsigned)environment.temperature_valid,
                   (unsigned)environment.humidity_valid,
                   (unsigned)environment.light_valid,
                   (unsigned)environment.proximity_valid,
                   (double)environment.temperature_c, (double)environment.humidity_pct,
                   (unsigned)environment.light_raw, (unsigned)environment.proximity_raw,
                   (unsigned)motion.valid, (unsigned)motion.motion_event,
                   (double)motion.pitch_deg, (double)motion.roll_deg,
                   indicator_name(actual_indicator));
        }
#endif
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(1000U));
    }
}

void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();
    for (;;) { __NOP(); }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    taskDISABLE_INTERRUPTS();
    for (;;) { __NOP(); }
}

void labsentinel_tasks_start(void)
{
    diag_init();
    boot_id_init(LABSENTINEL_DEVICE);
    sensor_port_init();
    control_port_init();
    led_matrix_init();

    control_queue = xQueueCreate(8U, sizeof(ControlEvent));
    ack_queue = xQueueCreate(8U, sizeof(AckEvent));
    latest_environment = xQueueCreate(1U, sizeof(EnvironmentSample));
    latest_motion = xQueueCreate(1U, sizeof(MotionSample));
    configASSERT(control_queue != NULL && ack_queue != NULL &&
                 latest_environment != NULL && latest_motion != NULL);
    vQueueAddToRegistry(control_queue, "control-events");
    vQueueAddToRegistry(ack_queue, "command-acks");
    vQueueAddToRegistry(latest_environment, "environment-latest");
    vQueueAddToRegistry(latest_motion, "motion-latest");

    configASSERT(xTaskCreate(motion_task, "Motion", 384U, NULL, 5U, &motion_handle) == pdPASS);
    configASSERT(xTaskCreate(environment_task, "Environment", 384U, NULL, 3U, &environment_handle) == pdPASS);
    configASSERT(xTaskCreate(control_task, "Control", 384U, NULL, 4U, &control_handle) == pdPASS);
    configASSERT(xTaskCreate(communication_task, "Communications", 2048U, NULL, 2U,
                             &communication_handle) == pdPASS);
    configASSERT(xTaskCreate(health_task, "Health", 640U, NULL, 1U, &health_handle) == pdPASS);
    configASSERT(xTaskCreate(display_task, "Display", 384U, NULL, 1U, &display_handle) == pdPASS);
    vTaskStartScheduler();
    for (;;) { __NOP(); }
}

LabsentinelEnqueueResult labsentinel_enqueue_remote_command(const char *payload, size_t length)
{
    if (control_queue == NULL) return LABSENTINEL_ENQUEUE_UNAVAILABLE;
    IndicatorCommand parsed;
    if (control_parse_command(payload, length, &parsed) != COMMAND_PARSE_OK) {
        diagnostics.command_rejections++;
        return LABSENTINEL_ENQUEUE_INVALID;
    }

    ControlEvent event = {
        .requested_state = parsed.requested_state,
        .source = CONTROL_SOURCE_REMOTE,
    };
    (void)strncpy(event.command_id, parsed.command_id, sizeof(event.command_id) - 1U);
    if (xQueueSend(control_queue, &event, 0U) != pdPASS) {
        diagnostics.command_rejections++;
        return LABSENTINEL_ENQUEUE_FULL;
    }
    return LABSENTINEL_ENQUEUE_OK;
}
