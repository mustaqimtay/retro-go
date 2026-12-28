// SPDX-License-Identifier: GPL-2.0-or-later
#include "files.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

static unsigned char cartridge[128 * 1024], loaded[sizeof(cartridge)];
static const char *save = "test.gba.sram", *old = "test.gba.sram.bak", *temp = "test.gba.sram.tmp";

static void check_save(void)
{
    memset(loaded, 0, sizeof(loaded));
    assert(gba_restore_backup(save, loaded, sizeof(loaded)));
    assert(memcmp(cartridge, loaded, sizeof(loaded)) == 0);
}

int main(void)
{
    char dir[] = "/tmp/gba-files.XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
    memset(loaded, 0xff, sizeof(loaded));
    assert(gba_restore_backup(save, loaded, sizeof(loaded)) && loaded[0] == 0xff);
    cartridge[0] = 0x35;
    cartridge[65536] = 0xa7;
    assert(gba_replace_backup(save, cartridge, sizeof(cartridge)));
    check_save();

    // Simulate interruption between the two renames on FAT.
    assert(!rename(save, old));
    assert(gba_write_file(temp, loaded, 512));
    check_save();
    cartridge[65536]++;
    assert(gba_replace_backup(save, cartridge, sizeof(cartridge)));
    check_save();
    assert(gba_read_file(old, loaded, sizeof(loaded)) && loaded[65536] == 0xa7);

    // Never overwrite a truncated or oversized primary, even with a good backup.
    for (int diff = -1; diff <= 1; diff += 2)
    {
        assert(!truncate(save, (off_t)sizeof(loaded) + diff));
        assert(!gba_restore_backup(save, loaded, sizeof(loaded)));
        assert(!gba_replace_backup(save, cartridge, sizeof(cartridge)));
    }
    assert(!remove(save) && !remove(old));
    assert(gba_write_file(temp, cartridge, 1024));
    assert(!gba_restore_backup(save, loaded, sizeof(loaded)));
    assert(gba_write_file(temp, cartridge, sizeof(cartridge)));
    check_save();
    assert(access(temp, F_OK) && !remove(save));
    assert(!chdir("/") && !rmdir(dir));
    puts("GBA cartridge file tests passed");
}
