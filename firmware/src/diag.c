#include "diag.h"

#include "stm32f4xx_hal.h"

#include <stdio.h>
#include <stdint.h>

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
#define DIAG_TX_PORT GPIOA
#define DIAG_TX_PIN GPIO_PIN_9
#define DIAG_RX_PORT GPIOA
#define DIAG_RX_PIN GPIO_PIN_10
#define DIAG_GPIO_AF GPIO_AF7_USART1
#define DIAG_IRQn USART1_IRQn
#define DIAG_IRQ_HANDLER USART1_IRQHandler
#define DIAG_CLOCK_ENABLE() do { \
    __HAL_RCC_USART1_CLK_ENABLE(); \
    __HAL_RCC_GPIOA_CLK_ENABLE(); \
} while (0)
#elif LABSENTINEL_CONSOLE_UART == 2
#define DIAG_UART USART2
#define DIAG_TX_PORT GPIOA
#define DIAG_TX_PIN GPIO_PIN_2
#define DIAG_RX_PORT GPIOA
#define DIAG_RX_PIN GPIO_PIN_3
#define DIAG_GPIO_AF GPIO_AF7_USART2
#define DIAG_IRQn USART2_IRQn
#define DIAG_IRQ_HANDLER USART2_IRQHandler
#define DIAG_CLOCK_ENABLE() do { \
    __HAL_RCC_USART2_CLK_ENABLE(); \
    __HAL_RCC_GPIOA_CLK_ENABLE(); \
} while (0)
#elif LABSENTINEL_CONSOLE_UART == 3
#define DIAG_UART USART3
#define DIAG_TX_PORT GPIOB
#define DIAG_TX_PIN GPIO_PIN_10
#define DIAG_RX_PORT GPIOB
#define DIAG_RX_PIN GPIO_PIN_11
#define DIAG_GPIO_AF GPIO_AF7_USART3
#define DIAG_IRQn USART3_IRQn
#define DIAG_IRQ_HANDLER USART3_IRQHandler
#define DIAG_CLOCK_ENABLE() do { \
    __HAL_RCC_USART3_CLK_ENABLE(); \
    __HAL_RCC_GPIOB_CLK_ENABLE(); \
} while (0)
#elif LABSENTINEL_CONSOLE_UART == 4
#define DIAG_UART UART4
#define DIAG_TX_PORT GPIOA
#define DIAG_TX_PIN GPIO_PIN_0
#define DIAG_RX_PORT GPIOA
#define DIAG_RX_PIN GPIO_PIN_1
#define DIAG_GPIO_AF GPIO_AF8_UART4
#define DIAG_IRQn UART4_IRQn
#define DIAG_IRQ_HANDLER UART4_IRQHandler
#define DIAG_CLOCK_ENABLE() do { \
    __HAL_RCC_UART4_CLK_ENABLE(); \
    __HAL_RCC_GPIOA_CLK_ENABLE(); \
} while (0)
#elif LABSENTINEL_CONSOLE_UART == 5
#define DIAG_UART UART5
#define DIAG_TX_PORT GPIOC
#define DIAG_TX_PIN GPIO_PIN_12
#define DIAG_RX_PORT GPIOD
#define DIAG_RX_PIN GPIO_PIN_2
#define DIAG_GPIO_AF GPIO_AF8_UART5
#define DIAG_IRQn UART5_IRQn
#define DIAG_IRQ_HANDLER UART5_IRQHandler
#define DIAG_CLOCK_ENABLE() do { \
    __HAL_RCC_UART5_CLK_ENABLE(); \
    __HAL_RCC_GPIOC_CLK_ENABLE(); \
    __HAL_RCC_GPIOD_CLK_ENABLE(); \
} while (0)
#elif LABSENTINEL_CONSOLE_UART == 6
#define DIAG_UART USART6
#define DIAG_TX_PORT GPIOC
#define DIAG_TX_PIN GPIO_PIN_6
#define DIAG_RX_PORT GPIOC
#define DIAG_RX_PIN GPIO_PIN_7
#define DIAG_GPIO_AF GPIO_AF8_USART6
#define DIAG_IRQn USART6_IRQn
#define DIAG_IRQ_HANDLER USART6_IRQHandler
#define DIAG_CLOCK_ENABLE() do { \
    __HAL_RCC_USART6_CLK_ENABLE(); \
    __HAL_RCC_GPIOC_CLK_ENABLE(); \
} while (0)
#endif

#if LABSENTINEL_CONSOLE_UART >= 1 && LABSENTINEL_CONSOLE_UART <= 6
#define DIAG_RX_RING_SIZE 128U
static UART_HandleTypeDef s_console;
static volatile uint8_t s_rx_ring[DIAG_RX_RING_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;

static void diag_irq(void)
{
    const uint32_t status = DIAG_UART->SR;
    if ((status & (USART_SR_RXNE | USART_SR_ORE)) != 0U) {
        const uint8_t byte = (uint8_t)DIAG_UART->DR;
        if ((status & USART_SR_RXNE) != 0U) {
            const uint16_t next =
                (uint16_t)((s_rx_head + 1U) % DIAG_RX_RING_SIZE);
            if (next != s_rx_tail) {
                s_rx_ring[s_rx_head] = byte;
                s_rx_head = next;
            }
        }
    } else if ((status & (USART_SR_FE | USART_SR_NE | USART_SR_PE)) != 0U) {
        (void)DIAG_UART->DR;
    }
}

void DIAG_IRQ_HANDLER(void)
{
    diag_irq();
}
#endif

void diag_init(void)
{
#if LABSENTINEL_CONSOLE_UART >= 1 && LABSENTINEL_CONSOLE_UART <= 6
    DIAG_CLOCK_ENABLE();

    GPIO_InitTypeDef pin = {0};
    pin.Mode = GPIO_MODE_AF_PP;
    pin.Pull = GPIO_NOPULL;
    pin.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    pin.Alternate = DIAG_GPIO_AF;
    pin.Pin = DIAG_TX_PIN;
    HAL_GPIO_Init(DIAG_TX_PORT, &pin);
    pin.Pin = DIAG_RX_PIN;
    HAL_GPIO_Init(DIAG_RX_PORT, &pin);

    s_console.Instance = DIAG_UART;
    s_console.Init.BaudRate = LABSENTINEL_CONSOLE_BAUD;
    s_console.Init.WordLength = UART_WORDLENGTH_8B;
    s_console.Init.StopBits = UART_STOPBITS_1;
    s_console.Init.Parity = UART_PARITY_NONE;
    s_console.Init.Mode = UART_MODE_TX_RX;
    s_console.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    s_console.Init.OverSampling = UART_OVERSAMPLING_16;
    (void)HAL_UART_Init(&s_console);
    __HAL_UART_ENABLE_IT(&s_console, UART_IT_RXNE);
    HAL_NVIC_SetPriority(DIAG_IRQn, 6U, 0U);
    HAL_NVIC_EnableIRQ(DIAG_IRQn);
    setvbuf(stdout, NULL, _IONBF, 0);
#endif
}

size_t diag_read(char *buffer, size_t capacity)
{
    if (buffer == NULL || capacity == 0U) return 0U;
    size_t count = 0U;
#if LABSENTINEL_CONSOLE_UART >= 1 && LABSENTINEL_CONSOLE_UART <= 6
    while (count < capacity && s_rx_tail != s_rx_head) {
        buffer[count++] = (char)s_rx_ring[s_rx_tail];
        s_rx_tail = (uint16_t)((s_rx_tail + 1U) % DIAG_RX_RING_SIZE);
    }
#else
    (void)buffer;
    (void)capacity;
#endif
    return count;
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
