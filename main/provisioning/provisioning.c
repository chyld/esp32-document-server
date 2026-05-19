#include "provisioning.h"
#include "wifi.h"
#include "nvs_storage.h"
#include "http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdlib.h>

#define TAG     "provisioning"
#define AP_SSID "ESP32-Setup"

static httpd_handle_t s_server = NULL;

static const char *PAGE =
    "<!DOCTYPE html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>WiFi Setup</title>"
    "<style>"
    "  body{font-family:sans-serif;max-width:360px;margin:60px auto;padding:0 20px}"
    "  h2{margin-bottom:24px}"
    "  label{display:block;margin-bottom:4px;font-size:14px;color:#555}"
    "  input{width:100%;padding:10px;margin-bottom:16px;border:1px solid #ccc;"
    "        border-radius:4px;box-sizing:border-box;font-size:16px}"
    "  button{width:100%;padding:12px;background:#0066cc;color:#fff;"
    "         border:none;border-radius:4px;font-size:16px;cursor:pointer}"
    "  button:hover{background:#0052a3}"
    "</style></head>"
    "<body><h2>WiFi Setup</h2>"
    "<form method='POST' action='/provision'>"
    "  <label>Network name (SSID)</label>"
    "  <input name='ssid' type='text' autocomplete='off' required>"
    "  <label>Password</label>"
    "  <input name='password' type='password' autocomplete='off'>"
    "  <button type='submit'>Connect</button>"
    "</form></body></html>";

static const char *SAVED_PAGE =
    "<!DOCTYPE html><html><head><meta charset='utf-8'>"
    "<title>Saved</title>"
    "<style>body{font-family:sans-serif;max-width:360px;margin:60px auto;padding:0 20px}</style>"
    "</head><body>"
    "<h2>Credentials saved</h2>"
    "<p>The device is restarting and will connect to your network.</p>"
    "<p>You can reconnect to your normal WiFi.</p>"
    "</body></html>";

static void url_decode(const char *src, char *dst, size_t dst_len) {
    size_t i = 0, j = 0;
    while (src[i] && j < dst_len - 1) {
        if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            char hex[3] = {src[i + 1], src[i + 2], '\0'};
            dst[j++] = (char)strtol(hex, NULL, 16);
            i += 3;
        } else if (src[i] == '+') {
            dst[j++] = ' ';
            i++;
        } else {
            dst[j++] = src[i++];
        }
    }
    dst[j] = '\0';
}

static esp_err_t get_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, PAGE, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static esp_err_t post_handler(httpd_req_t *req) {
    char body[256];
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "empty body");
        return ESP_FAIL;
    }
    body[len] = '\0';

    char raw_ssid[64] = {}, raw_pass[128] = {};
    httpd_query_key_value(body, "ssid", raw_ssid, sizeof(raw_ssid));
    httpd_query_key_value(body, "password", raw_pass, sizeof(raw_pass));

    char ssid[33] = {}, password[65] = {};
    url_decode(raw_ssid, ssid, sizeof(ssid));
    url_decode(raw_pass, password, sizeof(password));

    if (strlen(ssid) == 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID is required");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "saving credentials for SSID: %s", ssid);
    nvs_storage_set_wifi_credentials(ssid, password);

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, SAVED_PAGE, HTTPD_RESP_USE_STRLEN);

    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
    return ESP_OK;
}

esp_err_t provisioning_start(void) {
    ESP_LOGI(TAG, "no credentials found, starting provisioning AP: %s", AP_SSID);

    esp_err_t err = wifi_start_ap(AP_SSID);
    if (err != ESP_OK) return err;

    err = http_server_start(&s_server);
    if (err != ESP_OK) return err;

    static const httpd_uri_t get_uri  = { .uri = "/",          .method = HTTP_GET,  .handler = get_handler  };
    static const httpd_uri_t post_uri = { .uri = "/provision", .method = HTTP_POST, .handler = post_handler };

    http_server_register_uri(s_server, &get_uri);
    http_server_register_uri(s_server, &post_uri);

    ESP_LOGI(TAG, "connect to '%s' and visit 192.168.4.1", AP_SSID);
    return ESP_OK;
}
