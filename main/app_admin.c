#include "app_admin.h"

#include <stdlib.h>
#include <string.h>

#include "app_ai_config.h"
#include "app_ai_client.h"
#include "app_assistant.h"
#include "app_finder.h"
#include "app_inventory.h"
#include "app_network.h"
#include "app_ui.h"
#include "box_bsp.h"
#include "cJSON.h"
#include "esp_check.h"
#include "esp_http_server.h"
#include "esp_log.h"

static const char *TAG = "app_admin";

extern const char admin_html_start[] asm("_binary_admin_html_start");

static httpd_handle_t s_server;

static esp_err_t send_json_text(httpd_req_t *req, const char *text)
{
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, text);
}

static char *receive_json_body(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > 20000) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid content length");
        return NULL;
    }
    char *body = malloc(req->content_len + 1);
    if (body == NULL) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no memory");
        return NULL;
    }
    size_t got = 0;
    while (got < req->content_len) {
        const int n = httpd_req_recv(req, body + got, req->content_len - got);
        if (n <= 0) {
            free(body);
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body receive failed");
            return NULL;
        }
        got += (size_t)n;
    }
    body[got] = '\0';
    return body;
}

static esp_err_t index_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, admin_html_start, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t api_config_get(httpd_req_t *req)
{
    app_ai_config_t cfg;
    app_ai_config_load(&cfg);
    app_network_info_t net;
    app_network_get_info(&net);

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "base_url", cfg.base_url);
    cJSON_AddStringToObject(root, "model", cfg.model);
    cJSON_AddBoolToObject(root, "api_key_set", cfg.api_key[0] != '\0');
    cJSON_AddBoolToObject(root, "connected", net.connected);
    cJSON_AddStringToObject(root, "wifi_ssid", net.ssid);
    cJSON_AddStringToObject(root, "wifi_ip", net.ip);
    cJSON_AddStringToObject(root, "wifi_mode",
                            net.mode == APP_NETWORK_MODE_STATION ? "station" : "config_ap");
    cJSON_AddNumberToObject(root, "max_base_url", APP_AI_BASE_URL_MAX - 1);
    cJSON_AddNumberToObject(root, "max_model", APP_AI_MODEL_MAX - 1);
    cJSON_AddNumberToObject(root, "max_api_key", APP_AI_API_KEY_MAX - 1);
    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t err = send_json_text(req, text);
    cJSON_free(text);
    return err;
}

static esp_err_t api_config_post(httpd_req_t *req)
{
    char *body = receive_json_body(req);
    if (body == NULL) return ESP_FAIL;
    cJSON *json = cJSON_Parse(body);
    free(body);
    if (json == NULL) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid JSON");
        return ESP_FAIL;
    }

    app_ai_config_t cfg;
    app_ai_config_load(&cfg);
    cJSON *base_url = cJSON_GetObjectItemCaseSensitive(json, "base_url");
    cJSON *model = cJSON_GetObjectItemCaseSensitive(json, "model");
    cJSON *api_key = cJSON_GetObjectItemCaseSensitive(json, "api_key");
    cJSON *clear_key = cJSON_GetObjectItemCaseSensitive(json, "clear_api_key");

    bool valid = cJSON_IsString(base_url) && base_url->valuestring &&
                 cJSON_IsString(model) && model->valuestring &&
                 strlen(base_url->valuestring) < sizeof(cfg.base_url) &&
                 strlen(model->valuestring) < sizeof(cfg.model);
    if (valid) {
        strlcpy(cfg.base_url, base_url->valuestring, sizeof(cfg.base_url));
        strlcpy(cfg.model, model->valuestring, sizeof(cfg.model));
        if (cJSON_IsTrue(clear_key)) {
            cfg.api_key[0] = '\0';
        } else if (cJSON_IsString(api_key) && api_key->valuestring &&
                   api_key->valuestring[0] != '\0') {
            if (strlen(api_key->valuestring) >= sizeof(cfg.api_key)) {
                valid = false;
            } else {
                strlcpy(cfg.api_key, api_key->valuestring, sizeof(cfg.api_key));
            }
        }
    }

    cJSON *reply = cJSON_CreateObject();
    if (reply == NULL) {
        cJSON_Delete(json);
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = ESP_OK;
    if (valid) {
        err = app_ai_config_save(&cfg);
        valid = err == ESP_OK;
        if (valid) app_ui_refresh_summary();
    }
    if (!valid) {
        cJSON_AddBoolToObject(reply, "success", false);
        cJSON_AddStringToObject(reply, "error",
                                "配置无效：URL 必须是 http:// 或 https:// 开头，字段不能为空或过长");
        httpd_resp_set_status(req, "400 Bad Request");
    } else {
        cJSON_AddBoolToObject(reply, "success", true);
        cJSON_AddStringToObject(reply, "message", "已保存，下次 AI 请求直接使用新配置");
        cJSON_AddBoolToObject(reply, "api_key_set", cfg.api_key[0] != '\0');
    }
    char *text = cJSON_PrintUnformatted(reply);
    cJSON_Delete(reply);
    cJSON_Delete(json);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t send_err = send_json_text(req, text);
    cJSON_free(text);
    return send_err;
}

