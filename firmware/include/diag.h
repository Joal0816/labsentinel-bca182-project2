#ifndef LABSENTINEL_DIAG_H
#define LABSENTINEL_DIAG_H

#include <stddef.h>

/*
 * Optional serial console. Set LABSENTINEL_CONSOLE_UART to the verified
 * debug UART instance (1..6) in the local secrets.h; 0 disables the console.
 * The alternate-function pins are the STM32F407 defaults for that instance
 * (USART1 PA9/PA10, USART2 PA2/PA3, USART3 PB10/PB11, UART4 PA0/PA1,
 * UART5 PC12/PD2, USART6 PC6/PC7) and must be confirmed against the actual
 * board before they are trusted.
 */
void diag_init(void);
/* Pop up to capacity received console bytes without blocking. */
size_t diag_read(char *buffer, size_t capacity);

#endif
