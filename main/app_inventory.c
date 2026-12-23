#include "app_inventory.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "box_bsp.h"
#include "cJSON.h"
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "inventory";

#define INVENTORY_NVS_NAMESPACE "inventory"
#define INVENTORY_NVS_KEY       "items"

/* Six illustrative parts. Replace through POST /api/inventory with real stock. */
static const app_inventory_item_t k_defaults[] = {
    {
        .id = "stm32f103c8t6",
        .name = "STM32F103C8T6 Blue Pill",
        .model = "STM32F103C8T6",
        .package = "LQFP-48",
        .value = "Cortex-M3 72MHz 64KB Flash",
        .quantity = 5,
        .min_quantity = 2,
        .slot = "A1",
        .led_index = 0,
    },
    {
        .id = "esp32s3-wroom1",
        .name = "ESP32-S3-WROOM-1",
        .model = "ESP32-S3-WROOM-1-N16R8",
        .package = "MODULE",
        .value = "WiFi BLE 16MB Flash 8MB PSRAM",
        .quantity = 2,
        .min_quantity = 1,
        .slot = "A2",
        .led_index = 1,
    },
    {
        .id = "ne555d",
        .name = "NE555 Precision Timer",
        .model = "NE555D",
        .package = "SOP-8",
        .value = "Timer IC",
        .quantity = 10,
        .min_quantity = 3,
        .slot = "A3",
        .led_index = 2,
    },
    {
        .id = "ams1117-3v3",
        .name = "AMS1117-3.3 LDO",
        .model = "AMS1117-3.3",
        .package = "SOT-223",
        .value = "3.3V 1A LDO",
        .quantity = 20,
        .min_quantity = 5,
        .slot = "B1",
        .led_index = 8,
    },
    {
        .id = "bq24074",
        .name = "BQ24074 Battery Charger",
        .model = "BQ24074RGTR",
        .package = "VQFN-16",
        .value = "1.5A Li-ion charger power path",
        .quantity = 3,
        .min_quantity = 1,
        .slot = "B2",
        .led_index = 9,
    },
    {
        .id = "tps63070",
        .name = "TPS63070 Buck-Boost",
        .model = "TPS63070RNMR",
        .package = "VQFN-15",
        .value = "2A 2-16V buck-boost",
        .quantity = 2,
        .min_quantity = 1,
        .slot = "C1",
        .led_index = 16,
    },
};

void app_inventory_defaults(app_inventory_t *inv)
{
    if (inv == NULL) return;
    memset(inv, 0, sizeof(*inv));
    for (size_t i = 0; i < sizeof(k_defaults) / sizeof(k_defaults[0]) &&
                       inv->count < APP_INVENTORY_MAX_ITEMS; ++i) {
        inv->items[inv->count++] = k_defaults[i];
    }
}

static esp_err_t copy_string(cJSON *root, const char *key, char *dst, size_t cap, bool required)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    if (item == NULL || cJSON_IsNull(item)) {
        if (required) return ESP_ERR_INVALID_ARG;
        dst[0] = '\0';
        return ESP_OK;
    }
    if (!cJSON_IsString(item) || item->valuestring == NULL ||
        strlen(item->valuestring) >= cap) return ESP_ERR_INVALID_ARG;
    strlcpy(dst, item->valuestring, cap);
    return ESP_OK;
}

static esp_err_t parse_nonnegative_u32(cJSON *root, const char *key, uint32_t *out,
                                       bool required)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    if (item == NULL) {
        if (required) return ESP_ERR_INVALID_ARG;
        *out = 0;
        return ESP_OK;
    }
    if (!cJSON_IsNumber(item) || item->valuedouble < 0 || item->valuedouble > 1000000 ||
        item->valuedouble != (double)item->valueint) return ESP_ERR_INVALID_ARG;
    *out = (uint32_t)item->valueint;
    return ESP_OK;
}

