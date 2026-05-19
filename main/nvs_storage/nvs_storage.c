#include "nvs_storage.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

#define TAG          "nvs_storage"
#define NVS_NS       "wifi"
#define KEY_SSID     "ssid"
#define KEY_PASSWORD "password"

esp_err_t nvs_storage_init(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "erasing NVS and reinitializing");
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    return err;
}

bool nvs_storage_has_wifi_credentials(void) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = 0;
    bool has = (nvs_get_str(h, KEY_SSID, NULL, &len) == ESP_OK && len > 1);
    nvs_close(h);
    return has;
}

esp_err_t nvs_storage_get_wifi_credentials(char *ssid, size_t ssid_len, char *password, size_t pass_len) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err != ESP_OK) return err;
    err = nvs_get_str(h, KEY_SSID, ssid, &ssid_len);
    if (err == ESP_OK) err = nvs_get_str(h, KEY_PASSWORD, password, &pass_len);
    nvs_close(h);
    return err;
}

esp_err_t nvs_storage_set_wifi_credentials(const char *ssid, const char *password) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_str(h, KEY_SSID, ssid);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_PASSWORD, password);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
