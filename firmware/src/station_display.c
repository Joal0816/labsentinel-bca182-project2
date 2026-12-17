#include "station_display.h"
#include "station_display_font.h"
#include "stm32f4xx_hal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>


/* Spark-1 LCD: ST7789V3, 240x240, 8080 parallel through FSMC bank 3.
 * Schematic: D0..D7 = PD14, PD15, PD0, PD1, PE7..PE10;
 * NOE=PD4, NWE=PD5, NE3=PG10, A18=PD13, RST=PD3, BL=PF9. */
#define LCD_BASE 0x6803FFFEU
#define LCD_RST_PORT GPIOD
#define LCD_RST_PIN GPIO_PIN_3
#define LCD_BL_PORT GPIOF
#define LCD_BL_PIN GPIO_PIN_9

#define RGB565(r, g, b) ((uint16_t)((((uint16_t)(r) & 0xF8U) << 8U) | \
                                    (((uint16_t)(g) & 0xFCU) << 3U) | \
                                    ((uint16_t)(b) >> 3U)))

/* Electric Night-light palette, shared with the caregiver app direction. */
#define COLOR_BG RGB565(0x11, 0x15, 0x2B)
#define COLOR_SURFACE RGB565(0x1B, 0x21, 0x40)
#define COLOR_RAISED RGB565(0x25, 0x2B, 0x4D)
#define COLOR_TEXT RGB565(0xF5, 0xF3, 0xFF)
#define COLOR_SOFT RGB565(0xD0, 0xD4, 0xF2)
#define COLOR_MUTED RGB565(0xAB, 0xB4, 0xDC)
#define COLOR_VIOLET RGB565(0x9A, 0x88, 0xFF)
#define COLOR_AQUA RGB565(0x75, 0xE5, 0xD3)
#define COLOR_CORAL RGB565(0xFF, 0x9A, 0x91)
#define COLOR_SUN RGB565(0xFF, 0xD3, 0x6F)
#define COLOR_MINT RGB565(0x9B, 0xE8, 0xB5)
#define COLOR_LINE RGB565(0x39, 0x42, 0x69)
#define COLOR_ALERT_BG RGB565(0x3A, 0x1F, 0x2B)
#define COLOR_DIM_CORAL RGB565(0x4A, 0x27, 0x33)
#define COLOR_DIM_SUN RGB565(0x4A, 0x3E, 0x27)
#define COLOR_DIM_AQUA RGB565(0x20, 0x3D, 0x46)
#define COLOR_SAFETY_BG RGB565(0x2B, 0x22, 0x33)

typedef struct {
    volatile uint8_t reg;
    uint8_t reserved;
    volatile uint8_t data8;
} LcdPort;

#define LCD ((LcdPort *)LCD_BASE)

static SRAM_HandleTypeDef lcd_sram;
static bool display_ready;

static void lcd_command(uint8_t command)
{
    LCD->reg = command;
}

static void lcd_data8(uint8_t value)
{
    LCD->data8 = value;
}

static void lcd_data16(uint16_t value)
{
    lcd_data8((uint8_t)(value >> 8));
    lcd_data8((uint8_t)value);
}

static void lcd_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    lcd_command(0x2A);
    lcd_data16(x0);
    lcd_data16(x1);
    lcd_command(0x2B);
    lcd_data16(y0);
    lcd_data16(y1);
    lcd_command(0x2C);
}

static void lcd_fill_rect(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1,
                          uint16_t color)
{
    if (x0 >= DISPLAY_WIDTH || y0 >= DISPLAY_HEIGHT) return;
    if (x1 >= DISPLAY_WIDTH) x1 = DISPLAY_WIDTH - 1U;
    if (y1 >= DISPLAY_HEIGHT) y1 = DISPLAY_HEIGHT - 1U;
    if (x1 < x0 || y1 < y0) return;
    lcd_window(x0, y0, x1, y1);
    const uint32_t count = (uint32_t)(x1 - x0 + 1U) * (uint32_t)(y1 - y0 + 1U);
    for (uint32_t i = 0; i < count; ++i) {
        lcd_data16(color);
    }
}


