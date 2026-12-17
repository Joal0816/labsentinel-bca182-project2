#include "storage_port.h"

#include "stm32f4xx_hal.h"

#include <stdio.h>
#include <string.h>

#define FLASH_CS_PORT GPIOB
#define FLASH_CS_PIN  GPIO_PIN_12
#define FLASH_SECTOR_SIZE 4096U
#define BOOT_RECORD_SIZE 64U
#define BOOT_SLOTS (FLASH_SECTOR_SIZE / BOOT_RECORD_SIZE)
#define BOOT_RECORD_MAGIC 0x4C42524CUL
#define BOOT_RECORD_VERSION 1U
#define FLASH_READY_TIMEOUT_MS 1000U

static SPI_HandleTypeDef s_spi;
static StorageInfo s_info;

static void cs_high(void)
{
    HAL_GPIO_WritePin(FLASH_CS_PORT, FLASH_CS_PIN, GPIO_PIN_SET);
}

static void cs_low(void)
{
    HAL_GPIO_WritePin(FLASH_CS_PORT, FLASH_CS_PIN, GPIO_PIN_RESET);
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u32_le(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value & 0xFFU);
    p[1] = (uint8_t)((value >> 8) & 0xFFU);
    p[2] = (uint8_t)((value >> 16) & 0xFFU);
    p[3] = (uint8_t)((value >> 24) & 0xFFU);
}

static uint32_t crc32(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;
    for (size_t i = 0U; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit) {
            if ((crc & 1U) != 0U) {
                crc = (crc >> 1) ^ 0xEDB88320UL;
            } else {
                crc >>= 1;
            }
        }
    }
    return ~crc;
}

static bool spi_write(const uint8_t *data, uint16_t length)
{
    return HAL_SPI_Transmit(&s_spi, (uint8_t *)data, length, 100U) == HAL_OK;
}

static bool spi_read(uint8_t *data, uint16_t length)
{
    return HAL_SPI_Receive(&s_spi, data, length, 100U) == HAL_OK;
}

static bool w25_read_status(uint8_t *status)
{
    const uint8_t command = 0x05U;
    uint8_t value = 0U;
    cs_low();
    const bool ok = spi_write(&command, 1U) && spi_read(&value, 1U);
    cs_high();
    if (ok) *status = value;
    return ok;
}

static bool w25_wait_ready(uint32_t timeout_ms)
{
    const uint32_t start = HAL_GetTick();
    for (;;) {
        uint8_t status = 0U;
        if (!w25_read_status(&status)) return false;
        if ((status & 0x01U) == 0U) return true;
        if ((HAL_GetTick() - start) >= timeout_ms) return false;
    }
}

static bool w25_write_enable(void)
{
    const uint8_t command = 0x06U;
    cs_low();
    const bool ok = spi_write(&command, 1U);
    cs_high();
    return ok && w25_wait_ready(FLASH_READY_TIMEOUT_MS);
}

static void address_bytes(uint32_t address, uint8_t out[3])
{
    out[0] = (uint8_t)((address >> 16) & 0xFFU);
    out[1] = (uint8_t)((address >> 8) & 0xFFU);
    out[2] = (uint8_t)(address & 0xFFU);
}

static bool w25_read(uint32_t address, uint8_t *data, uint16_t length)
{
    uint8_t command[4] = {0x03U, 0U, 0U, 0U};
    address_bytes(address, &command[1]);
    cs_low();
    const bool ok = spi_write(command, sizeof(command)) &&
                    spi_read(data, length);
    cs_high();
    return ok;
}

static bool w25_page_program(uint32_t address, const uint8_t *data, uint16_t length)
{
    if (!w25_write_enable()) return false;
    uint8_t command[4] = {0x02U, 0U, 0U, 0U};
    address_bytes(address, &command[1]);
    cs_low();
    const bool ok = spi_write(command, sizeof(command)) &&
                    spi_write(data, length);
    cs_high();
    return ok && w25_wait_ready(FLASH_READY_TIMEOUT_MS);
}

