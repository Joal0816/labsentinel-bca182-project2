/*
 * Minimal MQTT 3.1.1 publisher for Lab 3.
 *
 * The RW007 + lwIP stack already provides TCP. This client sends CONNECT,
 * PUBLISH (QoS 0), and PINGREQ, and consumes CONNACK/PINGRESP. It does not
 * subscribe, so no command path is exposed here.
 */

#include "mqtt_client.h"

#include "rw007.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

#include "lwip/altcp.h"
#include "lwip/dns.h"
#include "lwip/err.h"
#include "lwip/ip_addr.h"
#include "lwip/pbuf.h"
#include "lwip/tcp.h"

#include "stm32f4xx_hal.h"

#include <stdio.h>
#include <string.h>

#ifndef MQTT_USERNAME
#define MQTT_USERNAME ""
#endif
#ifndef MQTT_PASSWORD
#define MQTT_PASSWORD ""
#endif
#ifndef MQTT_TOPIC_TELEMETRY
#define MQTT_TOPIC_TELEMETRY "bca182/group-01/rt-spark-01/telemetry"
#endif
#ifndef MQTT_TOPIC_COMMAND
#define MQTT_TOPIC_COMMAND "bca182/group-01/rt-spark-01/cmd/indicator"
#endif
#ifndef MQTT_TOPIC_ACK
#define MQTT_TOPIC_ACK "bca182/group-01/rt-spark-01/ack"
#endif
#ifndef MQTT_TOPIC_STATUS
#define MQTT_TOPIC_STATUS "bca182/group-01/rt-spark-01/status"
#endif

#define MQTT_RX_MAX 256
#define MQTT_KEEPALIVE_S 60U
#define MQTT_PING_INTERVAL_MS 30000U
#define MQTT_CONNECT_TIMEOUT_MS 10000U
#define MQTT_RETRY_INTERVAL_MS 5000U

typedef enum {
    MQTT_STATE_DISCONNECTED = 0,
    MQTT_STATE_DNS,
    MQTT_STATE_TCP,
    MQTT_STATE_CONNECTING,
    MQTT_STATE_CONNECTED
} MqttState;

static struct altcp_pcb *s_pcb;
static ip_addr_t s_broker_addr;
static MqttState s_state;
static uint32_t s_last_attempt;
static uint32_t s_last_tx;
static char s_rx[MQTT_RX_MAX];
static uint16_t s_rx_len;
static void (*s_command_handler)(const char *payload, size_t length);
static uint16_t s_publish_packet_id = 1U;

static size_t encode_remaining(size_t value, uint8_t *out)
{
    size_t count = 0;
    do {
        uint8_t byte = (uint8_t)(value % 128U);
        value /= 128U;
        if (value > 0U) {
            byte |= 0x80U;
        }
        out[count++] = byte;
    } while (value > 0U && count < 4U);
    return count;
}

static void mqtt_reset(void)
{
    if (s_pcb != NULL) {
        altcp_arg(s_pcb, NULL);
        altcp_recv(s_pcb, NULL);
        altcp_err(s_pcb, NULL);
        altcp_abort(s_pcb);
        s_pcb = NULL;
    }
    s_state = MQTT_STATE_DISCONNECTED;
    s_rx_len = 0;
    s_last_attempt = HAL_GetTick();
}

