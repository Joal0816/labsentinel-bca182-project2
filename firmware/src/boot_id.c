#include "boot_id.h"

#include "stm32f4xx_hal.h"
#include "telemetry_format.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static char s_boot_id[64];

/*
 * The STM32F407 RNG is clocked from the 48 MHz PLL Q output. It is read
 * directly so that the compile-only profile does not depend on HAL_RNG being
 * part of the framework build. A short bounded poll keeps boot deterministic
 * if the peripheral is unavailable.
 */
static bool rng_read(uint32_t *value)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_RNGEN;
    (void)RCC->AHB2ENR;
    RNG->CR |= RNG_CR_RNGEN;

    bool ready = false;
    for (uint32_t attempt = 0U; attempt < 100000U; ++attempt) {
        const uint32_t status = RNG->SR;
        if ((status & RNG_SR_DRDY) != 0U) {
            *value = RNG->DR;
            ready = true;
            break;
        }
        if ((status & (RNG_SR_SEIS | RNG_SR_CEIS)) != 0U) {
            RNG->SR &= ~(RNG_SR_SEIS | RNG_SR_CEIS);
        }
    }
    RNG->CR &= ~RNG_CR_RNGEN;
    return ready;
}

void boot_id_init(const char *device_id)
{
    uint32_t entropy = 0U;
    if (!rng_read(&entropy)) {
        /* Fallback: still mixes the factory unique ID so the value is not a
         * compile-time constant. It is not guaranteed distinct across resets
         * when the RNG is unavailable. */
        entropy = HAL_GetUIDw0() ^ (HAL_GetUIDw1() << 8) ^ (HAL_GetUIDw2() >> 8) ^
                  (uint32_t)(uintptr_t)s_boot_id;
    }
    if (boot_id_format(s_boot_id, sizeof(s_boot_id), device_id, entropy) < 0) {
        s_boot_id[0] = '\0';
    }
}

const char *boot_id_get(void)
{
    return s_boot_id[0] != '\0' ? s_boot_id : "unknown-boot";
}