static bool w25_sector_erase(uint32_t address)
{
    if (!w25_write_enable()) return false;
    uint8_t command[4] = {0x20U, 0U, 0U, 0U};
    address_bytes(address, &command[1]);
    cs_low();
    const bool ok = spi_write(command, sizeof(command));
    cs_high();
    return ok && w25_wait_ready(FLASH_READY_TIMEOUT_MS);
}

static bool w25_read_jedec(uint8_t id[3])
{
    const uint8_t command = 0x9FU;
    uint8_t rx[3] = {0U, 0U, 0U};
    cs_low();
    const bool ok = spi_write(&command, 1U) && spi_read(rx, 3U);
    cs_high();
    if (ok) {
        id[0] = rx[0];
        id[1] = rx[1];
        id[2] = rx[2];
    }
    return ok;
}

static void flash_pins_init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_SPI2_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF5_SPI2;
    gpio.Pin = GPIO_PIN_13;
    HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    HAL_GPIO_Init(GPIOC, &gpio);

    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Pin = FLASH_CS_PIN;
    HAL_GPIO_Init(FLASH_CS_PORT, &gpio);
    cs_high();
    /* Keep RW007 deselected while sharing SPI2 (its CS is PF10). */
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, GPIO_PIN_SET);
    gpio.Pin = GPIO_PIN_10;
    HAL_GPIO_Init(GPIOF, &gpio);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, GPIO_PIN_SET);
}

static bool flash_init_bus(void)
{
    flash_pins_init();
    s_spi.Instance = SPI2;
    s_spi.Init.Mode = SPI_MODE_MASTER;
    s_spi.Init.Direction = SPI_DIRECTION_2LINES;
    s_spi.Init.DataSize = SPI_DATASIZE_8BIT;
    s_spi.Init.CLKPolarity = SPI_POLARITY_LOW;
    s_spi.Init.CLKPhase = SPI_PHASE_1EDGE;
    s_spi.Init.NSS = SPI_NSS_SOFT;
    s_spi.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;
    s_spi.Init.FirstBit = SPI_FIRSTBIT_MSB;
    s_spi.Init.TIMode = SPI_TIMODE_DISABLE;
    s_spi.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    s_spi.Init.CRCPolynomial = 10U;
    if (HAL_SPI_Init(&s_spi) != HAL_OK) return false;
    HAL_Delay(2U);
    return true;
}

static bool record_valid(const uint8_t record[BOOT_RECORD_SIZE],
                         uint8_t boot_id[32], uint16_t *boot_count,
                         uint32_t *rtc_epoch)
{
    if (read_u32_le(&record[0]) != BOOT_RECORD_MAGIC ||
        (uint16_t)(record[4] | ((uint16_t)record[5] << 8)) != BOOT_RECORD_VERSION) {
        return false;
    }
    if (read_u32_le(&record[60]) != crc32(record, 60U)) return false;

    memcpy(boot_id, &record[16], 32U);
    boot_id[31] = '\0';
    *boot_count = (uint16_t)(record[6] | ((uint16_t)record[7] << 8));
    *rtc_epoch = read_u32_le(&record[8]);
    return *boot_count != 0U;
}

static void build_record(uint8_t record[BOOT_RECORD_SIZE], uint16_t boot_count,
                         const char *boot_id, uint32_t rtc_epoch)
{
    memset(record, 0xFF, BOOT_RECORD_SIZE);
    write_u32_le(&record[0], BOOT_RECORD_MAGIC);
    record[4] = (uint8_t)(BOOT_RECORD_VERSION & 0xFFU);
    record[5] = 0U;
    record[6] = (uint8_t)(boot_count & 0xFFU);
    record[7] = (uint8_t)((boot_count >> 8) & 0xFFU);
    write_u32_le(&record[8], rtc_epoch);
    if (boot_id != NULL) {
        strncpy((char *)&record[16], boot_id, 31U);
    }
    write_u32_le(&record[60], crc32(record, 60U));
}

