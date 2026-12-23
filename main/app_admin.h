#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Start the station-mode LAN admin website on port 80. Idempotent. */
esp_err_t app_admin_start(void);

#ifdef __cplusplus
}
#endif
