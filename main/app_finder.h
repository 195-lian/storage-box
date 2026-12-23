#pragma once

#include <stdbool.h>

#include "app_inventory.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_FIND_QUERY_MAX     256
#define APP_FIND_MAX_MATCHES   4
#define APP_FIND_AI_REPLY_MAX  2048

typedef struct {
    bool found;
    int primary_index;
    int match_count;
    int match_indices[APP_FIND_MAX_MATCHES];
    int http_status;
    int latency_ms;
    char error[256];
    char ai_reply[APP_FIND_AI_REPLY_MAX];
} app_find_result_t;

/*
 * Ask the configured LLM to choose inventory ids from a compact local catalog.
 * The model never supplies slot/quantity; the caller looks those up from
 * inv->items[result.primary_index].
 */
esp_err_t app_finder_run(const char *query, const app_inventory_t *inv,
                         app_find_result_t *out);

#ifdef __cplusplus
}
#endif
