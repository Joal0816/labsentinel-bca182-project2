#include "buzzer_port.h"

#include "stm32f4xx_hal.h"

#include <stdbool.h>

#define BUZZER_PORT GPIOB
#define BUZZER_PIN  GPIO_PIN_0

static volatile bool s_initialized;
static volatile bool s_active;
static volatile uint32_t s_off_at_ms;
static volatile uint32_t s_beep_count;

void buzzer_port_init(void)
{
    if (s_initialized) return;

    __HAL_RCC_GPIOB_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Pin = BUZZER_PIN;
    HAL_GPIO_Init(BUZZER_PORT, &gpio);
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET);
    s_initialized = true;
}

void buzzer_port_beep(uint32_t duration_ms)
{
    if (!s_initialized) buzzer_port_init();
    if (duration_ms == 0U) duration_ms = 1U;
    s_off_at_ms = HAL_GetTick() + duration_ms;
    s_active = true;
    s_beep_count++;
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET);
}

void buzzer_port_poll(void)
{
    if (!s_initialized || !s_active) return;
    if ((int32_t)(HAL_GetTick() - s_off_at_ms) >= 0) {
        HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET);
        s_active = false;
    }
}

uint32_t buzzer_port_beep_count(void)
{
    return s_beep_count;
}
