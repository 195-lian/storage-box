/*
 * ESP32元器件收纳盒 V1.1 — board driver bring-up application.
 *
 * Uses official/maintained components:
 *   ESP-IDF esp_lcd (ST7789) + SPI/DMA
 *   espressif/esp_lvgl_port + lvgl/lvgl for the on-screen test page
 *   espressif/led_strip (RMT) for the WS2812-compatible J3 strip
 *   espressif/button for SW1/SW3 debounce and click events
 *   ESP-IDF ADC oneshot + calibration for BAT_SENSE
 */

#include "app_ui.h"
#include "app_network.h"
#include "box_bsp.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

static const char *TAG = "box_app";

#define DEMO_LED_COUNT 24

static void stop_with_error(const char *what, esp_err_t err)
{
    ESP_LOGE(TAG, "%s failed: %s (0x%x). Halting driver demo.", what, esp_err_to_name(err), err);
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}

void app_main(void)
{
    ESP_LOGI(TAG, "ESP32元器件收纳盒 V1.1 driver bring-up");

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition changed, erasing for a clean first start");
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err != ESP_OK) stop_with_error("nvs_flash_init", err);

    err = box_bsp_init();
    if (err != ESP_OK) stop_with_error("box_bsp_init", err);

    err = box_display_init();
    if (err != ESP_OK) stop_with_error("box_display_init", err);

    const bool input_ok = (err = box_input_init()) == ESP_OK;
    if (!input_ok) ESP_LOGW(TAG, "button component init failed: %s", esp_err_to_name(err));

    bool led_ok = (err = box_led_init(DEMO_LED_COUNT)) == ESP_OK;
    if (!led_ok) {
        ESP_LOGW(TAG, "LED strip RMT init failed: %s", esp_err_to_name(err));
    } else {
        /* Establish a known black frame. The 5 V LED rail remains OFF. */
        led_ok = (err = box_led_clear()) == ESP_OK;
        if (!led_ok) ESP_LOGW(TAG, "LED clear failed: %s", esp_err_to_name(err));
    }

    err = app_ui_start(led_ok, input_ok);
    if (err != ESP_OK) stop_with_error("app_ui_start", err);

    err = box_backlight_set(60);
    if (err != ESP_OK) ESP_LOGW(TAG, "backlight enable failed: %s", esp_err_to_name(err));

    err = app_network_start();
    if (err != ESP_OK) ESP_LOGW(TAG, "network/provisioning start failed: %s", esp_err_to_name(err));

    ESP_LOGI(TAG, "driver demo ready: display=ST7789 %dx%d, input=%s, LED=%s (touch not used)",
             BOX_LCD_H_RES, BOX_LCD_V_RES, input_ok ? "OK" : "FAIL", led_ok ? "OK" : "FAIL");
    ESP_LOGI(TAG, "SW3 raw level=%d (released should be 1; known board issue if 0)",
             box_input_is_down(BOX_BUTTON_USER) ? 0 : 1);

    int last_logged_mv = -1;
    for (;;) {
        int battery_mv = 0;
        const bool adc_ok = box_power_read_battery_mv(&battery_mv) == ESP_OK;
        app_network_tick();
        if (adc_ok && (last_logged_mv < 0 ||
                       battery_mv > last_logged_mv + 20 || battery_mv + 20 < last_logged_mv)) {
            ESP_LOGI(TAG, "BAT_SENSE: %d mV (VBUS=%d CHRG_N=%d)", battery_mv,
                     box_power_vbus_present(), box_power_charger_active());
            last_logged_mv = battery_mv;
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
