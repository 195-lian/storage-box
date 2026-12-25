#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    APP_NETWORK_MODE_CONFIG_AP = 0,
    APP_NETWORK_MODE_STATION,
} app_network_mode_t;

typedef struct {
    app_network_mode_t mode;
    bool connected;
    char ssid[33];
    char ip[16];
    char ap_ssid[33];
    char portal_url[48];
} app_network_info_t;

/*
 * Start Wi-Fi provisioning or station mode.
 * - no saved SSID: SoftAP "Box-XXXX" + captive portal at 192.168.4.1
 * - saved SSID: join the best saved network and start the LAN config website
 * Call nvs_flash_init() before this function.
 */
esp_err_t app_network_start(void);

/* Refresh the on-screen network line from the current Wi-Fi state. */
void app_network_tick(void);

void app_network_get_info(app_network_info_t *info);

/*
 * Restart into the SoftAP provisioning mode without deleting the saved Wi-Fi
 * list. The new network is added to the list (the component keeps up to ten),
 * and the next boot returns to STA mode. Safe from the button or HTTP task.
 */
void app_network_request_reprovision(void);

#ifdef __cplusplus
}
#endif
