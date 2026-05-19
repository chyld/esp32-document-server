#include "nvs_storage.h"
#include "wifi.h"
#include "provisioning.h"
#include "storage.h"
#include "web_app.h"
#include "esp_log.h"

#define TAG "main"

void app_main(void) {
    ESP_ERROR_CHECK(nvs_storage_init());
    ESP_ERROR_CHECK(wifi_init());

    if (!nvs_storage_has_wifi_credentials()) {
        ESP_LOGI(TAG, "no wifi credentials stored");
        ESP_ERROR_CHECK(provisioning_start());
        return;
    }

    char ssid[33] = {}, password[65] = {};
    ESP_ERROR_CHECK(nvs_storage_get_wifi_credentials(ssid, sizeof(ssid), password, sizeof(password)));
    ESP_LOGI(TAG, "connecting to: %s", ssid);

    if (wifi_start_sta(ssid, password) != ESP_OK) {
        ESP_LOGW(TAG, "connection failed, falling back to provisioning");
        ESP_ERROR_CHECK(provisioning_start());
        return;
    }

    ESP_ERROR_CHECK(storage_init());
    ESP_ERROR_CHECK(web_app_start());
}
