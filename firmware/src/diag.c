#include "diag.h"

#include "stm32f4xx_hal.h"

#include <stdio.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

#ifndef LABSENTINEL_CONSOLE_UART
#define LABSENTINEL_CONSOLE_UART 0
#endif
#ifndef LABSENTINEL_CONSOLE_BAUD
#define LABSENTINEL_CONSOLE_BAUD 115200U
#endif

#if LABSENTINEL_CONSOLE_UART == 1
#define DIAG_UART USART1
#define DIAG_GPIO_PORT GPIOA
#define DIAG_GPIO_PIN GPIO_PIN_9
#define DIAG_GPIO_AF GPIO_AF7_USART1
#define DIAG_CLOCK_ENABLE() do { __HAL_RCC_USART1_CLK_ENABLE(); __HAL_RCC_GPIOA_CLK_ENABLE(); } while (0)
#elif LABSENTINEL_CONSOLE_UART == 2
#define DIAG_UART USART2
#define DIAG_GPIO_PORT GPIOA
#define DIAG_GPIO_PIN GPIO_PIN_2
#define DIAG_GPIO_AF GPIO_AF7_USART2
#define DIAG_CLOCK_ENABLE() do { __HAL_RCC_USART2_CLK_ENABLE(); __HAL_RCC_GPIOA_CLK_ENABLE(); } while (0)
#elif LABSENTINEL_CONSOLE_UART == 3
#define DIAG_UART USART3
#define DIAG_GPIO_PORT GPIOB
#define DIAG_GPIO_PIN GPIO_PIN_10
#define DIAG_GPIO_AF GPIO_AF7_USART3
#define DIAG_CLOCK_ENABLE() do { __HAL_RCC_USART3_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE(); } while (0)
#elif LABSENTINEL_CONSOLE_UART == 4
#define DIAG_UART UART4
#define DIAG_GPIO_PORT GPIOA
#define DIAG_GPIO_PIN GPIO_PIN_0
#define DIAG_GPIO_AF GPIO_AF8_UART4
#define DIAG_CLOCK_ENABLE() do { __HAL_RCC_UART4_CLK_ENABLE(); __HAL_RCC_GPIOA_CLK_ENABLE(); } while (0)
#elif LABSENTINEL_CONSOLE_UART == 5
#define DIAG_UART UART5
#define DIAG_GPIO_PORT GPIOC
#define DIAG_GPIO_PIN GPIO_PIN_12
#define DIAG_GPIO_AF GPIO_AF8_UART5
#define DIAG_CLOCK_ENABLE() do { __HAL_RCC_UART5_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE(); } while (0)
#elif LABSENTINEL_CONSOLE_UART == 6
#define DIAG_UART USART6
#define DIAG_GPIO_PORT GPIOC
#define DIAG_GPIO_PIN GPIO_PIN_6
#define DIAG_GPIO_AF GPIO_AF8_USART6
#define DIAG_CLOCK_ENABLE() do { __HAL_RCC_USART6_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE(); } while (0)
#endif

#if LABSENTINEL_CONSOLE_UART >= 1 && LABSENTINEL_CONSOLE_UART <= 6
static UART_HandleTypeDef s_console;
#endif

void diag_init(void)
{
#if LABSENTINEL_CONSOLE_UART >= 1 && LABSENTINEL_CONSOLE_UART <= 6
    DIAG_CLOCK_ENABLE();

    GPIO_InitTypeDef pin = {0};
    pin.Pin = DIAG_GPIO_PIN;
    pin.Mode = GPIO_MODE_AF_PP;
    pin.Pull = GPIO_NOPULL;
    pin.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    pin.Alternate = DIAG_GPIO_AF;
    HAL_GPIO_Init(DIAG_GPIO_PORT, &pin);

    s_console.Instance = DIAG_UART;
    s_console.Init.BaudRate = LABSENTINEL_CONSOLE_BAUD;
    s_console.Init.WordLength = UART_WORDLENGTH_8B;
    s_console.Init.StopBits = UART_STOPBITS_1;
    s_console.Init.Parity = UART_PARITY_NONE;
    s_console.Init.Mode = UART_MODE_TX;
    s_console.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    s_console.Init.OverSampling = UART_OVERSAMPLING_16;
    (void)HAL_UART_Init(&s_console);
    setvbuf(stdout, NULL, _IONBF, 0);
#endif
}

#if LABSENTINEL_CONSOLE_UART >= 1 && LABSENTINEL_CONSOLE_UART <= 6
__attribute__((used))
int _write(int file, char *ptr, int length)
{
    (void)file;
    if (length > 0) {
        (void)HAL_UART_Transmit(&s_console, (uint8_t *)ptr, (uint16_t)length, 50U);
    }
    return length;
}
#endif
