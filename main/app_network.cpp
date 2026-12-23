#include "app_network.h"

#include <string>
#include <cstring>

#include "app_admin.h"
#include "app_ui.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ssid_manager.h"
#include "wifi_configuration_ap.h"
#include "wifi_station.h"

static const char *TAG = "app_network";

static bool s_started;
static app_network_mode_t s_mode = APP_NETWORK_MODE_CONFIG_AP;
static bool s_admin_started;
static bool s_sntp_started;

extern "C" esp_err_t app_network_start(void)
{
    if (s_started) return ESP_OK;

    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "default event loop: %s", esp_err_to_name(err));
        return err;
    }

    auto &ssids = SsidManager::GetInstance().GetSsidList();
    if (ssids.empty()) {
        s_mode = APP_NETWORK_MODE_CONFIG_AP;
        auto &ap = WifiConfigurationAp::GetInstance();
        ap.SetLanguage("zh-CN");
        ap.SetSsidPrefix("Box");
        ap.Start();
        s_started = true;
        ESP_LOGI(TAG, "provisioning AP: SSID=%s URL=%s", ap.GetSsid().c_str(),
                 ap.GetWebServerUrl().c_str());
    } else {
        s_mode = APP_NETWORK_MODE_STATION;
        if (!s_sntp_started) {
            esp_sntp_config_t sntp_cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.aliyun.com");
            sntp_cfg.wait_for_sync = false;
            /* Start SNTP only after the station receives its IP. Starting it
             * before the DHCP lease was ready made the first DNS attempt fail
             * and no retry occurred (observed on 2026-12-23). */
            sntp_cfg.start = false;
            esp_err_t sntp_err = esp_netif_sntp_init(&sntp_cfg);
            if (sntp_err == ESP_OK) {
                s_sntp_started = true;
                ESP_LOGI(TAG, "SNTP configured (ntp.aliyun.com), will start after STA gets IP");
            } else {
                ESP_LOGW(TAG, "SNTP init failed: %s", esp_err_to_name(sntp_err));
            }
        }
        WifiStation::GetInstance().OnConnected([](const std::string &ssid) {
            ESP_LOGI(TAG, "station connected to %s; starting SNTP for HTTPS time", ssid.c_str());
            esp_err_t sntp_err = esp_netif_sntp_start();
            if (sntp_err != ESP_OK) ESP_LOGW(TAG, "SNTP start failed: %s", esp_err_to_name(sntp_err));
        });
        WifiStation::GetInstance().Start();
        s_started = true;
        ESP_LOGI(TAG, "station mode started; saved SSID count=%u",
                 (unsigned)ssids.size());
        /*
         * Bind the LAN admin server immediately. It becomes reachable as soon
         * as the station receives an IP from the router. The provisioning
         * component's own server on port 80 only runs in CONFIG_AP mode.
         */
        if (app_admin_start() == ESP_OK) {
            s_admin_started = true;
        } else {
            ESP_LOGE(TAG, "LAN admin server failed to start");
        }
    }
    app_network_tick();
    return ESP_OK;
}

extern "C" void app_network_tick(void)
{
    if (!s_started) return;
    if (s_mode == APP_NETWORK_MODE_CONFIG_AP) {
        auto &ap = WifiConfigurationAp::GetInstance();
        app_ui_set_network_state(true, false, NULL, ap.GetSsid().c_str(),
                                 ap.GetWebServerUrl().c_str());
    } else {
        auto &sta = WifiStation::GetInstance();
        if (sta.IsConnected()) {
            const std::string ip = sta.GetIpAddress();
            app_ui_set_network_state(false, true, ip.c_str(), NULL, NULL);
            if (!s_admin_started) {
                if (app_admin_start() == ESP_OK) s_admin_started = true;
            }
        } else {
            app_ui_set_network_state(false, false, NULL, NULL, NULL);
        }
    }
}

extern "C" void app_network_get_info(app_network_info_t *info)
{
    if (!info) return;
    std::memset(info, 0, sizeof(*info));
    info->mode = s_mode;
    if (!s_started) return;

    if (s_mode == APP_NETWORK_MODE_CONFIG_AP) {
        auto &ap = WifiConfigurationAp::GetInstance();
        strlcpy(info->ap_ssid, ap.GetSsid().c_str(), sizeof(info->ap_ssid));
        strlcpy(info->portal_url, ap.GetWebServerUrl().c_str(), sizeof(info->portal_url));
        info->connected = false;
    } else {
        auto &sta = WifiStation::GetInstance();
        info->connected = sta.IsConnected();
        if (info->connected) {
            strlcpy(info->ssid, sta.GetSsid().c_str(), sizeof(info->ssid));
            strlcpy(info->ip, sta.GetIpAddress().c_str(), sizeof(info->ip));
        }
    }
}

extern "C" void app_network_request_reprovision(void)
{
    ESP_LOGW(TAG, "clearing saved Wi-Fi credentials, keeping AI settings; restarting");
    SsidManager::GetInstance().Clear();
    xTaskCreate([](void *) {
        vTaskDelay(pdMS_TO_TICKS(400));
        esp_restart();
    }, "reprovision", 2048, nullptr, 5, nullptr);
}
