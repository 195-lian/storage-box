#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_inventory.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t app_ui_start(bool led_ok, bool input_ok);

/*
 * Update the shared status pill, IP address and visible network-dependent
 * screen. config_ap selects the full-screen provisioning page.
 */
void app_ui_set_network_state(bool config_ap, bool connected, const char *ip,
                              const char *ap_ssid, const char *portal_url);

/* Screen state machine used by /api/find. */
void app_ui_show_searching(const char *query);
void app_ui_show_found(const app_inventory_item_t *item, int match_count, int latency_ms);
void app_ui_show_not_found(const char *query);
void app_ui_show_error(void);
void app_ui_show_idle(void);

/* Re-read inventory count and AI-key status for the idle screen summary. */
void app_ui_refresh_summary(void);

/*
 * Debug helper for LAN-side UI validation: render the active 320x240 screen
 * into a 24-bit BMP (caller frees with free()). Not used by the product flow.
 */
esp_err_t app_ui_capture_bmp(uint8_t **bitmap, size_t *bitmap_len);


#ifdef __cplusplus
}
#endif