static esp_err_t api_wifi_reset_post(httpd_req_t *req)
{
    /*
     * Reply first, then clear only the Wi-Fi namespace and restart. The AI
     * base URL/model/API key in namespace ai_cfg are intentionally preserved.
     */
    const esp_err_t err = send_json_text(
        req, "{\"success\":true,\"message\":\"设备正在重启进入配网模式，已保存的 Wi-Fi 列表会保留\"}");
    app_network_request_reprovision();
    return err;
}

static esp_err_t api_test_post(httpd_req_t *req)
{
    app_ai_test_result_t *result = calloc(1, sizeof(*result));
    if (result == NULL) return ESP_ERR_NO_MEM;
    (void)app_ai_test_connection(result);

    cJSON *reply = cJSON_CreateObject();
    if (reply == NULL) {
        free(result);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddBoolToObject(reply, "success", result->ok);
    cJSON_AddNumberToObject(reply, "http_status", result->http_status);
    cJSON_AddNumberToObject(reply, "latency_ms", result->latency_ms);
    if (result->ok) {
        cJSON_AddStringToObject(reply, "reply", result->reply);
    } else {
        cJSON_AddStringToObject(reply, "error", result->error);
        httpd_resp_set_status(req, result->http_status > 0 ? "502 Bad Gateway"
                                                           : "500 Internal Server Error");
    }
    char *text = cJSON_PrintUnformatted(reply);
    cJSON_Delete(reply);
    free(result);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t err = send_json_text(req, text);
    cJSON_free(text);
    return err;
}

static cJSON *inventory_item_json(const app_inventory_item_t *item)
{
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) return NULL;
    cJSON_AddStringToObject(obj, "id", item->id);
    cJSON_AddStringToObject(obj, "name", item->name);
    cJSON_AddStringToObject(obj, "model", item->model);
    cJSON_AddStringToObject(obj, "package", item->package);
    cJSON_AddStringToObject(obj, "value", item->value);
    cJSON_AddStringToObject(obj, "slot", item->slot);
    cJSON_AddNumberToObject(obj, "quantity", item->quantity);
    cJSON_AddNumberToObject(obj, "min_quantity", item->min_quantity);
    cJSON_AddNumberToObject(obj, "led_index", item->led_index);
    return obj;
}

static esp_err_t api_inventory_get(httpd_req_t *req)
{
    app_inventory_t *inv = calloc(1, sizeof(*inv));
    if (inv == NULL) return ESP_ERR_NO_MEM;
    esp_err_t err = app_inventory_load(inv);
    if (err != ESP_OK) {
        free(inv);
        return send_json_text(req, "{\"success\":false,\"error\":\"读取库存失败\"}");
    }
    char *text = app_inventory_to_json(inv);
    free(inv);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t send_err = send_json_text(req, text);
    cJSON_free(text);
    return send_err;
}

