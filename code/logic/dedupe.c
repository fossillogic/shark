/**
 * -----------------------------------------------------------------------------
 * Project: Fossil Logic
 *
 * This file is part of the Fossil Logic project, which aims to develop
 * high-performance, cross-platform applications and libraries. The code
 * contained herein is licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License. You may obtain
 * a copy of the License at:
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 * Author: Michael Gene Brockus (Dreamer)
 * Date: 04/05/2013
 *
 * Copyright (C) 2013-Current Fossil Logic. All rights reserved.
 * -----------------------------------------------------------------------------
 */
#include "fossil/code/dedupe.h"

#define MAX_HASH_LEN 128

int fossil_shark_dedupe(
    const char* dir_path,
    bool use_hash,
    bool interactive,
    bool delete_files,
    bool link_files,
    const char* media /* "text", "json", "fson" */
)
{
    if (!dir_path) return -1;

    /* Default media */
    const char* fmt = (media) ? media : "text";

    fossil_io_filesys_obj_t entries[1024];
    size_t count = 0;

    int rc = fossil_io_filesys_dir_list(dir_path, entries, 1024, &count);
    if (rc < 0) return rc;

    typedef struct file_node_t {
        char path[FOSSIL_FILESYS_MAX_PATH];
        char hash[MAX_HASH_LEN];
        struct file_node_t* next;
    } file_node_t;

    file_node_t* head = NULL;

    /* Output helper */
    #define OUTPUT_DUP(dup, orig)                                     \
        do {                                                          \
            if (strcmp(fmt, "json") == 0) {                           \
                fossil_io_printf(                                     \
                    "{\"duplicate\":\"%s\",\"original\":\"%s\"}\n",   \
                    dup, orig                                         \
                );                                                    \
            } else if (strcmp(fmt, "fson") == 0) {                    \
                fossil_io_printf(                                     \
                    "duplicate:cstr=%s original:cstr=%s\n",                     \
                    dup, orig                                         \
                );                                                    \
            } else {                                                  \
                fossil_io_printf(                                     \
                    "Duplicate found: %s -> %s\n",                    \
                    dup, orig                                         \
                );                                                    \
            }                                                         \
        } while (0)

    for (size_t i = 0; i < count; ++i) {
        fossil_io_filesys_obj_t* obj = &entries[i];

        if (obj->type != FOSSIL_FILESYS_TYPE_FILE)
            continue;

        char file_hash[MAX_HASH_LEN] = {0};

        if (use_hash) {
            fossil_io_filesys_file_t f = {0};

            if (fossil_io_filesys_file_open(&f, obj->path, "rb") != 0)
                continue;

            uint8_t* buffer = malloc(obj->size);
            if (!buffer) {
                fossil_io_filesys_file_close(&f);
                continue;
            }

            size_t read_bytes = fossil_io_filesys_file_read(
                &f, buffer, 1, obj->size
            );

            fossil_io_filesys_file_close(&f);

            if (read_bytes != obj->size) {
                free(buffer);
                continue;
            }

            uint8_t digest[32];
            if (fossil_cryptic_hash_sha256(buffer, obj->size, digest) != 0) {
                free(buffer);
                continue;
            }

            static const char hex[] = "0123456789abcdef";
            for (size_t j = 0; j < sizeof(digest); ++j) {
                file_hash[j * 2] = hex[digest[j] >> 4];
                file_hash[j * 2 + 1] = hex[digest[j] & 0x0f];
            }
            file_hash[sizeof(digest) * 2] = '\0';

            free(buffer);
        } else {
            snprintf(
                file_hash,
                sizeof(file_hash),
                "%zu-%lld",
                obj->size,
                (long long)obj->modified_at
            );
        }

        file_node_t* node = head;
        bool duplicate_found = false;

        while (node) {
            if (strcmp(node->hash, file_hash) == 0) {
                duplicate_found = true;

                OUTPUT_DUP(obj->path, node->path);

                bool do_delete = delete_files;

                if (interactive) {
                    fossil_io_printf("Delete %s? (y/n): ", obj->path);
                    int c = getchar();
                    while (getchar() != '\n');
                    do_delete = (c == 'y' || c == 'Y');
                }

                if (do_delete) {
                    fossil_io_filesys_remove(obj->path, false);

                    if (link_files) {
                        fossil_io_filesys_link_create(
                            node->path,
                            obj->path,
                            true
                        );
                    }
                }

                break;
            }

            node = node->next;
        }

        if (!duplicate_found) {
            file_node_t* new_node = malloc(sizeof(file_node_t));
            if (!new_node) continue;

            strncpy(new_node->path, obj->path, sizeof(new_node->path) - 1);
            new_node->path[sizeof(new_node->path) - 1] = '\0';

            strncpy(new_node->hash, file_hash, sizeof(new_node->hash) - 1);
            new_node->hash[sizeof(new_node->hash) - 1] = '\0';

            new_node->next = head;
            head = new_node;
        }
    }

    /* Cleanup */
    file_node_t* tmp;
    while (head) {
        tmp = head;
        head = head->next;
        free(tmp);
    }

    return 0;
}
