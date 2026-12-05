#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <stdbool.h>
#include <stddef.h>

void mqtt_client_init(void);
void mqtt_client_poll(void);
bool mqtt_client_connected(void);
bool mqtt_client_publish(const char *payload, size_t length);
bool mqtt_client_publish_topic(const char *topic, const char *payload, size_t length);
bool mqtt_client_publish_topic_ex(const char *topic, const char *payload, size_t length,
                                  bool qos1, bool retain);
void mqtt_client_set_command_handler(void (*handler)(const char *payload, size_t length));

#endif
