#include "box_bsp.h"

#include "box_pins.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "led_strip_rmt.h"

static const char *TAG = "box_led";

#define LED_RMT_RESOLUTION_HZ 10000000

static led_strip_handle_t s_strip;
static uint16_t s_led_count;
static bool s_led_powered;

esp_err_t box_led_init(uint16_t count)
{
    if (count == 0 || count > BOX_LED_MAX_COUNT) return ESP_ERR_INVALID_ARG;
    if (s_strip != NULL) return ESP_ERR_INVALID_STATE;

    /* J3 pin2 DIN is driven by U11 (74AHCT1G125, always enabled) from GPIO4.
     * The strip is 5 V WS2812-compatible, GRB byte order. U9/U10 stay off here. */
    const led_strip_config_t strip_cfg = {
        .strip_gpio_num = BOX_PIN_LED_DATA,
        .max_leds = count,
        .led_model = LED_MODEL_WS2812,
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
        .flags = {
            .invert_out = false,
        },
    };
    const led_strip_rmt_config_t rmt_cfg = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = LED_RMT_RESOLUTION_HZ,
        .mem_block_symbols = 64,
        .flags = {
            .with_dma = false,
        },
    };
    esp_err_t err = led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &s_strip);
    if (err != ESP_OK) return err;
    s_led_count = count;
    ESP_LOGI(TAG, "WS2812 strip ready: %u pixels on GPIO%d via espressif/led_strip RMT",
             (unsigned)count, (int)BOX_PIN_LED_DATA);
    return ESP_OK;
}

esp_err_t box_led_set_power(bool on)
{
    if (on) {
        /* TPS61023 boost first, then TPS2553 current switch. Both EN are active high. */
        ESP_RETURN_ON_ERROR(gpio_set_level(BOX_PIN_LED_BOOST_EN, 1), TAG, "boost enable");
        vTaskDelay(pdMS_TO_TICKS(10));
        ESP_RETURN_ON_ERROR(gpio_set_level(BOX_PIN_LED_SW_EN, 1), TAG, "strip switch enable");
        vTaskDelay(pdMS_TO_TICKS(2));
        s_led_powered = true;
    } else {
        (void)gpio_set_level(BOX_PIN_LED_SW_EN, 0);
        vTaskDelay(pdMS_TO_TICKS(2));
        (void)gpio_set_level(BOX_PIN_LED_BOOST_EN, 0);
        s_led_powered = false;
    }
    return ESP_OK;
}

bool box_led_is_powered(void)
{
    return s_led_powered;
}

esp_err_t box_led_set_pixel(uint16_t index, uint8_t r, uint8_t g, uint8_t b)
{
    if (s_strip == NULL) return ESP_ERR_INVALID_STATE;
    if (index >= s_led_count) return ESP_ERR_INVALID_ARG;
    return led_strip_set_pixel(s_strip, index, r, g, b);
}

esp_err_t box_led_set_all(uint8_t r, uint8_t g, uint8_t b)
{
    if (s_strip == NULL) return ESP_ERR_INVALID_STATE;
    for (uint16_t i = 0; i < s_led_count; ++i) {
        ESP_RETURN_ON_ERROR(led_strip_set_pixel(s_strip, i, r, g, b), TAG,
                            "set pixel %u", (unsigned)i);
    }
    return ESP_OK;
}

esp_err_t box_led_show(void)
{
    if (s_strip == NULL) return ESP_ERR_INVALID_STATE;
    return led_strip_refresh(s_strip);
}

esp_err_t box_led_clear(void)
{
    if (s_strip == NULL) return ESP_ERR_INVALID_STATE;
    return led_strip_clear(s_strip);
}

uint16_t box_led_count(void)
{
    return s_led_count;
}