static esp_err_t api_inventory_post(httpd_req_t *req)
{
    char *body = receive_json_body(req);
    if (body == NULL) return ESP_FAIL;
    app_inventory_t *inv = calloc(1, sizeof(*inv));
    if (inv == NULL) {
        free(body);
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = app_inventory_parse_json(body, inv);
    free(body);
    if (err == ESP_OK) err = app_inventory_save(inv);
    const size_t count = inv->count;
    free(inv);
    if (err == ESP_OK) app_ui_refresh_summary();
    cJSON *reply = cJSON_CreateObject();
    if (reply == NULL) return ESP_ERR_NO_MEM;
    cJSON_AddBoolToObject(reply, "success", err == ESP_OK);
    if (err == ESP_OK) {
        cJSON_AddNumberToObject(reply, "count", count);
        cJSON_AddStringToObject(reply, "message", "库存已保存到设备 NVS");
    } else {
        cJSON_AddStringToObject(reply, "error",
                                "库存 JSON 无效：检查 id 唯一、字段长度、数量非负、led_index 合法");
        httpd_resp_set_status(req, "400 Bad Request");
    }
    char *text = cJSON_PrintUnformatted(reply);
    cJSON_Delete(reply);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t send_err = send_json_text(req, text);
    cJSON_free(text);
    return send_err;
}

static void locate_clear(void)
{
    if (box_led_count() > 0) {
        (void)box_led_clear();
        (void)box_led_set_power(false);
    }
}

static esp_err_t locate_item(const app_inventory_item_t *item)
{
    if (item->led_index < 0 || item->led_index >= box_led_count()) return ESP_ERR_INVALID_ARG;
    esp_err_t err = box_led_set_power(true);
    if (err != ESP_OK) return err;
    err = box_led_clear();
    if (err == ESP_OK) err = box_led_set_pixel((uint16_t)item->led_index, 0, 48, 0);
    if (err == ESP_OK) err = box_led_show();
    return err;
}

static esp_err_t api_find_post(httpd_req_t *req)
{
    char *body = receive_json_body(req);
    if (body == NULL) return ESP_FAIL;
    cJSON *json = cJSON_Parse(body);
    free(body);
    if (json == NULL) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid JSON");
        return ESP_FAIL;
    }
    cJSON *query_item = cJSON_GetObjectItemCaseSensitive(json, "query");
    if (!cJSON_IsString(query_item) || query_item->valuestring == NULL ||
        query_item->valuestring[0] == '\0' || strlen(query_item->valuestring) >= APP_FIND_QUERY_MAX) {
        cJSON_Delete(json);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "query must be 1..255 characters");
        return ESP_FAIL;
    }
    char query[APP_FIND_QUERY_MAX];
    strlcpy(query, query_item->valuestring, sizeof(query));
    cJSON_Delete(json);
    app_ui_show_searching(query);

    app_inventory_t *inv = calloc(1, sizeof(*inv));
    app_find_result_t *result = calloc(1, sizeof(*result));
    if (inv == NULL || result == NULL) {
        free(inv);
        free(result);
        app_ui_show_error();
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = app_inventory_load(inv);
    if (err == ESP_OK) err = app_finder_run(query, inv, result);
    if (err != ESP_OK && result->error[0] == '\0') {
        strlcpy(result->error, "读取本地库存失败", sizeof(result->error));
    }

    cJSON *reply = cJSON_CreateObject();
    if (reply == NULL) {
        free(inv);
        free(result);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddStringToObject(reply, "query", query);
    cJSON_AddNumberToObject(reply, "http_status", result->http_status);
    cJSON_AddNumberToObject(reply, "latency_ms", result->latency_ms);
    cJSON_AddStringToObject(reply, "ai_reply", result->ai_reply);

    if (err != ESP_OK) {
        locate_clear();
        app_ui_show_error();
        cJSON_AddBoolToObject(reply, "success", false);
        cJSON_AddStringToObject(reply, "error", result->error);
        char *text = cJSON_PrintUnformatted(reply);
        cJSON_Delete(reply);
        if (text == NULL) {
            free(inv);
            free(result);
            return ESP_ERR_NO_MEM;
        }
        httpd_resp_set_status(req, "502 Bad Gateway");
        const esp_err_t send_err = send_json_text(req, text);
        cJSON_free(text);
        free(inv);
        free(result);
        return send_err;
    }

    cJSON_AddBoolToObject(reply, "success", true);
    cJSON_AddBoolToObject(reply, "found", result->found);
    cJSON_AddNumberToObject(reply, "match_count", result->match_count);
    cJSON_AddItemToObject(reply, "matches", cJSON_CreateArray());
    cJSON *matches = cJSON_GetObjectItemCaseSensitive(reply, "matches");
    for (int i = 0; i < result->match_count; ++i) {
        const int index = result->match_indices[i];
        if (index < 0 || (size_t)index >= inv->count) continue;
        cJSON *obj = inventory_item_json(&inv->items[index]);
        if (obj != NULL) cJSON_AddItemToArray(matches, obj);
    }

    bool led_applied = false;
    if (result->found && result->primary_index >= 0 && (size_t)result->primary_index < inv->count) {
        const app_inventory_item_t *item = &inv->items[result->primary_index];
        err = locate_item(item);
        led_applied = err == ESP_OK;
        cJSON_AddNumberToObject(reply, "led_index", item->led_index);
        cJSON_AddBoolToObject(reply, "led_applied", led_applied);
        if (!led_applied) cJSON_AddStringToObject(reply, "led_error", esp_err_to_name(err));
        app_ui_show_found(item, result->match_count, result->latency_ms);
    } else {
        locate_clear();
        cJSON_AddNumberToObject(reply, "led_index", -1);
        cJSON_AddBoolToObject(reply, "led_applied", false);
        app_ui_show_not_found(query);
    }
    char *text = cJSON_PrintUnformatted(reply);
    cJSON_Delete(reply);
    free(inv);
    free(result);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t send_err = send_json_text(req, text);
    cJSON_free(text);
    return send_err;
}

static esp_err_t api_assistant_post(httpd_req_t *req)
{
    char *body = receive_json_body(req);
    if (body == NULL) return ESP_FAIL;
    cJSON *json = cJSON_Parse(body);
    free(body);
    if (json == NULL) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid JSON");
        return ESP_FAIL;
    }
    cJSON *message_item = cJSON_GetObjectItemCaseSensitive(json, "message");
    if (!cJSON_IsString(message_item) || message_item->valuestring == NULL ||
        message_item->valuestring[0] == '\0' ||
        strlen(message_item->valuestring) >= APP_ASSISTANT_MESSAGE_MAX) {
        cJSON_Delete(json);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "message must be 1..319 characters");
        return ESP_FAIL;
    }
    char message[APP_ASSISTANT_MESSAGE_MAX];
    strlcpy(message, message_item->valuestring, sizeof(message));
    cJSON *history_item = cJSON_GetObjectItemCaseSensitive(json, "history");
    char *history_text = cJSON_IsArray(history_item)
                             ? cJSON_PrintUnformatted(history_item) : NULL;
    cJSON_Delete(json);

    app_ui_show_searching(message);
    app_inventory_t *inv = calloc(1, sizeof(*inv));
    app_assistant_result_t *result = calloc(1, sizeof(*result));
    cJSON *reply = cJSON_CreateObject();
    if (inv == NULL || result == NULL || reply == NULL) {
        free(history_text);
        free(inv);
        free(result);
        cJSON_Delete(reply);
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = app_inventory_load(inv);
    if (err == ESP_OK) {
        err = app_assistant_process(message, history_text, inv, result);
    } else {
        strlcpy(result->error, "读取本地库存失败", sizeof(result->error));
    }
    cJSON_free(history_text);

    cJSON_AddStringToObject(reply, "action", result->action);
    cJSON_AddStringToObject(reply, "reply", result->reply);
    cJSON_AddNumberToObject(reply, "http_status", result->http_status);
    cJSON_AddNumberToObject(reply, "latency_ms", result->latency_ms);
    cJSON_AddBoolToObject(reply, "changed", result->changed);
    cJSON_AddBoolToObject(reply, "requires_confirmation", result->requires_confirmation);

    if (err != ESP_OK) {
        locate_clear();
        app_ui_show_error();
        cJSON_AddBoolToObject(reply, "success", false);
        cJSON_AddStringToObject(reply, "error",
                                result->error[0] ? result->error : "AI 暂时不可用");
        cJSON_AddStringToObject(reply, "reply",
                                "AI 暂时不可用。请稍后重试，或在下面的“手动查找”里直接搜索本地库存。");
        cJSON_AddStringToObject(reply, "fallback", "manual");
        httpd_resp_set_status(req, "502 Bad Gateway");
    } else {
        cJSON_AddBoolToObject(reply, "success", true);
        if (strcmp(result->action, "find") == 0) {
            cJSON_AddBoolToObject(reply, "found", result->found);
            cJSON_AddNumberToObject(reply, "match_count", result->match_count);
            cJSON_AddItemToObject(reply, "matches", cJSON_CreateArray());
            cJSON *matches = cJSON_GetObjectItemCaseSensitive(reply, "matches");
            for (int i = 0; i < result->match_count; ++i) {
                const int index = result->match_indices[i];
                if (index < 0 || (size_t)index >= inv->count) continue;
                cJSON *obj = inventory_item_json(&inv->items[index]);
                if (obj != NULL) cJSON_AddItemToArray(matches, obj);
            }
            if (result->found && result->primary_index >= 0 &&
                (size_t)result->primary_index < inv->count) {
                const app_inventory_item_t *item = &inv->items[result->primary_index];
                const esp_err_t led_err = locate_item(item);
                cJSON_AddNumberToObject(reply, "led_index", item->led_index);
                cJSON_AddBoolToObject(reply, "led_applied", led_err == ESP_OK);
                if (led_err != ESP_OK) {
                    cJSON_AddStringToObject(reply, "led_error", esp_err_to_name(led_err));
                }
                app_ui_show_found(item, result->match_count, result->latency_ms);
            } else {
                locate_clear();
                cJSON_AddNumberToObject(reply, "led_index", -1);
                cJSON_AddBoolToObject(reply, "led_applied", false);
                app_ui_show_not_found(message);
            }
        } else {
            locate_clear();
            if (result->changed) app_ui_refresh_summary();
            app_ui_show_idle();
            if (result->primary_index >= 0 && (size_t)result->primary_index < inv->count) {
                cJSON_AddItemToObject(reply, "item",
                                      inventory_item_json(&inv->items[result->primary_index]));
            }
            if (strcmp(result->action, "delete_confirm") == 0) {
                cJSON_AddStringToObject(reply, "pending_delete_id", result->pending_delete_id);
                if (result->primary_index >= 0 && (size_t)result->primary_index < inv->count) {
                    cJSON_AddStringToObject(reply, "pending_delete_name",
                                            inv->items[result->primary_index].model);
                }
            }
        }
    }
    char *text = cJSON_PrintUnformatted(reply);
    cJSON_Delete(reply);
    free(inv);
    free(result);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t send_err = send_json_text(req, text);
    cJSON_free(text);
    return send_err;
}

