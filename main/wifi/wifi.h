#pragma once

#include "esp_err.h"

esp_err_t wifi_init(void);
esp_err_t wifi_start_sta(const char *ssid, const char *password);
esp_err_t wifi_start_ap(const char *ssid);
