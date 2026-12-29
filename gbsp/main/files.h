#pragma once
#include <stdbool.h>
#include <stddef.h>

bool gba_write_file(const char *path, const void *data, size_t size);
bool gba_read_file(const char *path, void *data, size_t size);
bool gba_replace_backup(const char *path, const void *data, size_t size);
bool gba_restore_backup(const char *path, void *data, size_t size);
