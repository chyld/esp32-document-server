#include "web_app.h"
#include "http_server.h"
#include "storage.h"
#include "esp_log.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define TAG      "web_app"
#define BUF_SIZE 8192

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[]   asm("_binary_index_html_end");

static httpd_handle_t s_server = NULL;

/* ── helpers ─────────────────────────────────────────────── */

static void send_json(httpd_req_t *req, const char *json) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static void send_error(httpd_req_t *req, httpd_err_code_t code, const char *msg) {
    char buf[128];
    snprintf(buf, sizeof(buf), "{\"error\":\"%s\"}", msg);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send_err(req, code, buf);
}

/* extract the last path segment after /api/docs/ */
static bool parse_doc_id(httpd_req_t *req, char *id_out, size_t id_len) {
    const char *prefix = "/api/docs/";
    const char *uri = req->uri;
    if (strncmp(uri, prefix, strlen(prefix)) != 0) return false;
    const char *id = uri + strlen(prefix);
    if (strlen(id) == 0 || strlen(id) >= id_len) return false;
    strncpy(id_out, id, id_len - 1);
    id_out[id_len - 1] = '\0';
    return true;
}

static int recv_body(httpd_req_t *req, char *buf, size_t buf_len) {
    int total = req->content_len;
    if (total <= 0 || (size_t)total >= buf_len) return -1;
    int received = httpd_req_recv(req, buf, total);
    if (received <= 0) return -1;
    buf[received] = '\0';
    return received;
}

/* minimal JSON string extractor — finds "key":"value" */
static bool json_str(const char *json, const char *key, char *out, size_t out_len) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\":", key);
    const char *pos = strstr(json, search);
    if (!pos) return false;
    pos += strlen(search);
    while (*pos == ' ') pos++;
    if (*pos != '"') return false;
    pos++;
    size_t i = 0;
    while (*pos && i < out_len - 1) {
        if (*pos == '\\' && *(pos + 1)) {
            pos++;
            if      (*pos == 'n')  out[i++] = '\n';
            else if (*pos == 'r')  out[i++] = '\r';
            else if (*pos == '"')  out[i++] = '"';
            else if (*pos == '\\') out[i++] = '\\';
            else                   out[i++] = *pos;
        } else if (*pos == '"') {
            break;
        } else {
            out[i++] = *pos;
        }
        pos++;
    }
    out[i] = '\0';
    return true;
}

/* ── route handlers ──────────────────────────────────────── */

static esp_err_t handle_index(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, index_html_start, index_html_end - index_html_start);
    return ESP_OK;
}