static void lcd_fill_circle(uint16_t cx, uint16_t cy, uint16_t radius,
                            uint16_t color)
{
    const int32_t r = radius;
    for (int32_t dy = -r; dy <= r; ++dy) {
        int32_t dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r) ++dx;
        lcd_fill_rect((uint16_t)((int32_t)cx - dx), (uint16_t)((int32_t)cy + dy),
                      (uint16_t)((int32_t)cx + dx), (uint16_t)((int32_t)cy + dy),
                      color);
    }
}


static void lcd_fill_round_rect(uint16_t x, uint16_t y, uint16_t width,
                                uint16_t height, uint16_t radius, uint16_t color)
{
    if (width == 0U || height == 0U) return;
    if (radius > width / 2U) radius = width / 2U;
    if (radius > height / 2U) radius = height / 2U;
    if (radius == 0U) {
        lcd_fill_rect(x, y, (uint16_t)(x + width - 1U), (uint16_t)(y + height - 1U), color);
        return;
    }
    lcd_fill_rect((uint16_t)(x + radius), y, (uint16_t)(x + width - radius - 1U),
                  (uint16_t)(y + height - 1U), color);
    lcd_fill_rect(x, (uint16_t)(y + radius), (uint16_t)(x + radius - 1U),
                  (uint16_t)(y + height - radius - 1U), color);
    lcd_fill_rect((uint16_t)(x + width - radius), (uint16_t)(y + radius),
                  (uint16_t)(x + width - 1U), (uint16_t)(y + height - radius - 1U), color);
    lcd_fill_circle((uint16_t)(x + radius), (uint16_t)(y + radius), radius, color);
    lcd_fill_circle((uint16_t)(x + width - radius - 1U), (uint16_t)(y + radius), radius, color);
    lcd_fill_circle((uint16_t)(x + radius), (uint16_t)(y + height - radius - 1U), radius, color);
    lcd_fill_circle((uint16_t)(x + width - radius - 1U),
                    (uint16_t)(y + height - radius - 1U), radius, color);
}

static const UiGlyph *ui_find_glyph(const UiFont *font, uint8_t code)
{
    for (uint16_t i = 0; i < font->count; ++i) {
        if (font->glyphs[i].code == code) return &font->glyphs[i];
    }
    return NULL;
}

static uint16_t ui_text_width(const UiFont *font, const char *text)
{
    uint16_t width = 0U;
    while (*text != '\0') {
        const UiGlyph *glyph = ui_find_glyph(font, (uint8_t)*text++);
        width = (uint16_t)(width + (glyph != NULL ? glyph->advance : 4U));
    }
    return width;
}

