#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_AI_BASE_URL_MAX 192
#define APP_AI_MODEL_MAX    96
#define APP_AI_API_KEY_MAX  256

/*
 * Personal-developer configuration stored in NVS namespace "ai_cfg".
 * The API key is stored in NVS as plain text by deliberate first-version choice;
 * use only a low-quota personal key and never log this struct.
 */
typedef struct {
    char base_url[APP_AI_BASE_URL_MAX];
    char model[APP_AI_MODEL_MAX];
    char api_key[APP_AI_API_KEY_MAX];
} app_ai_config_t;

void app_ai_config_defaults(app_ai_config_t *config);
esp_err_t app_ai_config_load(app_ai_config_t *config);
esp_err_t app_ai_config_save(const app_ai_config_t *config);

#ifdef __cplusplus
}
#endif
