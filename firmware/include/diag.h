#ifndef LABSENTINEL_DIAG_H
#define LABSENTINEL_DIAG_H

/*
 * Optional serial console. Set LABSENTINEL_CONSOLE_UART to the verified
 * debug UART instance (1..6) in the local secrets.h; 0 disables the console.
 * The alternate-function pins are the STM32F407 defaults for that instance
 * (USART1 PA9, USART2 PA2, USART3 PB10, UART4 PA0, UART5 PC12, USART6 PC6)
 * and must be confirmed against the actual board before they are trusted.
 */
void diag_init(void);

#endif