bool storage_port_init(const char *boot_id, uint32_t rtc_epoch, bool rtc_valid)
{
    memset(&s_info, 0, sizeof(s_info));
    if (boot_id == NULL) boot_id = "";
    strncpy(s_info.boot_id, boot_id, sizeof(s_info.boot_id) - 1U);

    if (!flash_init_bus()) {
        printf("storage: SPI2 flash init failed\r\n");
        return false;
    }

    uint8_t id[3] = {0U, 0U, 0U};
    if (!w25_read_jedec(id) || id[0] != 0xEFU) {
        printf("storage: SPI flash not detected (JEDEC=%02X%02X%02X)\r\n",
               id[0], id[1], id[2]);
        return false;
    }

    const uint32_t capacity = 1UL << (id[2] & 0x1FU);
    if (id[2] < 0x10U || id[2] > 0x1BU || capacity <= FLASH_SECTOR_SIZE) {
        printf("storage: unsupported flash capacity code 0x%02X\r\n", id[2]);
        return false;
    }
    s_info.available = true;
    s_info.capacity_bytes = capacity;
    snprintf(s_info.chip, sizeof(s_info.chip), "W25Q%lu",
             (unsigned long)(capacity / (1024UL * 1024UL) * 8UL));
    printf("storage: %s %luMB JEDEC=%02X%02X%02X\r\n",
           s_info.chip,
           (unsigned long)(capacity / (1024UL * 1024UL)),
           id[0], id[1], id[2]);

    const uint32_t sector = capacity - FLASH_SECTOR_SIZE;
    uint8_t record[BOOT_RECORD_SIZE];
    uint8_t boot_id_buf[32];
    uint16_t last_count = 0U;
    uint32_t last_rtc = 0U;
    uint16_t valid_slots = 0U;
    bool blank_sector = true;
    bool previous_valid = false;

    for (uint32_t slot = 0U; slot < BOOT_SLOTS; ++slot) {
        if (!w25_read(sector + slot * BOOT_RECORD_SIZE, record, BOOT_RECORD_SIZE)) {
            printf("storage: flash read failed at slot %lu\r\n", (unsigned long)slot);
            return false;
        }
        for (size_t i = 0U; i < BOOT_RECORD_SIZE; ++i) {
            if (record[i] != 0xFFU) blank_sector = false;
        }
        if (slot == valid_slots && record_valid(record, boot_id_buf, &last_count, &last_rtc)) {
            valid_slots++;
            previous_valid = true;
            memcpy(s_info.previous_boot_id, boot_id_buf, sizeof(s_info.previous_boot_id));
            (void)last_rtc;
        }
    }

    uint32_t slot_index = valid_slots;
    uint16_t next_count = 1U;
    if (valid_slots > 0U) {
        next_count = (uint16_t)(last_count + 1U);
        if (next_count == 0U) next_count = 1U;
        if (valid_slots >= BOOT_SLOTS) {
            printf("storage: boot log full; erasing reserved sector\r\n");
            if (!w25_sector_erase(sector)) {
                printf("storage: flash erase failed\r\n");
                return false;
            }
            slot_index = 0U;
        }
    } else if (!blank_sector) {
        printf("storage: reserved log sector contains unknown data; not erasing\r\n");
        return false;
    } else {
        /* Exercise and verify the erase path on the first boot. */
        if (!w25_sector_erase(sector)) {
            printf("storage: flash erase failed\r\n");
            return false;
        }
        slot_index = 0U;
        next_count = 1U;
    }

    build_record(record, next_count, boot_id, rtc_valid ? rtc_epoch : 0U);
    const uint32_t address = sector + slot_index * BOOT_RECORD_SIZE;
    if (!w25_page_program(address, record, BOOT_RECORD_SIZE)) {
        printf("storage: flash write failed at 0x%06lX\r\n", (unsigned long)address);
        return false;
    }

    uint8_t verify[BOOT_RECORD_SIZE];
    if (!w25_read(address, verify, BOOT_RECORD_SIZE) ||
        memcmp(record, verify, BOOT_RECORD_SIZE) != 0) {
        printf("storage: flash verify failed at 0x%06lX\r\n", (unsigned long)address);
        return false;
    }

    s_info.log_ok = true;
    s_info.boot_count = next_count;
    printf("storage: boot#%u slot=%lu previous=%s\r\n",
           (unsigned)next_count, (unsigned long)slot_index,
           previous_valid ? s_info.previous_boot_id : "none");
    return true;
}

const StorageInfo *storage_port_info(void)
{
    return &s_info;
}
