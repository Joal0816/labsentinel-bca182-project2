#ifndef LABSENTINEL_SECRETS_H
#define LABSENTINEL_SECRETS_H

#define WIFI_SSID "replace-with-wifi-ssid"
#define WIFI_PASSWORD "replace-with-wifi-password"

#define MQTT_BROKER_HOST "192.168.1.10"
#define MQTT_BROKER_PORT 1883
#define MQTT_CLIENT_ID "labsentinel-rt-spark-01"
#define MQTT_USERNAME ""
#define MQTT_PASSWORD ""

#define LABSENTINEL_GROUP "group-01"
#define LABSENTINEL_DEVICE "rt-spark-01"

#define MQTT_TOPIC_TELEMETRY "bca182/" LABSENTINEL_GROUP "/" LABSENTINEL_DEVICE "/telemetry"
#define MQTT_TOPIC_STATUS    "bca182/" LABSENTINEL_GROUP "/" LABSENTINEL_DEVICE "/status"
#define MQTT_TOPIC_COMMAND   "bca182/" LABSENTINEL_GROUP "/" LABSENTINEL_DEVICE "/cmd/indicator"
#define MQTT_TOPIC_ACK       "bca182/" LABSENTINEL_GROUP "/" LABSENTINEL_DEVICE "/ack"

/* Serial diagnostics. Set to the verified debug UART instance (USART1..6);
 * 0 disables the console. The default alternate-function pin for each
 * instance is documented in diag.h and must be confirmed on the board. */
#define LABSENTINEL_CONSOLE_UART 0
#define LABSENTINEL_CONSOLE_BAUD 115200

/* Define only after the AP3216C lux scaling has been checked against a
 * reference meter. Until then telemetry reports raw ALS counts and
 * light_lux is null. */
/* #define LABSENTINEL_LUX_VERIFIED 1 */

#endif
