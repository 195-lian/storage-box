#include "app_ai_client.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app_ai_config.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "ai_client";

typedef struct {
    char *data;
    size_t cap;
    size_t len;
    bool overflow;
} http_response_buffer_t;

static esp_err_t http_event_handler(esp_http_client_event_t *event)
{
    if (event->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
    http_response_buffer_t *buf = event->user_data;
    if (buf == NULL || buf->data == NULL || event->data == NULL) return ESP_OK;
    if (buf->len + 1 + (size_t)event->data_len > buf->cap) {
        buf->overflow = true;
        return ESP_OK;
    }
    memcpy(buf->data + buf->len, event->data, (size_t)event->data_len);
    buf->len += (size_t)event->data_len;
    buf->data[buf->len] = '\0';
    return ESP_OK;
}

static void copy_text(char *dst, size_t cap, const char *src)
{
    if (cap == 0) return;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    strlcpy(dst, src, cap);
}

static void extract_api_error(const char *body, char *error, size_t error_cap)
{
    cJSON *root = cJSON_Parse(body);
    if (root != NULL) {
        cJSON *err = cJSON_GetObjectItemCaseSensitive(root, "error");
        cJSON *message = cJSON_GetObjectItemCaseSensitive(err, "message");
        if (cJSON_IsString(message) && message->valuestring) {
            copy_text(error, error_cap, message->valuestring);
            cJSON_Delete(root);
            return;
        }
        cJSON_Delete(root);
    }
    copy_text(error, error_cap, body);
    if (error[0] == '\0') copy_text(error, error_cap, "model API returned an error");
}

static void build_endpoint(const char *base_url, char *url, size_t url_cap)
{
    size_t len = strlen(base_url);
    while (len > 0 && base_url[len - 1] == '/') --len;
    snprintf(url, url_cap, "%.*s/chat/completions", (int)len, base_url);
}

static char *build_chat_request(const char *model, const char *system_prompt,
                                const char *user_prompt, int max_tokens)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return NULL;
    cJSON_AddStringToObject(root, "model", model);
    cJSON *messages = cJSON_AddArrayToObject(root, "messages");
    cJSON *system = cJSON_CreateObject();
    cJSON_AddStringToObject(system, "role", "system");
    cJSON_AddStringToObject(system, "content", system_prompt);
    cJSON_AddItemToArray(messages, system);
    cJSON *user = cJSON_CreateObject();
    cJSON_AddStringToObject(user, "role", "user");
    cJSON_AddStringToObject(user, "content", user_prompt);
    cJSON_AddItemToArray(messages, user);
    cJSON_AddNumberToObject(root, "max_tokens", max_tokens);
    cJSON_AddNumberToObject(root, "temperature", 0);
    cJSON_AddBoolToObject(root, "stream", false);
    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return text;
}

