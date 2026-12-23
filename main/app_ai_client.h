#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_AI_REPLY_MAX 1024
#define APP_AI_ERROR_MAX 256

typedef struct {
    bool ok;
    int http_status;
    int latency_ms;
    char reply[APP_AI_REPLY_MAX];
    char error[APP_AI_ERROR_MAX];
} app_ai_test_result_t;

/*
 * Minimal OpenAI-compatible chat/completions request using the currently saved
 * ai_cfg (base_url, model, api_key). Used to validate a key/model after a live
 * web update. The API key is never placed in logs or returned in out->error.
 */
esp_err_t app_ai_test_connection(app_ai_test_result_t *out);

/*
 * Generic OpenAI-compatible chat/completions call using the live NVS config.
 * Returns ESP_OK when HTTP 200 contains choices[0].message.content.
 */
esp_err_t app_ai_chat(const char *system_prompt, const char *user_prompt, char *reply,
                      size_t reply_cap, char *error, size_t error_cap, int *http_status,
                      int *latency_ms, int max_tokens);

#ifdef __cplusplus
}
#endif