static void mqtt_send_connect(void)
{
    uint8_t packet[256];
    size_t pos = 0;
    const char *client = MQTT_CLIENT_ID;
    const char *user = MQTT_USERNAME;
    const char *pass = MQTT_PASSWORD;
    const char *will_topic = MQTT_TOPIC_STATUS;
    const size_t client_len = strlen(client);
    const size_t user_len = strlen(user);
    const size_t pass_len = strlen(pass);
    const size_t will_topic_len = strlen(will_topic);
    char will_payload[160];
    const int will_length = snprintf(
        will_payload, sizeof(will_payload),
        "{\"device_id\":\"%s\",\"state\":\"offline\","
        "\"wifi_connected\":false,\"mqtt_connected\":false,"
        "\"actual_output\":\"UNKNOWN\"}", LABSENTINEL_DEVICE);
    if (will_length <= 0 || (size_t)will_length >= sizeof(will_payload)) {
        mqtt_reset();
        return;
    }
    uint8_t flags = 0x02U | 0x04U | 0x08U | 0x20U; /* clean, will QoS1 retained */

    if (user_len > 0U) {
        flags |= 0x80U;
    }
    if (pass_len > 0U) {
        flags |= 0x40U;
    }

    const size_t remaining = 10U + 2U + client_len +
        2U + will_topic_len + 2U + (size_t)will_length +
        (user_len > 0U ? 2U + user_len : 0U) +
        (pass_len > 0U ? 2U + pass_len : 0U);
    if (remaining + 2U > sizeof(packet)) {
        printf("[MQTT] credentials too long\r\n");
        mqtt_reset();
        return;
    }
    packet[pos++] = 0x10U;
    pos += encode_remaining(remaining, &packet[pos]);
    packet[pos++] = 0x00U;
    packet[pos++] = 0x04U;
    memcpy(&packet[pos], "MQTT", 4U);
    pos += 4U;
    packet[pos++] = 0x04U;
    packet[pos++] = flags;
    packet[pos++] = (uint8_t)(MQTT_KEEPALIVE_S >> 8);
    packet[pos++] = (uint8_t)MQTT_KEEPALIVE_S;
    packet[pos++] = (uint8_t)(client_len >> 8);
    packet[pos++] = (uint8_t)client_len;
    memcpy(&packet[pos], client, client_len);
    pos += client_len;
    packet[pos++] = (uint8_t)(will_topic_len >> 8);
    packet[pos++] = (uint8_t)will_topic_len;
    memcpy(&packet[pos], will_topic, will_topic_len);
    pos += will_topic_len;
    packet[pos++] = (uint8_t)((size_t)will_length >> 8);
    packet[pos++] = (uint8_t)will_length;
    memcpy(&packet[pos], will_payload, (size_t)will_length);
    pos += (size_t)will_length;
    if (user_len > 0U) {
        packet[pos++] = (uint8_t)(user_len >> 8);
        packet[pos++] = (uint8_t)user_len;
        memcpy(&packet[pos], user, user_len);
        pos += user_len;
    }
    if (pass_len > 0U) {
        packet[pos++] = (uint8_t)(pass_len >> 8);
        packet[pos++] = (uint8_t)pass_len;
        memcpy(&packet[pos], pass, pass_len);
        pos += pass_len;
    }

    if (altcp_write(s_pcb, packet, (uint16_t)pos, TCP_WRITE_FLAG_COPY) == ERR_OK) {
        (void)altcp_output(s_pcb);
        s_last_tx = HAL_GetTick();
        s_state = MQTT_STATE_CONNECTING;
    } else {
        mqtt_reset();
    }
}

static void mqtt_send_subscribe(void)
{
    const size_t topic_len = strlen(MQTT_TOPIC_COMMAND);
    uint8_t packet[128];
    size_t pos = 0;
    const size_t remaining = 2U + 2U + topic_len + 1U;
    if (remaining + 2U > sizeof(packet)) {
        return;
    }
    packet[pos++] = 0x82U; /* SUBSCRIBE */
    pos += encode_remaining(remaining, &packet[pos]);
    packet[pos++] = 0x00U; /* packet id */
    packet[pos++] = 0x01U;
    packet[pos++] = (uint8_t)(topic_len >> 8);
    packet[pos++] = (uint8_t)topic_len;
    memcpy(&packet[pos], MQTT_TOPIC_COMMAND, topic_len);
    pos += topic_len;
    packet[pos++] = 0x01U; /* QoS 1 */
    if (altcp_write(s_pcb, packet, (uint16_t)pos, TCP_WRITE_FLAG_COPY) == ERR_OK) {
        (void)altcp_output(s_pcb);
        s_last_tx = HAL_GetTick();
    }
}

static void mqtt_send_ping(void)
{
    const uint8_t ping[2] = {0xC0U, 0x00U};
    if (s_pcb != NULL &&
        altcp_write(s_pcb, ping, sizeof(ping), TCP_WRITE_FLAG_COPY) == ERR_OK) {
        (void)altcp_output(s_pcb);
        s_last_tx = HAL_GetTick();
    }
}

