#include "app_ai_config.h"

#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "ai_config";

#define AI_NVS_NAMESPACE "ai_cfg"
#define AI_DEFAULT_BASE_URL "https://api.deepseek.com/v1"
#define AI_DEFAULT_MODEL "deepseek-chat"

void app_ai_config_defaults(app_ai_config_t *config)
{
    if (config == NULL) return;
    memset(config, 0, sizeof(*config));
    strlcpy(config->base_url, AI_DEFAULT_BASE_URL, sizeof(config->base_url));
    strlcpy(config->model, AI_DEFAULT_MODEL, sizeof(config->model));
}

esp_err_t app_ai_config_load(app_ai_config_t *config)
{
    if (config == NULL) return ESP_ERR_INVALID_ARG;
    app_ai_config_defaults(config);

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(AI_NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    size_t len = sizeof(config->base_url);
    (void)nvs_get_str(nvs, "base_url", config->base_url, &len);
    len = sizeof(config->model);
    (void)nvs_get_str(nvs, "model", config->model, &len);
    len = sizeof(config->api_key);
    (void)nvs_get_str(nvs, "api_key", config->api_key, &len);
    nvs_close(nvs);
    return ESP_OK;
}

esp_err_t app_ai_config_save(const app_ai_config_t *config)
{
    if (config == NULL) return ESP_ERR_INVALID_ARG;
    const size_t base_len = strnlen(config->base_url, sizeof(config->base_url));
    const size_t model_len = strnlen(config->model, sizeof(config->model));
    const size_t key_len = strnlen(config->api_key, sizeof(config->api_key));
    if (base_len == 0 || base_len >= sizeof(config->base_url)) return ESP_ERR_INVALID_ARG;
    if (model_len == 0 || model_len >= sizeof(config->model)) return ESP_ERR_INVALID_ARG;
    if (key_len >= sizeof(config->api_key)) return ESP_ERR_INVALID_ARG;
    if (strncmp(config->base_url, "https://", 8) != 0 &&
        strncmp(config->base_url, "http://", 7) != 0) return ESP_ERR_INVALID_ARG;

    nvs_handle_t nvs;
    ESP_RETURN_ON_ERROR(nvs_open(AI_NVS_NAMESPACE, NVS_READWRITE, &nvs), TAG, "nvs_open");
    esp_err_t err = nvs_set_str(nvs, "base_url", config->base_url);
    if (err == ESP_OK) err = nvs_set_str(nvs, "model", config->model);
    if (err == ESP_OK) {
        if (config->api_key[0] != '\0') {
            err = nvs_set_str(nvs, "api_key", config->api_key);
        } else {
            esp_err_t erase_err = nvs_erase_key(nvs, "api_key");
            if (erase_err != ESP_OK && erase_err != ESP_ERR_NVS_NOT_FOUND) err = erase_err;
        }
    }
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "AI config saved: base_url=%s model=%s api_key_set=%d",
                 config->base_url, config->model, config->api_key[0] != '\0');
    } else {
        ESP_LOGE(TAG, "AI config save failed: %s", esp_err_to_name(err));
    }
    return err;
}
