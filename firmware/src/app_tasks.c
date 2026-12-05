#include "app_tasks.h"

#include "FreeRTOS.h"
#include "control_logic.h"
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
#include "task.h"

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
    uint8_t hardware_unverified;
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
static volatile MonitorDiagnostics diagnostics = {.hardware_unverified = 1U};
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
    if (reason != NULL) {
        (void)snprintf(payload, sizeof(payload),
                       "{\"device_id\":\"%s\",\"command_id\":\"%s\","
                       "\"accepted\":%s,\"actual_state\":\"%s\",\"reason\":\"%s\"}",
                       LABSENTINEL_DEVICE, command_id,
                       accepted ? "true" : "false", indicator_name(state), reason);
    } else {
        (void)snprintf(payload, sizeof(payload),
                       "{\"device_id\":\"%s\",\"command_id\":\"%s\","
                       "\"accepted\":%s,\"actual_state\":\"%s\"}",
                       LABSENTINEL_DEVICE, command_id,
                       accepted ? "true" : "false", indicator_name(state));
    }
    (void)mqtt_client_publish_topic_ex(MQTT_TOPIC_ACK, payload, strlen(payload),
                                       true, false);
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
    for (;;) {
        if (sensor_port_read_motion(&sample) && sample.valid) {
            (void)xQueueOverwrite(latest_motion, &sample);
        } else {
            diagnostics.sensor_faults++;
        }
        diagnostics.motion_heartbeats++;
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(20U));
    }
}

static void environment_task(void *argument)
{
    (void)argument;
    TickType_t wake = xTaskGetTickCount();
    uint32_t sequence = 0U;
    EnvironmentSample sample = {0};
    for (;;) {
        sample.sample_sequence = sequence++;
        sample.uptime_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        const bool environment_ok = sensor_port_read_environment(&sample);
        const bool optical_ok = sensor_port_read_optical(&sample);
        sample.environment_valid = environment_ok;
        sample.optical_valid = optical_ok;
        if (environment_ok || optical_ok) {
            (void)xQueueOverwrite(latest_environment, &sample);
        } else {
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
    TickType_t last_button_tick = 0U;
    for (;;) {
        const BaseType_t has_remote = xQueueReceive(control_queue, &event, pdMS_TO_TICKS(20U));
        const TickType_t now = xTaskGetTickCount();
        const bool button_pressed = control_port_read_button();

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

        if (button_pressed && (uint32_t)(now - last_button_tick) >= pdMS_TO_TICKS(30U)) {
            last_button_tick = now;
            const IndicatorState next = control_button_toggle(actual_indicator);
            if (control_port_set_indicator(next == INDICATOR_ON)) {
                actual_indicator = next;
            }
        }
        diagnostics.control_heartbeats++;
    }
}

static void publish_status(void)
{
    char payload[224];
    (void)snprintf(payload, sizeof(payload),
                   "{\"device_id\":\"%s\",\"state\":\"online\","
                   "\"wifi_connected\":true,\"mqtt_connected\":true,"
                   "\"actual_output\":\"%s\"}",
                   LABSENTINEL_DEVICE, indicator_name(actual_indicator));
    (void)mqtt_client_publish_topic_ex(MQTT_TOPIC_STATUS, payload, strlen(payload),
                                       true, true);
}

static void publish_telemetry(uint32_t *sequence, TickType_t now)
{
    EnvironmentSample environment = {0};
    MotionSample motion = {0};
    (void)xQueuePeek(latest_environment, &environment, 0U);
    (void)xQueuePeek(latest_motion, &motion, 0U);

    char payload[640];
    const int length = snprintf(
        payload, sizeof(payload),
        "{\"device_id\":\"%s\",\"boot_id\":\"%s-boot\",\"seq\":%lu,"
        "\"uptime_ms\":%lu,\"temperature_c\":%.2f,\"humidity_pct\":%.2f,"
        "\"light_raw\":%u,\"light_lux\":%.2f,\"proximity_raw\":%u,"
        "\"accel_x_g\":%.3f,\"accel_y_g\":%.3f,\"accel_z_g\":%.3f,"
        "\"gyro_x_dps\":%.2f,\"gyro_y_dps\":%.2f,\"gyro_z_dps\":%.2f,"
        "\"pitch_deg\":%.2f,\"roll_deg\":%.2f,\"motion_event\":%s,"
        "\"actual_output\":\"%s\"}",
        LABSENTINEL_DEVICE, LABSENTINEL_DEVICE, (unsigned long)(*sequence)++,
        (unsigned long)(now * portTICK_PERIOD_MS),
        environment.temperature_c, environment.humidity_pct,
        environment.light_raw, (float)environment.light_raw / 10.0f,
        environment.proximity_raw,
        motion.accel_x_g, motion.accel_y_g, motion.accel_z_g,
        motion.gyro_x_dps, motion.gyro_y_dps, motion.gyro_z_dps,
        motion.pitch_deg, motion.roll_deg,
        motion.motion_event ? "true" : "false",
        indicator_name(actual_indicator));

    if (length > 0 && (size_t)length < sizeof(payload)) {
        (void)mqtt_client_publish_topic(MQTT_TOPIC_TELEMETRY, payload,
                                        (size_t)length);
    }
}

static void communication_task(void *argument)
{
    (void)argument;
    bool was_connected = false;
    TickType_t last_telemetry = 0U;
    TickType_t last_join = 0U;
    uint32_t sequence = 0U;

    mqtt_client_init();
    mqtt_client_set_command_handler(on_mqtt_command);
    (void)rw007_init();

    for (;;) {
        rw007_poll();
        if (!rw007_connected() &&
            (uint32_t)(xTaskGetTickCount() - last_join) >= pdMS_TO_TICKS(10000U)) {
            last_join = xTaskGetTickCount();
            (void)rw007_join();
        }
        mqtt_client_poll();

        const bool connected = mqtt_client_connected();
        if (connected && !was_connected) {
            publish_status();
        }
        was_connected = connected;

        AckEvent ack;
        while (xQueueReceive(ack_queue, &ack, 0U) == pdPASS) {
            publish_ack(ack.command_id, ack.accepted, ack.actual_state, NULL);
        }

        const TickType_t now = xTaskGetTickCount();
        if (connected &&
            (last_telemetry == 0U ||
             (uint32_t)(now - last_telemetry) >= pdMS_TO_TICKS(5000U))) {
            publish_telemetry(&sequence, now);
            last_telemetry = now;
        }

        diagnostics.communication_heartbeats++;
        vTaskDelay(pdMS_TO_TICKS(50U));
    }
}

static void health_task(void *argument)
{
    (void)argument;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        diagnostics.minimum_free_heap = xPortGetMinimumEverFreeHeapSize();
        diagnostics.motion_stack_words = uxTaskGetStackHighWaterMark(motion_handle);
        diagnostics.environment_stack_words = uxTaskGetStackHighWaterMark(environment_handle);
        diagnostics.control_stack_words = uxTaskGetStackHighWaterMark(control_handle);
        diagnostics.communication_stack_words = uxTaskGetStackHighWaterMark(communication_handle);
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
    sensor_port_init();
    control_port_init();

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
    configASSERT(xTaskCreate(communication_task, "Communications", 768U, NULL, 2U,
                             &communication_handle) == pdPASS);
    configASSERT(xTaskCreate(health_task, "Health", 256U, NULL, 1U, &health_handle) == pdPASS);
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
