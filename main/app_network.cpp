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
#include "nvs.h"
#include "ssid_manager.h"
#include "wifi_configuration_ap.h"
#include "wifi_station.h"

static const char *TAG = "app_network";

static bool s_started;
static app_network_mode_t s_mode = APP_NETWORK_MODE_CONFIG_AP;
static bool s_admin_started;
static bool s_sntp_started;

#define NET_CFG_NAMESPACE "box_net"
#define NET_CFG_FORCE_AP_KEY "force_ap"

static bool take_force_ap_request(void)
{
    nvs_handle_t nvs;
    if (nvs_open(NET_CFG_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return false;
    uint8_t requested = 0;
    const esp_err_t err = nvs_get_u8(nvs, NET_CFG_FORCE_AP_KEY, &requested);
    nvs_close(nvs);
    if (err != ESP_OK || requested == 0) return false;
    /* One-shot: after this boot the next power cycle returns to STA. */
    if (nvs_open(NET_CFG_NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        (void)nvs_erase_key(nvs, NET_CFG_FORCE_AP_KEY);
        (void)nvs_commit(nvs);
        nvs_close(nvs);
    }
    return true;
}

static esp_err_t set_force_ap_request(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NET_CFG_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(nvs, NET_CFG_FORCE_AP_KEY, 1);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    return err;
}

extern "C" esp_err_t app_network_start(void)
{
    if (s_started) return ESP_OK;

    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "default event loop: %s", esp_err_to_name(err));
        return err;
    }

    const bool force_ap = take_force_ap_request();
    auto &ssids = SsidManager::GetInstance().GetSsidList();
    if (ssids.empty() || force_ap) {
        s_mode = APP_NETWORK_MODE_CONFIG_AP;
        auto &ap = WifiConfigurationAp::GetInstance();
        ap.SetLanguage("zh-CN");
        ap.SetSsidPrefix("Box");
        ap.Start();
        s_started = true;
        ESP_LOGI(TAG, "provisioning AP: SSID=%s URL=%s saved_networks=%u%s",
                 ap.GetSsid().c_str(), ap.GetWebServerUrl().c_str(),
                 (unsigned)ssids.size(), force_ap ? " (one-shot request, list kept)" : "");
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
    ESP_LOGW(TAG, "entering Wi-Fi provisioning mode; preserving %u saved network(s) and restarting",
             (unsigned)SsidManager::GetInstance().GetSsidList().size());
    const esp_err_t err = set_force_ap_request();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "could not persist Wi-Fi provisioning request: %s", esp_err_to_name(err));
        return;
    }
    xTaskCreate([](void *) {
        vTaskDelay(pdMS_TO_TICKS(400));
        esp_restart();
    }, "reprovision", 2048, nullptr, 5, nullptr);
}
