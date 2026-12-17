#include "sd_port.h"

#include "FreeRTOS.h"
#include "stm32f4xx_hal.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

#define SD_CD_PORT GPIOF
#define SD_CD_PIN  GPIO_PIN_3

static SD_HandleTypeDef s_sd;
static uint8_t s_block0[512];

void HAL_SD_MspInit(SD_HandleTypeDef *hsd)
{
    if (hsd->Instance != SDIO) return;

    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_SDIO_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF12_SDIO;
    gpio.Pin = GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_12;
    HAL_GPIO_Init(GPIOC, &gpio);
    gpio.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOD, &gpio);
}

bool sd_port_init(void)
{
    __HAL_RCC_GPIOF_CLK_ENABLE();
    GPIO_InitTypeDef cd = {0};
    cd.Mode = GPIO_MODE_INPUT;
    cd.Pull = GPIO_PULLUP;
    cd.Pin = SD_CD_PIN;
    HAL_GPIO_Init(SD_CD_PORT, &cd);
    const bool card_detect = HAL_GPIO_ReadPin(SD_CD_PORT, SD_CD_PIN) == GPIO_PIN_RESET;
    printf("storage: TF card detect=%s\r\n", card_detect ? "inserted" : "absent");

    memset(&s_sd, 0, sizeof(s_sd));
    s_sd.Instance = SDIO;
    s_sd.Init.ClockEdge = SDIO_CLOCK_EDGE_RISING;
    s_sd.Init.ClockBypass = SDIO_CLOCK_BYPASS_DISABLE;
    s_sd.Init.ClockPowerSave = SDIO_CLOCK_POWER_SAVE_DISABLE;
    s_sd.Init.BusWide = SDIO_BUS_WIDE_1B;
    s_sd.Init.HardwareFlowControl = SDIO_HARDWARE_FLOW_CONTROL_DISABLE;
    s_sd.Init.ClockDiv = 0x76U;

    if (HAL_SD_Init(&s_sd) != HAL_OK) {
        printf("storage: TF card init failed (err=0x%08lX)\r\n",
               (unsigned long)s_sd.ErrorCode);
        return false;
    }

    HAL_SD_CardInfoTypeDef card;
    memset(&card, 0, sizeof(card));
    if (HAL_SD_GetCardInfo(&s_sd, &card) != HAL_OK) {
        printf("storage: TF card info failed\r\n");
        return false;
    }
    const uint32_t capacity_mb =
        (uint32_t)(((uint64_t)card.BlockNbr * (uint64_t)card.BlockSize) /
                   (1024ULL * 1024ULL));
    printf("storage: TF card type=0x%08lX version=0x%08lX blocks=%lu block_size=%lu capacity=%luMB\r\n",
           (unsigned long)card.CardType, (unsigned long)card.CardVersion,
           (unsigned long)card.BlockNbr, (unsigned long)card.BlockSize,
           (unsigned long)capacity_mb);

    memset(s_block0, 0, sizeof(s_block0));
    if (HAL_SD_ReadBlocks(&s_sd, s_block0, 0U, 1U, 1000U) != HAL_OK) {
        printf("storage: TF card block0 read failed (err=0x%08lX)\r\n",
               (unsigned long)s_sd.ErrorCode);
        return false;
    }
    printf("storage: TF card block0=%02X%02X%02X%02X..%02X%02X mbr=%s\r\n",
           s_block0[0], s_block0[1], s_block0[2], s_block0[3],
           s_block0[510], s_block0[511],
           (s_block0[510] == 0x55U && s_block0[511] == 0xAAU) ? "yes" : "no");
    return true;
}
