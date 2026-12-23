#include "box_bsp.h"

#include "box_pins.h"
#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "box_power";

static adc_oneshot_unit_handle_t s_adc;
static adc_channel_t s_adc_channel;
static adc_cali_handle_t s_adc_cali;
static bool s_power_ready;
static bool s_calibrated;

esp_err_t box_power_init(void)
{
    if (s_power_ready) return ESP_OK;

    const gpio_config_t inputs = {
        .pin_bit_mask = (1ULL << BOX_PIN_VBUS_VALID) | (1ULL << BOX_PIN_CHRG_N),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&inputs), TAG, "VBUS_VALID/CHRG_N inputs");

    adc_unit_t unit = ADC_UNIT_1;
    esp_err_t err = adc_oneshot_io_to_channel(BOX_PIN_BAT_SENSE, &unit, &s_adc_channel);
    ESP_RETURN_ON_ERROR(err, TAG, "map GPIO%d to ADC channel", (int)BOX_PIN_BAT_SENSE);

    const adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = unit,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_cfg, &s_adc), TAG, "ADC unit");

    const adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    err = adc_oneshot_config_channel(s_adc, s_adc_channel, &chan_cfg);
    if (err != ESP_OK) goto fail;

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = unit,
        .chan = s_adc_channel,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    err = adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_adc_cali);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    const adc_cali_line_fitting_config_t cali_cfg = {
        .unit_id = unit,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    err = adc_cali_create_scheme_line_fitting(&cali_cfg, &s_adc_cali);
#else
#error "This ESP-IDF target has no ADC calibration scheme"
#endif
    if (err != ESP_OK) goto fail;

    s_calibrated = true;
    s_power_ready = true;
    ESP_LOGI(TAG, "battery ADC GPIO%d ready (curve calibration=%d)", (int)BOX_PIN_BAT_SENSE,
             s_calibrated);
    return ESP_OK;

fail:
    ESP_LOGE(TAG, "battery ADC init failed: %s", esp_err_to_name(err));
    if (s_adc) {
        adc_oneshot_del_unit(s_adc);
        s_adc = NULL;
    }
    return err;
}

esp_err_t box_power_lcd_enable(bool enable)
{
    /* GPIO15 is configured as output by box_bsp_init(). U13 ON is active high. */
    return gpio_set_level(BOX_PIN_LCD_PWR_EN, enable ? 1 : 0);
}

bool box_power_vbus_present(void)
{
    return gpio_get_level(BOX_PIN_VBUS_VALID) == 1;
}

bool box_power_charger_active(void)
{
    /* BQ24074 CHG# pulls CHG_OD low while charging; Q7 transfers that low level
     * to CHRG_N, which has an external 10 kOhm pull-up to 3V3_SYS. */
    return gpio_get_level(BOX_PIN_CHRG_N) == 0;
}

static esp_err_t read_battery_raw_average(int *raw_average)
{
    if (!s_power_ready || raw_average == NULL) return ESP_ERR_INVALID_STATE;
    int32_t sum = 0;
    for (int i = 0; i < 32; ++i) {
        int raw = 0;
        ESP_RETURN_ON_ERROR(adc_oneshot_read(s_adc, s_adc_channel, &raw), TAG, "ADC read");
        sum += raw;
    }
    *raw_average = (int)(sum / 32);
    return ESP_OK;
}

esp_err_t box_power_read_battery_raw(int *raw_average)
{
    return read_battery_raw_average(raw_average);
}

esp_err_t box_power_read_battery_mv(int *battery_mv)
{
    if (!s_power_ready || !s_calibrated || battery_mv == NULL) return ESP_ERR_INVALID_STATE;
    int raw = 0;
    ESP_RETURN_ON_ERROR(read_battery_raw_average(&raw), TAG, "ADC average");
    int pin_mv = 0;
    ESP_RETURN_ON_ERROR(adc_cali_raw_to_voltage(s_adc_cali, raw, &pin_mv), TAG, "ADC calibrate");

    /* BAT -> Q8 -> R53 470 kOhm -> BAT_SENSE -> R54 470 kOhm -> GND. */
    *battery_mv = pin_mv * 2;
    return ESP_OK;
}