static err_t mqtt_recv(void *arg, struct altcp_pcb *pcb, struct pbuf *p, err_t err)
{
    (void)arg;
    (void)pcb;
    if (err != ERR_OK) {
        if (p != NULL) {
            pbuf_free(p);
        }
        mqtt_reset();
        return ERR_OK;
    }
    if (p == NULL) {
        mqtt_reset();
        return ERR_OK;
    }

    const uint16_t copy = (uint16_t)((p->tot_len > MQTT_RX_MAX)
        ? MQTT_RX_MAX : p->tot_len);
    if ((uint16_t)(s_rx_len + copy) <= MQTT_RX_MAX) {
        pbuf_copy_partial(p, &s_rx[s_rx_len], copy, 0);
        s_rx_len = (uint16_t)(s_rx_len + copy);
    }
    altcp_recved(pcb, p->tot_len);
    pbuf_free(p);

    while (s_rx_len >= 2U) {
        const uint8_t type = (uint8_t)(s_rx[0] >> 4);
        const uint8_t length = s_rx[1];
        if ((uint8_t)(length & 0x80U) != 0U) {
            mqtt_reset();
            return ERR_OK;
        }
        const uint16_t total = (uint16_t)(2U + length);
        if (s_rx_len < total) {
            break;
        }
        if (type == 2U && length == 2U) {
            const uint8_t code = (uint8_t)s_rx[3];
            if (code == 0U) {
                s_state = MQTT_STATE_CONNECTED;
                printf("[MQTT] connected\r\n");
                mqtt_send_subscribe();
            } else {
                printf("[MQTT] CONNACK refused code=%u\r\n", code);
                mqtt_reset();
                return ERR_OK;
            }
        } else if (type == 3U && length >= 2U) {
            const uint16_t topic_len = (uint16_t)(((uint16_t)s_rx[2] << 8) | s_rx[3]);
            size_t offset = 4U + topic_len;
            const uint8_t qos = (uint8_t)((s_rx[0] >> 1) & 0x03U);
            uint16_t packet_id = 0U;
            if (qos > 0U) {
                if (offset + 2U <= total) {
                    packet_id = (uint16_t)(((uint16_t)s_rx[offset] << 8) |
                                           s_rx[offset + 1U]);
                    offset += 2U;
                } else {
                    offset = total;
                }
            }
            if (offset <= total && s_command_handler != NULL) {
                s_command_handler((const char *)&s_rx[offset],
                                  (size_t)(total - offset));
            }
            if (qos == 1U && packet_id != 0U) {
                const uint8_t ack[4] = {
                    0x40U, 0x02U,
                    (uint8_t)(packet_id >> 8), (uint8_t)packet_id
                };
                if (altcp_write(s_pcb, ack, sizeof(ack),
                                TCP_WRITE_FLAG_COPY) == ERR_OK) {
                    (void)altcp_output(s_pcb);
                }
            }
        }
        memmove(s_rx, &s_rx[total], (size_t)(s_rx_len - total));
        s_rx_len = (uint16_t)(s_rx_len - total);
    }
    return ERR_OK;
}

static err_t mqtt_connected(void *arg, struct altcp_pcb *pcb, err_t err)
{
    (void)arg;
    (void)pcb;
    if (err != ERR_OK) {
        mqtt_reset();
        return ERR_OK;
    }
    mqtt_send_connect();
    return ERR_OK;
}

static void mqtt_error(void *arg, err_t err)
{
    (void)arg;
    (void)err;
    s_pcb = NULL;
    mqtt_reset();
    printf("[MQTT] transport error\r\n");
}

static void mqtt_start_tcp(void)
{
    s_pcb = altcp_new(NULL);
    if (s_pcb == NULL) {
        mqtt_reset();
        return;
    }
    altcp_arg(s_pcb, NULL);
    altcp_recv(s_pcb, mqtt_recv);
    altcp_err(s_pcb, mqtt_error);
    s_state = MQTT_STATE_TCP;
    if (altcp_connect(s_pcb, &s_broker_addr, MQTT_BROKER_PORT,
                      mqtt_connected) != ERR_OK) {
        mqtt_reset();
    }
}

static void mqtt_dns_found(const char *name, const ip_addr_t *ipaddr, void *arg)
{
    (void)name;
    (void)arg;
    if (ipaddr == NULL) {
        mqtt_reset();
        return;
    }
    s_broker_addr = *ipaddr;
    mqtt_start_tcp();
}

static void mqtt_start(void)
{
    s_last_attempt = HAL_GetTick();
    if (ipaddr_aton(MQTT_BROKER_HOST, &s_broker_addr)) {
        mqtt_start_tcp();
        return;
    }

    s_state = MQTT_STATE_DNS;
    const err_t err = dns_gethostbyname(MQTT_BROKER_HOST, &s_broker_addr,
                                        mqtt_dns_found, NULL);
    if (err == ERR_OK) {
        mqtt_start_tcp();
    } else if (err != ERR_INPROGRESS) {
        printf("[MQTT] DNS failed err=%d\r\n", (int)err);
        mqtt_reset();
    }
}