esp_err_t app_ai_chat(const char *system_prompt, const char *user_prompt, char *reply,
                      size_t reply_cap, char *error, size_t error_cap, int *http_status,
                      int *latency_ms, int max_tokens)
{
    if (system_prompt == NULL || user_prompt == NULL || reply == NULL || reply_cap == 0 ||
        error == NULL || error_cap == 0) return ESP_ERR_INVALID_ARG;
    reply[0] = '\0';
    error[0] = '\0';
    if (http_status) *http_status = 0;
    if (latency_ms) *latency_ms = 0;

    app_ai_config_t cfg;
    if (app_ai_config_load(&cfg) != ESP_OK) {
        copy_text(error, error_cap, "读取设备 AI 配置失败");
        return ESP_FAIL;
    }
    if (cfg.api_key[0] == '\0') {
        copy_text(error, error_cap, "尚未设置 API Key，请先保存配置");
        return ESP_ERR_INVALID_STATE;
    }
    if (strncmp(cfg.base_url, "https://", 8) != 0 &&
        strncmp(cfg.base_url, "http://", 7) != 0) {
        copy_text(error, error_cap, "API 地址格式无效");
        return ESP_ERR_INVALID_ARG;
    }

    /* A fresh boot has no wall-clock until SNTP has synchronized. HTTPS with
     * the certificate bundle needs a valid time, so give SNTP a short window. */
    for (int i = 0; i < 30 && time(NULL) < 1700000000; ++i) {
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if (time(NULL) < 1700000000) {
        copy_text(error, error_cap,
                  "系统时间尚未同步，无法验证 HTTPS 证书；请稍等再试或检查外网/NTP");
        return ESP_ERR_INVALID_STATE;
    }

    char url[APP_AI_BASE_URL_MAX + 32];
    build_endpoint(cfg.base_url, url, sizeof(url));
    char *body = build_chat_request(cfg.model, system_prompt, user_prompt, max_tokens);
    if (body == NULL) {
        copy_text(error, error_cap, "请求 JSON 构造失败");
        return ESP_ERR_NO_MEM;
    }
    char *response = calloc(1, 16384);
    if (response == NULL) {
        cJSON_free(body);
        copy_text(error, error_cap, "内存不足");
        return ESP_ERR_NO_MEM;
    }
    char auth[APP_AI_API_KEY_MAX + 16];
    snprintf(auth, sizeof(auth), "Bearer %s", cfg.api_key);

    http_response_buffer_t capture = {.data = response, .cap = 16384, .len = 0};
    const esp_http_client_config_t http_cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 25000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 2048,
        .buffer_size_tx = 2048,
        .event_handler = http_event_handler,
        .user_data = &capture,
    };

    esp_err_t err = ESP_OK;
    esp_http_client_handle_t client = esp_http_client_init(&http_cfg);
    if (client == NULL) {
        err = ESP_ERR_NO_MEM;
        copy_text(error, error_cap, "HTTPS 客户端初始化失败");
        goto cleanup;
    }
    if (esp_http_client_set_header(client, "Content-Type", "application/json") != ESP_OK ||
        esp_http_client_set_header(client, "Accept", "application/json") != ESP_OK ||
        esp_http_client_set_header(client, "Authorization", auth) != ESP_OK ||
        esp_http_client_set_post_field(client, body, (int)strlen(body)) != ESP_OK) {
        copy_text(error, error_cap, "设置 HTTPS 请求头失败");
        esp_http_client_cleanup(client);
        err = ESP_FAIL;
        goto cleanup;
    }
    memset(auth, 0, sizeof(auth));
    ESP_LOGI(TAG, "POST %s model=%s max_tokens=%d (API key hidden)", url, cfg.model, max_tokens);
    const int64_t start = esp_timer_get_time();
    err = esp_http_client_perform(client);
    const int measured_latency = (int)((esp_timer_get_time() - start) / 1000);
    const int measured_status = esp_http_client_get_status_code(client);
    if (latency_ms) *latency_ms = measured_latency;
    if (http_status) *http_status = measured_status;
    if (err != ESP_OK) {
        copy_text(error, error_cap, esp_err_to_name(err));
        ESP_LOGW(TAG, "HTTP perform failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        goto cleanup;
    }
    if (capture.overflow) {
        copy_text(error, error_cap, "模型返回内容过大");
        err = ESP_ERR_NO_MEM;
        esp_http_client_cleanup(client);
        goto cleanup;
    }
    if (measured_status != 200) {
        extract_api_error(response, error, error_cap);
        ESP_LOGW(TAG, "model API HTTP %d: %s", measured_status, error);
        err = ESP_FAIL;
        esp_http_client_cleanup(client);
        goto cleanup;
    }
    cJSON *root = cJSON_Parse(response);
    cJSON *choices = root ? cJSON_GetObjectItemCaseSensitive(root, "choices") : NULL;
    cJSON *first = cJSON_IsArray(choices) ? cJSON_GetArrayItem(choices, 0) : NULL;
    cJSON *message = first ? cJSON_GetObjectItemCaseSensitive(first, "message") : NULL;
    cJSON *content = message ? cJSON_GetObjectItemCaseSensitive(message, "content") : NULL;
    if (!cJSON_IsString(content) || content->valuestring == NULL) {
        copy_text(error, error_cap, "模型响应中没有 choices[0].message.content");
        err = ESP_FAIL;
    } else {
        copy_text(reply, reply_cap, content->valuestring);
        err = ESP_OK;
        ESP_LOGI(TAG, "model API OK: HTTP %d, %d ms, content_len=%u", measured_status,
                 measured_latency, (unsigned)strlen(content->valuestring));
    }
    if (root) cJSON_Delete(root);
    esp_http_client_cleanup(client);

cleanup:
    memset(auth, 0, sizeof(auth));
    cJSON_free(body);
    free(response);
    return err;
}

esp_err_t app_ai_test_connection(app_ai_test_result_t *out)
{
    if (out == NULL) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    const esp_err_t err = app_ai_chat(
        "You are a connectivity probe. Reply with exactly the single word OK.",
        "ping", out->reply, sizeof(out->reply), out->error, sizeof(out->error),
        &out->http_status, &out->latency_ms, 8);
    out->ok = err == ESP_OK;
    return err;
}
