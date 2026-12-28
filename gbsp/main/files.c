// SPDX-License-Identifier: GPL-2.0-or-later
#include "files.h"
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>

bool gba_write_file(const char *path, const void *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    bool ok = fwrite(data, 1, size, f) == size && !fflush(f) && !fsync(fileno(f));
    return fclose(f) == 0 && ok;
}

bool gba_read_file(const char *path, void *data, size_t size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    bool ok = fread(data, 1, size, f) == size && fgetc(f) == EOF && !ferror(f);
    return fclose(f) == 0 && ok;
}

static bool suffix(char *out, size_t cap, const char *path, const char *ext)
{
    int n = snprintf(out, cap, "%s.%s", path, ext);
    return n > 0 && (size_t)n < cap;
}

// Only a confirmed ENOENT means a new game. Never overwrite a short or
// unreadable save. The caller initializes erased cartridge memory to 0xff.
bool gba_restore_backup(const char *path, void *data, size_t size)
{
    char copy[264];
    struct stat info;
    if (!stat(path, &info))
        return gba_read_file(path, data, size);
    if (errno != ENOENT || !suffix(copy, sizeof(copy), path, "bak"))
        return false;
    if (!stat(copy, &info))
        return gba_read_file(copy, data, size);
    if (errno != ENOENT || !suffix(copy, sizeof(copy), path, "tmp"))
        return false;
    if (!stat(copy, &info))
        return gba_read_file(copy, data, size) && rename(copy, path) == 0;
    return errno == ENOENT;
}

bool gba_replace_backup(const char *path, const void *data, size_t size)
{
    char temp[264], old[264];
    struct stat info;
    if (!suffix(temp, sizeof(temp), path, "tmp") || !suffix(old, sizeof(old), path, "bak"))
        return false;
    bool exists = !stat(path, &info);
    if (exists ? (size_t)info.st_size != size : errno != ENOENT)
        return false;
    if (!gba_write_file(temp, data, size) || stat(temp, &info) || (size_t)info.st_size != size)
        return false;
    if (exists)
    {
        if (remove(old) && errno != ENOENT)
            return false;
        if (rename(path, old))
            return false;
    }
    if (rename(temp, path) == 0)
        return true;
    if (exists)
        rename(old, path);
    return false;
}
