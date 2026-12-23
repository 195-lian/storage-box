#include "box_bsp.h"

#include "box_pins.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_common.h"
#include "esp_check.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_st7789.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "box_display";

#define LCD_HOST                SPI2_HOST
#define LCD_PIXEL_CLOCK_HZ      (40 * 1000 * 1000)
#define LCD_MAX_TRANSFER_LINES  80
#define BL_DUTY_MAX             1023
#define BL_FREQ_HZ              20000

static esp_lcd_panel_io_handle_t s_io;
static esp_lcd_panel_handle_t s_panel;
static bool s_backlight_ready;
static uint8_t s_backlight_percent;

static esp_err_t backlight_init_off(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = BL_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "backlight LEDC timer");

    const ledc_channel_config_t channel = {
        .gpio_num = BOX_PIN_LCD_BL_PWM,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = BL_DUTY_MAX, /* Q10 is a P-MOSFET: high = off */
        .hpoint = 0,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&channel), TAG, "backlight LEDC channel");
    s_backlight_ready = true;
    s_backlight_percent = 0;
    return ESP_OK;
}

esp_err_t box_backlight_set(uint8_t percent)
{
    if (!s_backlight_ready) return ESP_ERR_INVALID_STATE;
    if (percent > 100) return ESP_ERR_INVALID_ARG;
    const uint32_t duty = BL_DUTY_MAX - ((uint32_t)percent * BL_DUTY_MAX) / 100u;
    ESP_RETURN_ON_ERROR(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty),
                        TAG, "ledc_set_duty");
    ESP_RETURN_ON_ERROR(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0),
                        TAG, "ledc_update_duty");
    s_backlight_percent = percent;
    return ESP_OK;
}

uint8_t box_backlight_get(void)
{
    return s_backlight_percent;
}

esp_err_t box_display_init(void)
{
    if (s_panel != NULL) return ESP_OK;

    esp_err_t ret = box_power_lcd_enable(true);
    if (ret != ESP_OK) return ret;
    vTaskDelay(pdMS_TO_TICKS(5));

    /*
     * Shared LCD/touch reset on GPIO16 (U25 RSTN and J5 pin1). The schematic
     * recommends a longer release wait than the generic touch driver default.
     * The panel driver is then created with reset_gpio_num=NC and uses its
     * software reset only.
     */
    ESP_GOTO_ON_ERROR(gpio_set_level(BOX_PIN_TP_RST, 0), fail, TAG, "reset low");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_GOTO_ON_ERROR(gpio_set_level(BOX_PIN_TP_RST, 1), fail, TAG, "reset high");
    vTaskDelay(pdMS_TO_TICKS(120));

    const spi_bus_config_t bus = {
        .mosi_io_num = BOX_PIN_LCD_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = BOX_PIN_LCD_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = BOX_LCD_H_RES * LCD_MAX_TRANSFER_LINES * sizeof(uint16_t),
    };
    ESP_GOTO_ON_ERROR(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO), fail, TAG,
                      "SPI2 bus");

    const esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = BOX_PIN_LCD_CS,
        .dc_gpio_num = BOX_PIN_LCD_DC,
        .spi_mode = 0,
        .pclk_hz = LCD_PIXEL_CLOCK_HZ,
        .trans_queue_depth = 7,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_GOTO_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_cfg,
                                                &s_io),
                      fail, TAG, "LCD panel IO");

    const esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = GPIO_NUM_NC, /* shared reset was pulsed above */
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .data_endian = LCD_RGB_DATA_ENDIAN_BIG,
    };
    ESP_GOTO_ON_ERROR(esp_lcd_new_panel_st7789(s_io, &panel_cfg, &s_panel), fail, TAG,
                      "ST7789 panel");

    ESP_GOTO_ON_ERROR(esp_lcd_panel_reset(s_panel), fail, TAG, "panel software reset");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_init(s_panel), fail, TAG, "panel init");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_invert_color(s_panel, true), fail, TAG, "panel invert");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_swap_xy(s_panel, true), fail, TAG, "panel swap XY");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_mirror(s_panel, true, false), fail, TAG, "panel mirror");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel, true), fail, TAG, "panel display on");

    ESP_GOTO_ON_ERROR(backlight_init_off(), fail, TAG, "backlight init");

    ESP_LOGI(TAG, "ST7789 ready: native %dx%d, landscape %dx%d, SPI %d MHz, backlight off",
             BOX_LCD_NATIVE_WIDTH, BOX_LCD_NATIVE_HEIGHT, BOX_LCD_H_RES, BOX_LCD_V_RES,
             LCD_PIXEL_CLOCK_HZ / 1000000);
    return ESP_OK;

fail:
    ESP_LOGE(TAG, "display init failed: %s", esp_err_to_name(ret));
    if (s_panel) {
        esp_lcd_panel_del(s_panel);
        s_panel = NULL;
    }
    if (s_io) {
        esp_lcd_panel_io_del(s_io);
        s_io = NULL;
    }
    (void)box_power_lcd_enable(false);
    return ret;
}

esp_lcd_panel_io_handle_t box_display_io(void)
{
    return s_io;
}

esp_lcd_panel_handle_t box_display_panel(void)
{
    return s_panel;
}