static esp_err_t api_assistant_confirm_delete_post(httpd_req_t *req)
{
    char *body = receive_json_body(req);
    if (body == NULL) return ESP_FAIL;
    cJSON *json = cJSON_Parse(body);
    free(body);
    if (json == NULL) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid JSON");
        return ESP_FAIL;
    }
    cJSON *id_item = cJSON_GetObjectItemCaseSensitive(json, "id");
    if (!cJSON_IsString(id_item) || id_item->valuestring == NULL ||
        strlen(id_item->valuestring) >= APP_INVENTORY_ID_MAX) {
        cJSON_Delete(json);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing inventory id");
        return ESP_FAIL;
    }
    char id[APP_INVENTORY_ID_MAX];
    strlcpy(id, id_item->valuestring, sizeof(id));
    cJSON_Delete(json);

    app_inventory_t *inv = calloc(1, sizeof(*inv));
    if (inv == NULL) return ESP_ERR_NO_MEM;
    esp_err_t err = app_inventory_load(inv);
    const int index = err == ESP_OK ? app_inventory_find_id(inv, id) : -1;
    char deleted_model[APP_INVENTORY_MODEL_MAX] = "";
    if (index >= 0) {
        strlcpy(deleted_model, inv->items[index].model, sizeof(deleted_model));
        for (size_t i = (size_t)index; i + 1 < inv->count; ++i) {
            inv->items[i] = inv->items[i + 1];
        }
        --inv->count;
        err = app_inventory_save(inv);
    } else if (err == ESP_OK) {
        err = ESP_ERR_NOT_FOUND;
    }
    free(inv);
    cJSON *reply = cJSON_CreateObject();
    if (reply == NULL) return ESP_ERR_NO_MEM;
    if (err == ESP_OK) {
        locate_clear();
        app_ui_refresh_summary();
        app_ui_show_idle();
        cJSON_AddBoolToObject(reply, "success", true);
        cJSON_AddStringToObject(reply, "action", "deleted");
        char message[160];
        snprintf(message, sizeof(message), "已删除 %s。", deleted_model);
        cJSON_AddStringToObject(reply, "reply", message);
    } else {
        cJSON_AddBoolToObject(reply, "success", false);
        cJSON_AddStringToObject(reply, "error",
                                err == ESP_ERR_NOT_FOUND ? "没有找到要删除的库存项"
                                                         : "删除后保存库存失败");
        httpd_resp_set_status(req, err == ESP_ERR_NOT_FOUND ? "404 Not Found"
                                                           : "500 Internal Server Error");
    }
    char *text = cJSON_PrintUnformatted(reply);
    cJSON_Delete(reply);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t send_err = send_json_text(req, text);
    cJSON_free(text);
    return send_err;
}

