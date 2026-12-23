#pragma once

/*
 * Board support API for the ESP32元器件收纳盒 V1.1 main board.
 *
 * The display geometry and ST7789 choice follow the same 24-pin
 * "V9 screen" hardware used by the naonaozai-v9 board.  The physical panel is
 * 240x320 portrait; the panel and LVGL are configured for 320x240 landscape.
 * The first product version does not use the touch controller; only the
 * shared display/touch reset line is still controlled for the LCD.
 */

#include <stdbool.h>
#include <stdint.h>

#include "button_types.h"
#include "esp_err.h"
#include "esp_lcd_panel_dev.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "led_strip_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BOX_LCD_NATIVE_WIDTH  240
#define BOX_LCD_NATIVE_HEIGHT 320
#define BOX_LCD_H_RES         320
#define BOX_LCD_V_RES         240
#define BOX_LED_MAX_COUNT     300

/* Safe firmware target from the schematic note (hardware U10 limit is ~0.9 A). */
#define BOX_LED_CURRENT_BUDGET_MA 600

typedef enum {
    BOX_BUTTON_BOOT = 0, /* SW1, GPIO0, active low (also the BOOT strap) */
    BOX_BUTTON_USER,     /* SW3, GPIO6, active low */
    BOX_BUTTON_MAX,
} box_button_id_t;

/*
 * Put all board outputs in a safe state, configure the power-monitor inputs and
 * the battery ADC.  Call once before any other box_* initializer.
 */
esp_err_t box_bsp_init(void);

/* ------------------------------- display ------------------------------- */

/* Bring up U13 rail, shared reset, SPI bus, ST7789 and the backlight PWM.
 * The backlight is OFF (0%) when this returns. */
esp_err_t box_display_init(void);
esp_lcd_panel_io_handle_t box_display_io(void);
esp_lcd_panel_handle_t box_display_panel(void);

/* Active-low backlight PWM, 20 kHz, 0..100 %. 0 is fully off. */
esp_err_t box_backlight_set(uint8_t percent);
uint8_t box_backlight_get(void);

/* -------------------------- addressable LEDs --------------------------- */

/*
 * Initialize the official led_strip RMT backend on GPIO4 for WS2812-compatible
 * GRB pixels.  The strip power is normally J3 pin1 (5V_LED), enabled by U9 EN
 * (GPIO5) and U10 EN (GPIO21).  It stays off until box_led_set_power(true).
 *
 * set_pixel takes raw 8-bit components.  The caller must scale all three
 * channels by the same brightness factor and keep the total current below
 * BOX_LED_CURRENT_BUDGET_MA.
 */
esp_err_t box_led_init(uint16_t count);
esp_err_t box_led_set_power(bool on);
bool box_led_is_powered(void);
esp_err_t box_led_set_pixel(uint16_t index, uint8_t r, uint8_t g, uint8_t b);
esp_err_t box_led_set_all(uint8_t r, uint8_t g, uint8_t b);
esp_err_t box_led_show(void);
esp_err_t box_led_clear(void);
uint16_t box_led_count(void);

/* ------------------------------- buttons ------------------------------- */

/* Use Espressif's button component for debounce and click/long-press events. */
esp_err_t box_input_init(void);
button_handle_t box_input_get_button(box_button_id_t id);
bool box_input_is_down(box_button_id_t id);

/* ------------------------------- power --------------------------------- */

/* Configure VBUS_VALID (GPIO2), CHRG_N (GPIO7) and calibrated battery ADC
 * (GPIO1/ADC1_CH0, R53=R54=470 kOhm -> divide by 2). Called by box_bsp_init(). */
esp_err_t box_power_init(void);

/* U13 / TPS22919 LCD and touch rail enable (GPIO15, active high). */
esp_err_t box_power_lcd_enable(bool enable);
bool box_power_vbus_present(void);
bool box_power_charger_active(void);
esp_err_t box_power_read_battery_raw(int *raw_average);
esp_err_t box_power_read_battery_mv(int *battery_mv);

#ifdef __cplusplus
}
#endif
