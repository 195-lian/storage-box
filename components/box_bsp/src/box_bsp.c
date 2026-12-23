#include "box_bsp.h"

#include "box_pins.h"
#include "esp_check.h"
#include "esp_log.h"
#include "driver/gpio.h"

static const char *TAG = "box_bsp";
static bool s_bsp_ready;

static esp_err_t safe_output_low(gpio_num_t pin)
{
    /* Write the latch before enabling the driver so the pin never glitches high. */
    (void)gpio_set_level(pin, 0);
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&config);
}

esp_err_t box_bsp_init(void)
{
    if (s_bsp_ready) return ESP_OK;

    /*
     * Low-risk defaults from the V1.1 schematic:
     *   U13 LCD rail off, display in reset, backlight pin left to R107 pull-up,
     *   LED boost/current switch off, LED data low, charger EN1 low (100 mA).
     * TP_SCL/TP_SDA are left untouched until the LCD rail is on; touching them
     * here with internal pull-ups would leak into the unpowered 3V3_LCD rail.
     */
    const gpio_num_t safe_low_pins[] = {
        BOX_PIN_LCD_DC,       BOX_PIN_LCD_CS,   BOX_PIN_LCD_MOSI,
        BOX_PIN_LCD_SCLK,     BOX_PIN_LCD_PWR_EN, BOX_PIN_TP_RST,
        BOX_PIN_LED_DATA,     BOX_PIN_LED_BOOST_EN, BOX_PIN_LED_SW_EN,
        BOX_PIN_BQ_EN1,
    };
    for (size_t i = 0; i < sizeof(safe_low_pins) / sizeof(safe_low_pins[0]); ++i) {
        ESP_RETURN_ON_ERROR(safe_output_low(safe_low_pins[i]), TAG,
                            "safe low GPIO%u", (unsigned)safe_low_pins[i]);
    }

    /*
     * GPIO14 is the active-low backlight gate.  R107 pulls it to 3V3_LCD when
     * released; leaving the pin high-Z keeps Q10 off until LEDC takes over.
     */
    ESP_RETURN_ON_ERROR(gpio_set_direction(BOX_PIN_LCD_BL_PWM, GPIO_MODE_INPUT), TAG,
                        "backlight pin high-Z");

    ESP_RETURN_ON_ERROR(box_power_init(), TAG, "power monitor/ADC");
    s_bsp_ready = true;
    ESP_LOGI(TAG, "BSP safe state ready (ST7789 320x240 landscape, WS2812 GPIO4; touch disabled)");
    return ESP_OK;
}
