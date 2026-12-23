#pragma once

#include <stdbool.h>

#include "app_inventory.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_ASSISTANT_MESSAGE_MAX 320
#define APP_ASSISTANT_REPLY_MAX   512
#define APP_ASSISTANT_MAX_MATCHES 4

typedef struct {
    char action[20];       /* find / add / update / delete_confirm / reply */
    char reply[APP_ASSISTANT_REPLY_MAX];
    char error[256];
    bool found;
    int primary_index;
    int match_count;
    int match_indices[APP_ASSISTANT_MAX_MATCHES];
    bool changed;
    bool requires_confirmation;
    char pending_delete_id[APP_INVENTORY_ID_MAX];
    int http_status;
    int latency_ms;
} app_assistant_result_t;

/*
 * Interpret one natural-language message (and optional recent JSON history)
 * with the configured model, validate its structured action against the local
 * inventory, and apply add/update operations to inv + NVS. Deletes are returned
 * as a confirmation request and are not applied here.
 */
esp_err_t app_assistant_process(const char *message, const char *history_json,
                                app_inventory_t *inv, app_assistant_result_t *out);

#ifdef __cplusplus
}
#endif
