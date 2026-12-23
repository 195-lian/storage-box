#include "app_finder.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "app_ai_client.h"
#include "cJSON.h"
#include "esp_log.h"

static const char *TAG = "finder";

static const char kInstructions[] =
    "You are the retrieval engine for an electronic component storage box. "
    "From the INVENTORY list below, choose up to 3 items that best match the user's request. "
    "Use only IDs that appear in INVENTORY. Never invent a component, package, quantity, or slot; "
    "slot and quantity are looked up locally from the chosen id. "
    "Return ONLY one compact JSON object, no markdown, with schema: "
    "{\"matches\":[\"inventory_id\"],\"message\":\"short reason\"}. "
    "Order matches best-first. If nothing matches, return {\"matches\":[],\"message\":\"not found\"}. "
    "INVENTORY:\n";

static char *build_system_prompt(const app_inventory_t *inv)
{
    cJSON *catalog = cJSON_CreateArray();
    if (catalog == NULL) return NULL;
    for (size_t i = 0; i < inv->count; ++i) {
        const app_inventory_item_t *item = &inv->items[i];
        cJSON *obj = cJSON_CreateObject();
        if (obj == NULL) {
            cJSON_Delete(catalog);
            return NULL;
        }
        cJSON_AddStringToObject(obj, "id", item->id);
        cJSON_AddStringToObject(obj, "name", item->name);
        cJSON_AddStringToObject(obj, "model", item->model);
        cJSON_AddStringToObject(obj, "package", item->package);
        cJSON_AddStringToObject(obj, "value", item->value);
        cJSON_AddItemToArray(catalog, obj);
    }
    char *catalog_text = cJSON_PrintUnformatted(catalog);
    cJSON_Delete(catalog);
    if (catalog_text == NULL) return NULL;

    const size_t total = strlen(kInstructions) + strlen(catalog_text) + 1;
    char *prompt = malloc(total);
    if (prompt != NULL) {
        snprintf(prompt, total, "%s%s", kInstructions, catalog_text);
    }
    cJSON_free(catalog_text);
    return prompt;
}

static bool parse_matches(const char *reply, const app_inventory_t *inv,
                          app_find_result_t *out, bool *valid_json)
{
    *valid_json = false;
    const char *start = strchr(reply, '{');
    const char *end = strrchr(reply, '}');
    if (start == NULL || end == NULL || end < start) return false;

    const size_t len = (size_t)(end - start + 1);
    char *json_text = malloc(len + 1);
    if (json_text == NULL) return false;
    memcpy(json_text, start, len);
    json_text[len] = '\0';
    cJSON *root = cJSON_Parse(json_text);
    free(json_text);
    if (root == NULL) return false;
    cJSON *matches = cJSON_GetObjectItemCaseSensitive(root, "matches");
    if (!cJSON_IsArray(matches)) {
        cJSON_Delete(root);
        return false;
    }
    *valid_json = true;

    cJSON *entry = NULL;
    cJSON_ArrayForEach(entry, matches) {
        if (!cJSON_IsString(entry) || entry->valuestring == NULL) continue;
        const int index = app_inventory_find_id(inv, entry->valuestring);
        if (index < 0) {
            ESP_LOGW(TAG, "LLM returned unknown inventory id '%s' (ignored)", entry->valuestring);
            continue;
        }
        bool duplicate = false;
        for (int j = 0; j < out->match_count; ++j) {
            if (out->match_indices[j] == index) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        if (out->match_count < APP_FIND_MAX_MATCHES) {
            out->match_indices[out->match_count++] = index;
        }
    }
    cJSON_Delete(root);
    return true;
}

esp_err_t app_finder_run(const char *query, const app_inventory_t *inv,
                         app_find_result_t *out)
{
    if (query == NULL || inv == NULL || out == NULL) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    out->primary_index = -1;
    for (int i = 0; i < APP_FIND_MAX_MATCHES; ++i) out->match_indices[i] = -1;

    if (inv->count == 0) return ESP_OK; /* valid request, empty local inventory */

    char *system_prompt = build_system_prompt(inv);
    if (system_prompt == NULL) {
        strlcpy(out->error, "无法构造库存检索提示", sizeof(out->error));
        return ESP_ERR_NO_MEM;
    }
    const esp_err_t err = app_ai_chat(system_prompt, query, out->ai_reply,
                                      sizeof(out->ai_reply), out->error, sizeof(out->error),
                                      &out->http_status, &out->latency_ms, 220);
    free(system_prompt);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "AI find request failed: %s", out->error);
        return err;
    }
    bool valid_json = false;
    if (!parse_matches(out->ai_reply, inv, out, &valid_json) || !valid_json) {
        strlcpy(out->error, "模型返回不是有效的 {\"matches\":[...]} JSON", sizeof(out->error));
        ESP_LOGW(TAG, "could not parse model reply as matches JSON");
        return ESP_ERR_INVALID_RESPONSE;
    }
    out->found = out->match_count > 0;
    out->primary_index = out->found ? out->match_indices[0] : -1;
    ESP_LOGI(TAG, "AI find: %u matches, primary=%d, model latency=%d ms",
             (unsigned)out->match_count, out->primary_index, out->latency_ms);
    return ESP_OK;
}