esp_err_t app_inventory_parse_json(const char *json, app_inventory_t *inv)
{
    if (json == NULL || inv == NULL) return ESP_ERR_INVALID_ARG;
    memset(inv, 0, sizeof(*inv));
    cJSON *root = cJSON_Parse(json);
    if (root == NULL) return ESP_ERR_INVALID_ARG;
    cJSON *items = cJSON_IsArray(root) ? root : cJSON_GetObjectItemCaseSensitive(root, "items");
    if (!cJSON_IsArray(items)) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }
    const int n = cJSON_GetArraySize(items);
    if (n < 0 || n > APP_INVENTORY_MAX_ITEMS) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_SIZE;
    }
    for (int i = 0; i < n; ++i) {
        cJSON *src = cJSON_GetArrayItem(items, i);
        if (!cJSON_IsObject(src)) goto invalid;
        app_inventory_item_t *dst = &inv->items[inv->count];
        if (copy_string(src, "id", dst->id, sizeof(dst->id), true) != ESP_OK ||
            dst->id[0] == '\0' ||
            copy_string(src, "name", dst->name, sizeof(dst->name), true) != ESP_OK ||
            dst->name[0] == '\0' ||
            copy_string(src, "model", dst->model, sizeof(dst->model), true) != ESP_OK ||
            copy_string(src, "package", dst->package, sizeof(dst->package), false) != ESP_OK ||
            copy_string(src, "value", dst->value, sizeof(dst->value), false) != ESP_OK ||
            copy_string(src, "slot", dst->slot, sizeof(dst->slot), false) != ESP_OK ||
            parse_nonnegative_u32(src, "quantity", &dst->quantity, true) != ESP_OK ||
            parse_nonnegative_u32(src, "min_quantity", &dst->min_quantity, false) != ESP_OK) {
            goto invalid;
        }
        cJSON *led = cJSON_GetObjectItemCaseSensitive(src, "led_index");
        if (led != NULL && !cJSON_IsNull(led)) {
            if (!cJSON_IsNumber(led) || led->valuedouble != (double)led->valueint ||
                led->valueint < -1 || led->valueint >= BOX_LED_MAX_COUNT) goto invalid;
            dst->led_index = led->valueint;
        } else {
            dst->led_index = -1;
        }
        for (size_t j = 0; j < inv->count; ++j) {
            if (strcasecmp(inv->items[j].id, dst->id) == 0) goto invalid;
        }
        ++inv->count;
    }
    cJSON_Delete(root);
    return ESP_OK;

invalid:
    cJSON_Delete(root);
    memset(inv, 0, sizeof(*inv));
    return ESP_ERR_INVALID_ARG;
}

static cJSON *item_to_json(const app_inventory_item_t *item)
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

char *app_inventory_to_json(const app_inventory_t *inv)
{
    if (inv == NULL) return NULL;
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return NULL;
    cJSON *items = cJSON_AddArrayToObject(root, "items");
    for (size_t i = 0; i < inv->count; ++i) {
        cJSON *obj = item_to_json(&inv->items[i]);
        if (obj == NULL) {
            cJSON_Delete(root);
            return NULL;
        }
        cJSON_AddItemToArray(items, obj);
    }
    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return text;
}

esp_err_t app_inventory_load(app_inventory_t *inv)
{
    if (inv == NULL) return ESP_ERR_INVALID_ARG;
    app_inventory_defaults(inv);

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(INVENTORY_NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    size_t len = 0;
    err = nvs_get_blob(nvs, INVENTORY_NVS_KEY, NULL, &len);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(nvs);
        return ESP_OK;
    }
    if (err != ESP_OK || len == 0 || len > 20000) {
        nvs_close(nvs);
        return err == ESP_OK ? ESP_ERR_INVALID_SIZE : err;
    }
    char *text = malloc(len + 1);
    if (text == NULL) {
        nvs_close(nvs);
        return ESP_ERR_NO_MEM;
    }
    err = nvs_get_blob(nvs, INVENTORY_NVS_KEY, text, &len);
    nvs_close(nvs);
    if (err == ESP_OK) {
        text[len] = '\0';
        err = app_inventory_parse_json(text, inv);
        if (err != ESP_OK) ESP_LOGE(TAG, "saved inventory JSON is invalid");
    }
    free(text);
    return err;
}

esp_err_t app_inventory_save(const app_inventory_t *inv)
{
    if (inv == NULL || inv->count > APP_INVENTORY_MAX_ITEMS) return ESP_ERR_INVALID_ARG;
    char *text = app_inventory_to_json(inv);
    if (text == NULL) return ESP_ERR_NO_MEM;
    const size_t len = strlen(text) + 1;
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(INVENTORY_NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, INVENTORY_NVS_KEY, text, len);
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err == ESP_OK) ESP_LOGI(TAG, "saved %u inventory items (%u bytes)", (unsigned)inv->count,
                                (unsigned)len);
    else ESP_LOGE(TAG, "inventory save failed: %s", esp_err_to_name(err));
    cJSON_free(text);
    return err;
}

int app_inventory_find_id(const app_inventory_t *inv, const char *id)
{
    if (inv == NULL || id == NULL) return -1;
    for (size_t i = 0; i < inv->count; ++i) {
        if (strcasecmp(inv->items[i].id, id) == 0) return (int)i;
    }
    return -1;
}
