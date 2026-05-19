#pragma once

#include <stdbool.h>
#include "esp_err.h"

esp_err_t nvs_storage_init(void);
bool      nvs_storage_has_wifi_credentials(void);
esp_err_t nvs_storage_get_wifi_credentials(char *ssid, size_t ssid_len, char *password, size_t pass_len);
esp_err_t nvs_storage_set_wifi_credentials(const char *ssid, const char *password);
