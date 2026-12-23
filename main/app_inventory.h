#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_INVENTORY_MAX_ITEMS 32
#define APP_INVENTORY_ID_MAX    24
#define APP_INVENTORY_NAME_MAX  48
#define APP_INVENTORY_MODEL_MAX 48
#define APP_INVENTORY_PKG_MAX   24
#define APP_INVENTORY_VALUE_MAX 48
#define APP_INVENTORY_SLOT_MAX  16

/*
 * One component in the local inventory. led_index is the logical WS2812 pixel
 * assigned to this slot (-1 = no LED). The first version has no strip fitted,
 * but the field and control path are ready for the real bin/LED wiring.
 */
typedef struct {
    char id[APP_INVENTORY_ID_MAX];
    char name[APP_INVENTORY_NAME_MAX];
    char model[APP_INVENTORY_MODEL_MAX];
    char package[APP_INVENTORY_PKG_MAX];
    char value[APP_INVENTORY_VALUE_MAX];
    uint32_t quantity;
    uint32_t min_quantity;
    char slot[APP_INVENTORY_SLOT_MAX];
    int led_index;
} app_inventory_item_t;

typedef struct {
    app_inventory_item_t items[APP_INVENTORY_MAX_ITEMS];
    size_t count;
} app_inventory_t;

void app_inventory_defaults(app_inventory_t *inv);
esp_err_t app_inventory_load(app_inventory_t *inv);
esp_err_t app_inventory_save(const app_inventory_t *inv);
esp_err_t app_inventory_parse_json(const char *json, app_inventory_t *inv);
char *app_inventory_to_json(const app_inventory_t *inv);
int app_inventory_find_id(const app_inventory_t *inv, const char *id);

#ifdef __cplusplus
}
#endif