static esp_err_t api_locate_post(httpd_req_t *req)
{
    char *body = receive_json_body(req);
    if (body == NULL) return ESP_FAIL;
    cJSON *json = cJSON_Parse(body);
    free(body);
    if (json == NULL) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid JSON");
        return ESP_FAIL;
    }
    cJSON *id_item = cJSON_GetObjectItemCaseSensitive(json, "id");
    if (!cJSON_IsString(id_item) || id_item->valuestring == NULL ||
        strlen(id_item->valuestring) >= APP_INVENTORY_ID_MAX) {
        cJSON_Delete(json);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing inventory id");
        return ESP_FAIL;
    }
    char id[APP_INVENTORY_ID_MAX];
    strlcpy(id, id_item->valuestring, sizeof(id));
    cJSON_Delete(json);

    app_inventory_t *inv = calloc(1, sizeof(*inv));
    if (inv == NULL) return ESP_ERR_NO_MEM;
    esp_err_t err = app_inventory_load(inv);
    const int index = err == ESP_OK ? app_inventory_find_id(inv, id) : -1;
    cJSON *reply = cJSON_CreateObject();
    if (reply == NULL) {
        free(inv);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddBoolToObject(reply, "success", err == ESP_OK && index >= 0);
    if (err == ESP_OK && index >= 0) {
        app_inventory_item_t *item = &inv->items[index];
        const esp_err_t led_err = locate_item(item);
        app_ui_show_found(item, 1, -1);
        cJSON_AddBoolToObject(reply, "found", true);
        cJSON_AddItemToObject(reply, "item", inventory_item_json(item));
        cJSON_AddNumberToObject(reply, "led_index", item->led_index);
        cJSON_AddBoolToObject(reply, "led_applied", led_err == ESP_OK);
        if (led_err != ESP_OK) cJSON_AddStringToObject(reply, "led_error", esp_err_to_name(led_err));
    } else {
        cJSON_AddStringToObject(reply, "error",
                                err == ESP_OK ? "库存中没有这个物料" : "读取本地库存失败");
        httpd_resp_set_status(req, err == ESP_OK ? "404 Not Found"
                                                 : "500 Internal Server Error");
    }
    free(inv);
    char *text = cJSON_PrintUnformatted(reply);
    cJSON_Delete(reply);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t send_err = send_json_text(req, text);
    cJSON_free(text);
    return send_err;
}