static uint16_t ui_blend(uint16_t foreground, uint16_t background, uint8_t alpha)
{
    if (alpha == 0U) return background;
    if (alpha >= 15U) return foreground;
    const uint16_t fr = (foreground >> 11) & 0x1FU;
    const uint16_t fg = (foreground >> 5) & 0x3FU;
    const uint16_t fb = foreground & 0x1FU;
    const uint16_t br = (background >> 11) & 0x1FU;
    const uint16_t bg = (background >> 5) & 0x3FU;
    const uint16_t bb = background & 0x1FU;
    const uint16_t r = (uint16_t)((fr * alpha + br * (15U - alpha)) / 15U);
    const uint16_t g = (uint16_t)((fg * alpha + bg * (15U - alpha)) / 15U);
    const uint16_t b = (uint16_t)((fb * alpha + bb * (15U - alpha)) / 15U);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void ui_text(uint16_t x, uint16_t y, const UiFont *font,
                    const char *text, uint16_t foreground, uint16_t background)
{
    while (*text != '\0' && x < DISPLAY_WIDTH && y < DISPLAY_HEIGHT) {
        const UiGlyph *glyph = ui_find_glyph(font, (uint8_t)*text++);
        if (glyph == NULL) {
            x = (uint16_t)(x + 4U);
            continue;
        }
        uint16_t width = glyph->width;
        uint16_t height = glyph->height;
        if ((uint16_t)(x + width) > DISPLAY_WIDTH) width = (uint16_t)(DISPLAY_WIDTH - x);
        if ((uint16_t)(y + height) > DISPLAY_HEIGHT) height = (uint16_t)(DISPLAY_HEIGHT - y);
        lcd_window(x, y, (uint16_t)(x + width - 1U),
                   (uint16_t)(y + height - 1U));
        for (uint16_t row = 0U; row < height; ++row) {
            for (uint16_t column = 0U; column < width; ++column) {
                const uint16_t index = (uint16_t)(row * glyph->width + column);
                const uint8_t packed = glyph->alpha[index / 2U];
                const uint8_t alpha = (index & 1U) != 0U ? (packed & 0x0FU) : (packed >> 4U);
                lcd_data16(ui_blend(foreground, background, alpha));
            }
        }
        x = (uint16_t)(x + glyph->advance);
    }
}

static void ui_text_centered(uint16_t center_x, uint16_t y, const UiFont *font,
                             const char *text, uint16_t foreground, uint16_t background)
{
    const uint16_t width = ui_text_width(font, text);
    const int16_t x = (int16_t)center_x - (int16_t)(width / 2U);
    ui_text((uint16_t)(x < 0 ? 0 : x), y, font, text, foreground, background);
}

static bool s_drawn;
static char s_last_clock[12];
static bool s_last_temp_valid;
static int32_t s_last_temp_x10;
static bool s_last_humid_valid;
static int32_t s_last_humid_x10;
static bool s_last_light_valid;
static bool s_last_light_lux;
static int32_t s_last_light_value;
static bool s_last_prox_valid;
static uint16_t s_last_prox;
static bool s_last_motion_valid;
static bool s_last_motion_event;
static int32_t s_last_pitch_x10;
static int32_t s_last_roll_x10;
static bool s_last_out_on;
static bool s_last_wifi;
static bool s_last_mqtt;
static uint32_t s_last_audio_rms;
static uint32_t s_last_audio_freq;

static int32_t tenths_from_float(float value)
{
    return (int32_t)lroundf(value * 10.0f);
}

static void format_tenths_value(char *buffer, size_t size, int32_t value_x10, bool valid)
{
    if (!valid) {
        (void)snprintf(buffer, size, "--");
        return;
    }
    const int32_t magnitude = value_x10 < 0 ? -value_x10 : value_x10;
    (void)snprintf(buffer, size, "%s%ld.%ld", value_x10 < 0 ? "-" : "",
                   (long)(magnitude / 10), (long)(magnitude % 10));
}

static void draw_header(const char *clock_text)
{
    lcd_fill_rect(0, 0, DISPLAY_WIDTH - 1U, 27U, COLOR_BG);
    ui_text(10, 5, &ui_font14, "LABSENTINEL", COLOR_TEXT, COLOR_BG);
    if (clock_text != NULL) {
        const uint16_t width = ui_text_width(&ui_font14, clock_text);
        const uint16_t x = (DISPLAY_WIDTH - 10U > width)
                               ? (uint16_t)(DISPLAY_WIDTH - 10U - width)
                               : 0U;
        ui_text(x, 5, &ui_font14, clock_text, COLOR_MUTED, COLOR_BG);
    }
    lcd_fill_rect(8, 28, 231, 28, COLOR_LINE);
}

static void draw_metric_card(uint16_t x, const char *label, const char *value,
                             const char *unit, bool valid, uint16_t accent)
{
    lcd_fill_round_rect(x, 32, 108, 60, 12, COLOR_SURFACE);
    ui_text((uint16_t)(x + 10U), 40, &ui_font28, value,
            valid ? COLOR_TEXT : COLOR_MUTED, COLOR_SURFACE);
    if (unit != NULL) {
        const uint16_t value_width = ui_text_width(&ui_font28, value);
        ui_text((uint16_t)(x + 10U + value_width + 3U), 54, &ui_font14, unit,
                COLOR_MUTED, COLOR_SURFACE);
    }
    ui_text((uint16_t)(x + 10U), 74, &ui_font14, label, COLOR_MUTED, COLOR_SURFACE);
    lcd_fill_circle((uint16_t)(x + 96U), 84, 4, valid ? accent : COLOR_CORAL);
}

static void draw_small_card(uint16_t x, const char *label, const char *value,
                            bool valid, uint16_t accent)
{
    lcd_fill_round_rect(x, 98, 108, 50, 12, COLOR_SURFACE);
    ui_text((uint16_t)(x + 10U), 101, &ui_font14, label, COLOR_MUTED, COLOR_SURFACE);
    ui_text_centered((uint16_t)(x + 54U), 119, &ui_font20, value,
                     valid ? accent : COLOR_MUTED, COLOR_SURFACE);
}

static void draw_motion_card(const StationDisplaySnapshot *snapshot)
{
    lcd_fill_round_rect(8, 154, 224, 42, 12, COLOR_SURFACE);
    const bool valid = snapshot->motion_fresh && snapshot->motion.valid;
    const char *state = "--";
    uint16_t state_color = COLOR_MUTED;
    if (valid) {
        state = snapshot->motion.motion_event ? "MOVED" : "QUIET";
        state_color = snapshot->motion.motion_event ? COLOR_CORAL : COLOR_MINT;
    }
    ui_text(18, 157, &ui_font14, "MOTION", COLOR_MUTED, COLOR_SURFACE);
    ui_text(86, 157, &ui_font14, state, state_color, COLOR_SURFACE);

    char pitch[16];
    char roll[16];
    char line[56];
    format_tenths_value(pitch, sizeof(pitch), s_last_pitch_x10, valid);
    format_tenths_value(roll, sizeof(roll), s_last_roll_x10, valid);
    if (valid) {
        (void)snprintf(line, sizeof(line), "PITCH %s ROLL %s", pitch, roll);
    } else {
        (void)snprintf(line, sizeof(line), "PITCH -- ROLL --");
    }
    ui_text(18, 176, &ui_font14, line, COLOR_SOFT, COLOR_SURFACE);
}

static uint16_t draw_pair(uint16_t x, uint16_t y, const char *label,
                          const char *value, uint16_t value_color, uint16_t background)
{
    ui_text(x, y, &ui_font14, label, COLOR_MUTED, background);
    x = (uint16_t)(x + ui_text_width(&ui_font14, label));
    ui_text(x, y, &ui_font14, value, value_color, background);
    return (uint16_t)(x + ui_text_width(&ui_font14, value));
}

static void draw_bottom_card(const StationDisplaySnapshot *snapshot)
{
    lcd_fill_round_rect(8, 198, 224, 42, 12, COLOR_SURFACE);
    uint16_t x = 16;
    x = draw_pair(x, 201, "OUT ", snapshot->output_on ? "ON" : "OFF",
                  snapshot->output_on ? COLOR_MINT : COLOR_MUTED, COLOR_SURFACE);
    x = (uint16_t)(x + 10U);
    x = draw_pair(x, 201, "WIFI ", snapshot->wifi_connected ? "OK" : "NO",
                  snapshot->wifi_connected ? COLOR_MINT : COLOR_CORAL, COLOR_SURFACE);
    x = (uint16_t)(x + 10U);
    (void)draw_pair(x, 201, "MQTT ", snapshot->mqtt_connected ? "OK" : "NO",
                    snapshot->mqtt_connected ? COLOR_MINT : COLOR_CORAL, COLOR_SURFACE);

    char line[48];
    (void)snprintf(line, sizeof(line), "MIC %lu %luHZ",
                   (unsigned long)snapshot->audio_rms,
                   (unsigned long)snapshot->audio_frequency_hz);
    ui_text(16, 220, &ui_font14, line, COLOR_SOFT, COLOR_SURFACE);
}

bool station_display_init(void)
{
    if (display_ready) return true;

    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    RCC->AHB3ENR |= RCC_AHB3ENR_FSMCEN;
    __DSB();

    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF12_FSMC;
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5 |
               GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
    HAL_GPIO_Init(GPIOD, &gpio);
    gpio.Pin = GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10;
    HAL_GPIO_Init(GPIOE, &gpio);
    gpio.Pin = GPIO_PIN_10;
    HAL_GPIO_Init(GPIOG, &gpio);

    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Pin = LCD_RST_PIN;
    HAL_GPIO_Init(LCD_RST_PORT, &gpio);
    gpio.Pin = LCD_BL_PIN;
    HAL_GPIO_Init(LCD_BL_PORT, &gpio);
    HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LCD_RST_PORT, LCD_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(20);
    HAL_GPIO_WritePin(LCD_RST_PORT, LCD_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(120);

    FSMC_NORSRAM_TimingTypeDef read_timing = {0};
    FSMC_NORSRAM_TimingTypeDef write_timing = {0};
    lcd_sram.Instance = FSMC_NORSRAM_DEVICE;
    lcd_sram.Extended = FSMC_NORSRAM_EXTENDED_DEVICE;
    lcd_sram.Init.NSBank = FSMC_NORSRAM_BANK3;
    lcd_sram.Init.DataAddressMux = FSMC_DATA_ADDRESS_MUX_DISABLE;
    lcd_sram.Init.MemoryType = FSMC_MEMORY_TYPE_SRAM;
    lcd_sram.Init.MemoryDataWidth = FSMC_NORSRAM_MEM_BUS_WIDTH_8;
    lcd_sram.Init.BurstAccessMode = FSMC_BURST_ACCESS_MODE_DISABLE;
    lcd_sram.Init.WaitSignalPolarity = FSMC_WAIT_SIGNAL_POLARITY_LOW;
    lcd_sram.Init.WrapMode = FSMC_WRAP_MODE_DISABLE;
    lcd_sram.Init.WaitSignalActive = FSMC_WAIT_TIMING_BEFORE_WS;
    lcd_sram.Init.WriteOperation = FSMC_WRITE_OPERATION_ENABLE;
    lcd_sram.Init.WaitSignal = FSMC_WAIT_SIGNAL_DISABLE;
    lcd_sram.Init.ExtendedMode = FSMC_EXTENDED_MODE_ENABLE;
    lcd_sram.Init.AsynchronousWait = FSMC_ASYNCHRONOUS_WAIT_DISABLE;
    lcd_sram.Init.WriteBurst = FSMC_WRITE_BURST_DISABLE;
    lcd_sram.Init.PageSize = FSMC_PAGE_SIZE_NONE;

    read_timing.AddressSetupTime = 0x0F;
    read_timing.AddressHoldTime = 0x00;
    read_timing.DataSetupTime = 60;
    read_timing.BusTurnAroundDuration = 0x00;
    read_timing.CLKDivision = 0x00;
    read_timing.DataLatency = 0x00;
    read_timing.AccessMode = FSMC_ACCESS_MODE_A;
    write_timing.AddressSetupTime = 9;
    write_timing.AddressHoldTime = 0x00;
    write_timing.DataSetupTime = 8;
    write_timing.BusTurnAroundDuration = 0x00;
    write_timing.CLKDivision = 0x00;
    write_timing.DataLatency = 0x00;
    write_timing.AccessMode = FSMC_ACCESS_MODE_A;
    if (HAL_SRAM_Init(&lcd_sram, &read_timing, &write_timing) != HAL_OK) {
        printf("display: FSMC init failed\r\n");
        return false;
    }

    lcd_command(0x36); lcd_data8(0x00);
    lcd_command(0x3A); lcd_data8(0x65);
    lcd_command(0xB2); lcd_data8(0x0C); lcd_data8(0x0C);
    lcd_data8(0x00); lcd_data8(0x33); lcd_data8(0x33);
    lcd_command(0xB7); lcd_data8(0x35);
    lcd_command(0xBB); lcd_data8(0x37);
    lcd_command(0xC0); lcd_data8(0x2C);
    lcd_command(0xC2); lcd_data8(0x01);
    lcd_command(0xC3); lcd_data8(0x12);
    lcd_command(0xC4); lcd_data8(0x20);
    lcd_command(0xC6); lcd_data8(0x0F);
    lcd_command(0xD0); lcd_data8(0xA4); lcd_data8(0xA1);
    lcd_command(0xE0);
    lcd_data8(0xD0); lcd_data8(0x04); lcd_data8(0x0D); lcd_data8(0x11);
    lcd_data8(0x13); lcd_data8(0x2B); lcd_data8(0x3F); lcd_data8(0x54);
    lcd_data8(0x4C); lcd_data8(0x18); lcd_data8(0x0D); lcd_data8(0x0B);
    lcd_data8(0x1F); lcd_data8(0x23);
    lcd_command(0xE1);
    lcd_data8(0xD0); lcd_data8(0x04); lcd_data8(0x0C); lcd_data8(0x11);
    lcd_data8(0x13); lcd_data8(0x2C); lcd_data8(0x3F); lcd_data8(0x44);
    lcd_data8(0x51); lcd_data8(0x2F); lcd_data8(0x1F); lcd_data8(0x1F);
    lcd_data8(0x20); lcd_data8(0x23);
    lcd_command(0x21);
    lcd_command(0x11);
    HAL_Delay(120);
    lcd_command(0x29);

    /* ST7789V3 can accept the faster write timing once initialized. */
    FSMC_Bank1E->BWTR[6] &= ~(0xFU << 0);
    FSMC_Bank1E->BWTR[6] &= ~(0xFU << 8);
    FSMC_Bank1E->BWTR[6] |= 3U << 0;
    FSMC_Bank1E->BWTR[6] |= 2U << 8;

    display_ready = true;
    s_drawn = false;
    lcd_fill_rect(0, 0, DISPLAY_WIDTH - 1U, DISPLAY_HEIGHT - 1U, COLOR_BG);
    draw_header("--:--:--");
    HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN, GPIO_PIN_SET);
    printf("display: ST7789 240x240 ready\r\n");
    return true;
}

bool station_display_is_ready(void)
{
    return display_ready;
}

void station_display_render(const StationDisplaySnapshot *snapshot)
{
    if (!display_ready || snapshot == NULL) return;
    const bool force = !s_drawn;

    if (force || strcmp(s_last_clock, snapshot->clock) != 0) {
        draw_header(snapshot->clock);
        (void)snprintf(s_last_clock, sizeof(s_last_clock), "%s", snapshot->clock);
    }

    const bool temp_valid = snapshot->environment_fresh &&
                            snapshot->environment.temperature_valid;
    const int32_t temp_x10 =
        temp_valid ? tenths_from_float(snapshot->environment.temperature_c) : 0;
    if (force || temp_valid != s_last_temp_valid || temp_x10 != s_last_temp_x10) {
        char value[20];
        format_tenths_value(value, sizeof(value), temp_x10, temp_valid);
        draw_metric_card(8, "TEMP", value, "C", temp_valid, COLOR_CORAL);
        s_last_temp_valid = temp_valid;
        s_last_temp_x10 = temp_x10;
    }

    const bool humid_valid = snapshot->environment_fresh &&
                             snapshot->environment.humidity_valid;
    const int32_t humid_x10 =
        humid_valid ? tenths_from_float(snapshot->environment.humidity_pct) : 0;
    if (force || humid_valid != s_last_humid_valid || humid_x10 != s_last_humid_x10) {
        char value[20];
        format_tenths_value(value, sizeof(value), humid_x10, humid_valid);
        draw_metric_card(124, "HUMID", value, "%", humid_valid, COLOR_AQUA);
        s_last_humid_valid = humid_valid;
        s_last_humid_x10 = humid_x10;
    }

    const bool light_valid = snapshot->environment_fresh &&
                             snapshot->environment.light_valid;
    const bool light_is_lux = snapshot->lux_verified;
    const int32_t light_value =
        light_valid ? (light_is_lux
                           ? tenths_from_float(snapshot->environment.light_lux)
                           : (int32_t)snapshot->environment.light_raw)
                    : 0;
    if (force || light_valid != s_last_light_valid ||
        light_is_lux != s_last_light_lux || light_value != s_last_light_value) {
        char value[20];
        if (light_valid && light_is_lux) {
            format_tenths_value(value, sizeof(value), light_value, true);
        } else if (light_valid) {
            (void)snprintf(value, sizeof(value), "%ld", (long)light_value);
        } else {
            (void)snprintf(value, sizeof(value), "--");
        }
        draw_small_card(8, light_is_lux ? "LIGHT LX" : "LIGHT CNT", value,
                        light_valid, COLOR_SUN);
        s_last_light_valid = light_valid;
        s_last_light_lux = light_is_lux;
        s_last_light_value = light_value;
    }

    const bool prox_valid = snapshot->environment_fresh &&
                            snapshot->environment.proximity_valid;
    const uint16_t prox = prox_valid ? snapshot->environment.proximity_raw : 0U;
    if (force || prox_valid != s_last_prox_valid || prox != s_last_prox) {
        char value[20];
        if (prox_valid) {
            (void)snprintf(value, sizeof(value), "%u", (unsigned)prox);
        } else {
            (void)snprintf(value, sizeof(value), "--");
        }
        draw_small_card(124, "PROX", value, prox_valid, COLOR_AQUA);
        s_last_prox_valid = prox_valid;
        s_last_prox = prox;
    }

    const bool motion_valid = snapshot->motion_fresh && snapshot->motion.valid;
    const bool motion_event = motion_valid && snapshot->motion.motion_event;
    const int32_t pitch_x10 =
        motion_valid ? tenths_from_float(snapshot->motion.pitch_deg) : 0;
    const int32_t roll_x10 =
        motion_valid ? tenths_from_float(snapshot->motion.roll_deg) : 0;
    if (force || motion_valid != s_last_motion_valid ||
        motion_event != s_last_motion_event || pitch_x10 != s_last_pitch_x10 ||
        roll_x10 != s_last_roll_x10) {
        s_last_motion_valid = motion_valid;
        s_last_motion_event = motion_event;
        s_last_pitch_x10 = pitch_x10;
        s_last_roll_x10 = roll_x10;
        draw_motion_card(snapshot);
    }

    if (force || snapshot->output_on != s_last_out_on ||
        snapshot->wifi_connected != s_last_wifi ||
        snapshot->mqtt_connected != s_last_mqtt ||
        snapshot->audio_rms != s_last_audio_rms ||
        snapshot->audio_frequency_hz != s_last_audio_freq) {
        draw_bottom_card(snapshot);
        s_last_out_on = snapshot->output_on;
        s_last_wifi = snapshot->wifi_connected;
        s_last_mqtt = snapshot->mqtt_connected;
        s_last_audio_rms = snapshot->audio_rms;
        s_last_audio_freq = snapshot->audio_frequency_hz;
    }

    s_drawn = true;
}
