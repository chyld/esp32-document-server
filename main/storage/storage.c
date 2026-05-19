#include "storage.h"
#include "esp_log.h"
#include "esp_littlefs.h"
#include "esp_timer.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/stat.h>

#define TAG         "storage"
#define DOCS_DIR    STORAGE_MOUNT_POINT "/docs"
#define MAX_DOC_LEN (128 * 1024)  /* 128 KB per document */

esp_err_t storage_init(void) {
    esp_vfs_littlefs_conf_t conf = {
        .base_path              = STORAGE_MOUNT_POINT,
        .partition_label        = "storage",
        .format_if_mount_failed = true,
        .dont_mount             = false,
    };
    esp_err_t err = esp_vfs_littlefs_register(&conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to mount LittleFS: %s", esp_err_to_name(err));
        return err;
    }

    struct stat st;
    if (stat(DOCS_DIR, &st) != 0) {
        mkdir(DOCS_DIR, 0755);
    }

    size_t total = 0, used = 0;
    esp_littlefs_info("storage", &total, &used);
    ESP_LOGI(TAG, "mounted, %d/%d bytes used", used, total);
    return ESP_OK;
}

esp_err_t storage_list_docs(doc_meta_t *out, int *count) {
    DIR *dir = opendir(DOCS_DIR);
    if (!dir) { *count = 0; return ESP_OK; }

    int n = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL && n < STORAGE_MAX_DOCS) {
        if (entry->d_type != DT_REG) continue;

        char *dot = strrchr(entry->d_name, '.');
        if (!dot || strcmp(dot, ".json") != 0) continue;

        /* id = filename without extension */
        size_t id_len = dot - entry->d_name;
        if (id_len >= STORAGE_MAX_ID_LEN) continue;
        strncpy(out[n].id, entry->d_name, id_len);
        out[n].id[id_len] = '\0';

        /* read title and modified from file */
        char path[280];
        snprintf(path, sizeof(path), "%s/%s", DOCS_DIR, entry->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;

        char line[256];
        out[n].title[0] = '\0';
        out[n].modified = 0;

        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "\"title\":", 8) == 0) {
                char *start = strchr(line + 8, '"');
                if (start) {
                    start++;
                    char *end = strchr(start, '"');
                    if (end) {
                        size_t len = end - start;
                        if (len >= STORAGE_MAX_TITLE) len = STORAGE_MAX_TITLE - 1;
                        strncpy(out[n].title, start, len);
                        out[n].title[len] = '\0';
                    }
                }
            } else if (strncmp(line, "\"modified\":", 11) == 0) {
                out[n].modified = atol(line + 11);
            }
        }
        fclose(f);
        n++;
    }
    closedir(dir);
    *count = n;
    return ESP_OK;
}

esp_err_t storage_read_doc(const char *id, char **content_out) {
    char path[64];
    snprintf(path, sizeof(path), "%s/%s.json", DOCS_DIR, id);

    FILE *f = fopen(path, "r");
    if (!f) return ESP_ERR_NOT_FOUND;

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = malloc(size + 1);
    if (!buf) { fclose(f); return ESP_ERR_NO_MEM; }

    fread(buf, 1, size, f);
    buf[size] = '\0';
    fclose(f);

    *content_out = buf;
    return ESP_OK;
}

esp_err_t storage_write_doc(const char *id, const char *title, const char *content) {
    char path[64];
    snprintf(path, sizeof(path), "%s/%s.json", DOCS_DIR, id);

    long now = (long)(esp_timer_get_time() / 1000000);

    /* check if file exists to preserve created timestamp */
    long created = now;
    FILE *existing = fopen(path, "r");
    if (existing) {
        char line[64];
        while (fgets(line, sizeof(line), existing)) {
            if (strncmp(line, "\"created\":", 10) == 0) {
                created = atol(line + 10);
                break;
            }
        }
        fclose(existing);
    }

    FILE *f = fopen(path, "w");
    if (!f) return ESP_FAIL;

    /* minimal hand-written JSON — avoids a JSON library dependency */
    fprintf(f, "{\n");
    fprintf(f, "\"title\": \"");
    /* escape title */
    for (const char *p = title; *p; p++) {
        if (*p == '"')       fputs("\\\"", f);
        else if (*p == '\\') fputs("\\\\", f);
        else                 fputc(*p, f);
    }
    fprintf(f, "\",\n");
    fprintf(f, "\"created\": %ld,\n", created);
    fprintf(f, "\"modified\": %ld,\n", now);
    fprintf(f, "\"content\": \"");
    /* escape content */
    for (const char *p = content; *p; p++) {
        if (*p == '"')       fputs("\\\"", f);
        else if (*p == '\\') fputs("\\\\", f);
        else if (*p == '\n') fputs("\\n", f);
        else if (*p == '\r') fputs("\\r", f);
        else                 fputc(*p, f);
    }
    fprintf(f, "\"\n}\n");

    fclose(f);
    return ESP_OK;
}

esp_err_t storage_delete_doc(const char *id) {
    char path[64];
    snprintf(path, sizeof(path), "%s/%s.json", DOCS_DIR, id);
    return (remove(path) == 0) ? ESP_OK : ESP_FAIL;
}

void storage_gen_id(char *out, size_t len) {
    long t = (long)(esp_timer_get_time() / 1000);
    snprintf(out, len, "%lx", t);
}