static esp_err_t api_screenshot_get(httpd_req_t *req)
{
    uint8_t *bmp = NULL;
    size_t len = 0;
    esp_err_t err = app_ui_capture_bmp(&bmp, &len);
    if (err != ESP_OK) {
        httpd_resp_set_status(req, "503 Service Unavailable");
        return send_json_text(req, "{\"success\":false,\"error\":\"截图暂时不可用\"}");
    }
    httpd_resp_set_type(req, "image/bmp");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    err = httpd_resp_send(req, (const char *)bmp, len);
    free(bmp);
    return err;
}

esp_err_t app_admin_start(void)
{
    if (s_server != NULL) return ESP_OK;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    /* The HTTPS client test runs in an httpd worker and needs TLS stack space. */
    config.stack_size = 16384;
    config.max_uri_handlers = 14;
    config.lru_purge_enable = true;
    ESP_RETURN_ON_ERROR(httpd_start(&s_server, &config), TAG, "httpd_start");

    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = index_get, .user_ctx = NULL},
        {.uri = "/api/config", .method = HTTP_GET, .handler = api_config_get, .user_ctx = NULL},
        {.uri = "/api/config", .method = HTTP_POST, .handler = api_config_post, .user_ctx = NULL},
        {.uri = "/api/wifi/reset", .method = HTTP_POST, .handler = api_wifi_reset_post,
         .user_ctx = NULL},
        {.uri = "/api/test", .method = HTTP_POST, .handler = api_test_post, .user_ctx = NULL},
        {.uri = "/api/inventory", .method = HTTP_GET, .handler = api_inventory_get,
         .user_ctx = NULL},
        {.uri = "/api/inventory", .method = HTTP_POST, .handler = api_inventory_post,
         .user_ctx = NULL},
        {.uri = "/api/find", .method = HTTP_POST, .handler = api_find_post, .user_ctx = NULL},
        {.uri = "/api/assistant", .method = HTTP_POST, .handler = api_assistant_post,
         .user_ctx = NULL},
        {.uri = "/api/assistant/confirm-delete", .method = HTTP_POST,
         .handler = api_assistant_confirm_delete_post, .user_ctx = NULL},
        {.uri = "/api/locate", .method = HTTP_POST, .handler = api_locate_post,
         .user_ctx = NULL},
        {.uri = "/api/screenshot.bmp", .method = HTTP_GET, .handler = api_screenshot_get,
         .user_ctx = NULL},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        const esp_err_t err = httpd_register_uri_handler(s_server, &routes[i]);
        if (err != ESP_OK) {
            httpd_stop(s_server);
            s_server = NULL;
            return err;
        }
    }
    ESP_LOGI(TAG, "LAN admin website ready at http://<station-ip>/ (port 80)");
    return ESP_OK;
}