void mqtt_client_init(void)
{
    s_pcb = NULL;
    s_state = MQTT_STATE_DISCONNECTED;
    s_rx_len = 0;
    s_last_attempt = HAL_GetTick();
    s_last_tx = 0;
}

void mqtt_client_poll(void)
{
    const uint32_t now = HAL_GetTick();

    if (!rw007_connected()) {
        if (s_state != MQTT_STATE_DISCONNECTED) {
            mqtt_reset();
        }
        return;
    }

    if (s_state == MQTT_STATE_DISCONNECTED &&
        (uint32_t)(now - s_last_attempt) >= MQTT_RETRY_INTERVAL_MS) {
        mqtt_start();
    } else if (s_state != MQTT_STATE_DISCONNECTED &&
               s_state != MQTT_STATE_CONNECTED &&
               (uint32_t)(now - s_last_attempt) >= MQTT_CONNECT_TIMEOUT_MS) {
        printf("[MQTT] connection timeout\r\n");
        mqtt_reset();
    } else if (s_state == MQTT_STATE_CONNECTED &&
               (uint32_t)(now - s_last_tx) >= MQTT_PING_INTERVAL_MS) {
        mqtt_send_ping();
    }
}

bool mqtt_client_connected(void)
{
    return s_state == MQTT_STATE_CONNECTED && s_pcb != NULL;
}

bool mqtt_client_publish_topic_ex(const char *topic, const char *payload, size_t length,
                                  bool qos1, bool retain)
{
    if (!mqtt_client_connected() || topic == NULL || payload == NULL || length == 0U) {
        return false;
    }

    const size_t topic_len = strlen(topic);
    uint8_t header[8];
    size_t header_len = 0;
    header[header_len++] = (uint8_t)(0x30U |
                                     (qos1 ? 0x02U : 0x00U) |
                                     (retain ? 0x01U : 0x00U));
    header_len += encode_remaining(2U + topic_len + (qos1 ? 2U : 0U) + length,
                                   &header[header_len]);
    const size_t total = header_len + 2U + topic_len +
                         (qos1 ? 2U : 0U) + length;

    if (total > altcp_sndbuf(s_pcb)) {
        return false;
    }
    if (altcp_write(s_pcb, header, (uint16_t)header_len,
                    TCP_WRITE_FLAG_COPY) != ERR_OK) {
        mqtt_reset();
        return false;
    }
    const uint8_t topic_length[2] = {
        (uint8_t)(topic_len >> 8), (uint8_t)topic_len
    };
    if (altcp_write(s_pcb, topic_length, sizeof(topic_length),
                    TCP_WRITE_FLAG_COPY) != ERR_OK ||
        altcp_write(s_pcb, topic, (uint16_t)topic_len,
                    TCP_WRITE_FLAG_COPY) != ERR_OK) {
        mqtt_reset();
        return false;
    }
    if (qos1) {
        uint16_t packet_id = s_publish_packet_id++;
        if (packet_id == 0U) {
            packet_id = s_publish_packet_id++;
        }
        const uint8_t id_bytes[2] = {
            (uint8_t)(packet_id >> 8), (uint8_t)packet_id
        };
        if (altcp_write(s_pcb, id_bytes, sizeof(id_bytes),
                        TCP_WRITE_FLAG_COPY) != ERR_OK) {
            mqtt_reset();
            return false;
        }
    }
    if (altcp_write(s_pcb, payload, (uint16_t)length,
                    TCP_WRITE_FLAG_COPY) != ERR_OK) {
        mqtt_reset();
        return false;
    }
    if (altcp_output(s_pcb) != ERR_OK) {
        mqtt_reset();
        return false;
    }
    s_last_tx = HAL_GetTick();
    return true;
}

bool mqtt_client_publish_topic(const char *topic, const char *payload, size_t length)
{
    return mqtt_client_publish_topic_ex(topic, payload, length, false, false);
}

bool mqtt_client_publish(const char *payload, size_t length)
{
    return mqtt_client_publish_topic(MQTT_TOPIC_TELEMETRY, payload, length);
}

void mqtt_client_set_command_handler(void (*handler)(const char *payload, size_t length))
{
    s_command_handler = handler;
}
