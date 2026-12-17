#include "sensor_port.h"
#include "stm32f4xx_hal.h"

#define INDICATOR_PORT GPIOF
#define INDICATOR_PIN  GPIO_PIN_11
#define BUTTON_PORT    GPIOC
#define BUTTON_PIN     GPIO_PIN_0

static bool s_initialized;

void control_port_init(void)
{
    if (s_initialized) return;
    __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = INDICATOR_PIN;
    /* The fitted LED is wired to 3V3 and sinks through PF11 (active low). */
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(INDICATOR_PORT, &gpio);
    HAL_GPIO_WritePin(INDICATOR_PORT, INDICATOR_PIN, GPIO_PIN_SET);

    gpio.Pin = BUTTON_PIN;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(BUTTON_PORT, &gpio);
    s_initialized = true;
}

bool control_port_set_indicator(bool on)
{
    if (!s_initialized) control_port_init();
    HAL_GPIO_WritePin(INDICATOR_PORT, INDICATOR_PIN,
                      on ? GPIO_PIN_RESET : GPIO_PIN_SET);
    return true;
}

bool control_port_read_button(void)
{
    if (!s_initialized) control_port_init();
    return HAL_GPIO_ReadPin(BUTTON_PORT, BUTTON_PIN) == GPIO_PIN_RESET;
}
