#include "box_bsp.h"

#include "box_pins.h"
#include "button_gpio.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "iot_button.h"

static const char *TAG = "box_input";
static button_handle_t s_buttons[BOX_BUTTON_MAX];

static esp_err_t create_button(box_button_id_t id, gpio_num_t pin)
{
    const button_config_t button_cfg = {
        .long_press_time = 3000, /* SW1 long press is reserved for Wi-Fi reprovision */
        .short_press_time = 50,
    };
    const button_gpio_config_t gpio_cfg = {
        .gpio_num = pin,
        .active_level = 0, /* switches connect GPIO to GND */
        .enable_power_save = false,
        .disable_pull = false, /* internal pull-up; R50/R52 are external pull-ups */
    };
    return iot_button_new_gpio_device(&button_cfg, &gpio_cfg, &s_buttons[id]);
}

esp_err_t box_input_init(void)
{
    if (s_buttons[BOX_BUTTON_BOOT] != NULL) return ESP_OK;

    esp_err_t err = create_button(BOX_BUTTON_BOOT, BOX_PIN_BOOT_N);
    if (err != ESP_OK) return err;
    err = create_button(BOX_BUTTON_USER, BOX_PIN_USER_KEY_N);
    if (err != ESP_OK) {
        iot_button_delete(s_buttons[BOX_BUTTON_BOOT]);
        s_buttons[BOX_BUTTON_BOOT] = NULL;
        return err;
    }
    ESP_LOGI(TAG, "BOOT(SW1/GPIO%d) and USER(SW3/GPIO%d) registered with espressif/button",
             (int)BOX_PIN_BOOT_N, (int)BOX_PIN_USER_KEY_N);
    return ESP_OK;
}

button_handle_t box_input_get_button(box_button_id_t id)
{
    if (id >= BOX_BUTTON_MAX) return NULL;
    return s_buttons[id];
}

bool box_input_is_down(box_button_id_t id)
{
    if (id == BOX_BUTTON_BOOT) return gpio_get_level(BOX_PIN_BOOT_N) == 0;
    if (id == BOX_BUTTON_USER) return gpio_get_level(BOX_PIN_USER_KEY_N) == 0;
    return false;
}
