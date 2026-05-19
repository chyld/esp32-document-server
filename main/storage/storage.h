#pragma once

#include "esp_err.h"
#include <stddef.h>

#define STORAGE_MAX_DOCS     64
#define STORAGE_MAX_ID_LEN   16
#define STORAGE_MAX_TITLE    128
#define STORAGE_MOUNT_POINT  "/storage"

typedef struct {
    char id[STORAGE_MAX_ID_LEN];
    char title[STORAGE_MAX_TITLE];
    long modified;
} doc_meta_t;

esp_err_t storage_init(void);
esp_err_t storage_list_docs(doc_meta_t *out, int *count);
esp_err_t storage_read_doc(const char *id, char **content_out);
esp_err_t storage_write_doc(const char *id, const char *title, const char *content);
esp_err_t storage_delete_doc(const char *id);
void      storage_gen_id(char *out, size_t len);