static esp_err_t handle_list_docs(httpd_req_t *req) {
    doc_meta_t *docs = malloc(sizeof(doc_meta_t) * STORAGE_MAX_DOCS);
    if (!docs) { send_error(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory"); return ESP_FAIL; }
    int count = 0;
    storage_list_docs(docs, &count);

    char *buf = malloc(BUF_SIZE);
    if (!buf) { send_error(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory"); return ESP_FAIL; }

    int pos = 0;
    pos += snprintf(buf + pos, BUF_SIZE - pos, "[");
    for (int i = 0; i < count; i++) {
        if (i > 0) pos += snprintf(buf + pos, BUF_SIZE - pos, ",");
        pos += snprintf(buf + pos, BUF_SIZE - pos,
            "{\"id\":\"%s\",\"title\":\"%s\",\"modified\":%ld}",
            docs[i].id, docs[i].title, docs[i].modified);
    }
    pos += snprintf(buf + pos, BUF_SIZE - pos, "]");

    send_json(req, buf);
    free(buf);
    free(docs);
    return ESP_OK;
}

static esp_err_t handle_create_doc(httpd_req_t *req) {
    char *body = malloc(BUF_SIZE);
    if (!body) { send_error(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory"); return ESP_FAIL; }

    if (recv_body(req, body, BUF_SIZE) < 0) {
        free(body);
        send_error(req, HTTPD_400_BAD_REQUEST, "bad body");
        return ESP_FAIL;
    }

    char title[STORAGE_MAX_TITLE] = {};
    char *content = malloc(BUF_SIZE);
    if (!content) { free(body); send_error(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory"); return ESP_FAIL; }
    content[0] = '\0';
    json_str(body, "title",   title,   sizeof(title));
    json_str(body, "content", content, BUF_SIZE);
    free(body);

    if (strlen(title) == 0) {
        free(content);
        send_error(req, HTTPD_400_BAD_REQUEST, "title required");
        return ESP_FAIL;
    }

    char id[STORAGE_MAX_ID_LEN];
    storage_gen_id(id, sizeof(id));
    storage_write_doc(id, title, content);
    free(content);

    char resp[64];
    snprintf(resp, sizeof(resp), "{\"id\":\"%s\"}", id);
    send_json(req, resp);
    return ESP_OK;
}

static esp_err_t handle_get_doc(httpd_req_t *req) {
    char id[STORAGE_MAX_ID_LEN];
    if (!parse_doc_id(req, id, sizeof(id))) {
        send_error(req, HTTPD_400_BAD_REQUEST, "invalid id");
        return ESP_FAIL;
    }

    char *content = NULL;
    if (storage_read_doc(id, &content) != ESP_OK) {
        send_error(req, HTTPD_404_NOT_FOUND, "not found");
        return ESP_FAIL;
    }

    send_json(req, content);
    free(content);
    return ESP_OK;
}

static esp_err_t handle_update_doc(httpd_req_t *req) {
    char id[STORAGE_MAX_ID_LEN];
    if (!parse_doc_id(req, id, sizeof(id))) {
        send_error(req, HTTPD_400_BAD_REQUEST, "invalid id");
        return ESP_FAIL;
    }

    char *body = malloc(BUF_SIZE);
    if (!body) { send_error(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory"); return ESP_FAIL; }

    if (recv_body(req, body, BUF_SIZE) < 0) {
        free(body);
        send_error(req, HTTPD_400_BAD_REQUEST, "bad body");
        return ESP_FAIL;
    }

    char title[STORAGE_MAX_TITLE] = {};
    char *content = malloc(BUF_SIZE);
    if (!content) { free(body); send_error(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory"); return ESP_FAIL; }
    content[0] = '\0';
    json_str(body, "title",   title,   sizeof(title));
    json_str(body, "content", content, BUF_SIZE);
    free(body);

    storage_write_doc(id, title, content);
    free(content);
    send_json(req, "{\"ok\":true}");
    return ESP_OK;
}

static esp_err_t handle_delete_doc(httpd_req_t *req) {
    char id[STORAGE_MAX_ID_LEN];
    if (!parse_doc_id(req, id, sizeof(id))) {
        send_error(req, HTTPD_400_BAD_REQUEST, "invalid id");
        return ESP_FAIL;
    }
    storage_delete_doc(id);
    send_json(req, "{\"ok\":true}");
    return ESP_OK;
}

/* wildcard handler — routes /api/docs/:id to GET/PUT/DELETE */
static esp_err_t handle_doc_by_id(httpd_req_t *req) {
    if      (req->method == HTTP_GET)    return handle_get_doc(req);
    else if (req->method == HTTP_PUT)    return handle_update_doc(req);
    else if (req->method == HTTP_DELETE) return handle_delete_doc(req);
    send_error(req, HTTPD_400_BAD_REQUEST, "method not allowed");
    return ESP_FAIL;
}

/* ── start ───────────────────────────────────────────────── */

esp_err_t web_app_start(void) {
    esp_err_t err = http_server_start(&s_server);
    if (err != ESP_OK) return err;

    static const httpd_uri_t routes[] = {
        { .uri = "/",          .method = HTTP_GET,    .handler = handle_index      },
        { .uri = "/api/docs",  .method = HTTP_GET,    .handler = handle_list_docs  },
        { .uri = "/api/docs",  .method = HTTP_POST,   .handler = handle_create_doc },
        { .uri = "/api/docs/*",.method = HTTP_GET,    .handler = handle_doc_by_id  },
        { .uri = "/api/docs/*",.method = HTTP_PUT,    .handler = handle_doc_by_id  },
        { .uri = "/api/docs/*",.method = HTTP_DELETE, .handler = handle_doc_by_id  },
    };

    for (int i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        http_server_register_uri(s_server, &routes[i]);
    }

    ESP_LOGI(TAG, "web app ready");
    return ESP_OK;
}
