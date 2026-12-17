#ifndef LABSENTINEL_BUZZER_PORT_H
#define LABSENTINEL_BUZZER_PORT_H

#include <stdint.h>

void buzzer_port_init(void);
void buzzer_port_beep(uint32_t duration_ms);
void buzzer_port_poll(void);
uint32_t buzzer_port_beep_count(void);

#endif
