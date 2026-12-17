#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "kk/platform/file.h"
#include "kk/platform/guest.h"
#include "kk/platform/game_guest.h"
#include "kk/platform/guest_memory.h"
#include "kk/platform/thread.h"

static u32 s_last_guest_call;

void kk_game_guest_call(u32 address, KkGmCpu *cpu, u8 *base) {
    (void)base;
    s_last_guest_call = address;
    if (address == 0x12345678u && cpu != 0)
        cpu->r[3] = 0xABCDu;
}

static int check(int ok, const char *message) {
    if (!ok) {
        fprintf(stderr, "POSIX platform smoke: %s\n", message);
        return 0;
    }
    return 1;
}

int main(void) {
    char folder[] = "/tmp/kk-android-runtime-XXXXXX";
    char data[8] = {0};
    char async_data[8] = {0};
    char file_path[512];
    char *root;
    KkPlatFile *file;
    KkPlatFileRead *async_read;
    KkPlatMutex *mutex;
    KkGmCpu cpu = {0};
    u64 file_size = 0;
    s32 is_directory = 0;
    int ok = 1;

    root = mkdtemp(folder);
    if (!check(root != 0, "mkdtemp failed")) return 1;
    ok &= check(kk_plat_file_mount("game", root) == 0, "could not mount game folder");

    file = kk_plat_file_open("game:/smoke.bin",
        KK_PLAT_FILE_READ | KK_PLAT_FILE_WRITE | KK_PLAT_FILE_CREATE | KK_PLAT_FILE_TRUNCATE);
    ok &= check(file != 0, "could not open mounted file");
    if (file != 0) {
        ok &= check(kk_plat_file_write(file, "KONGDATA", 8) == 8, "file write failed");
        ok &= check(kk_plat_file_seek(file, 0, KK_PLAT_SEEK_SET) == 0, "file seek failed");
        ok &= check(kk_plat_file_read(file, data, 8) == 8 && memcmp(data, "KONGDATA", 8) == 0,
                    "file read/seek mismatch");
        async_read = kk_plat_file_read_async(file, 0, async_data, 8);
        ok &= check(async_read != 0, "could not start asynchronous read");
        if (async_read != 0) {
            ok &= check(kk_plat_file_read_wait(async_read, 3000) == KK_PLAT_READ_DONE,
                        "asynchronous read did not finish");
            ok &= check(memcmp(async_data, "KONGDATA", 8) == 0, "asynchronous read data mismatch");
            kk_plat_file_read_free(async_read);
        }
        ok &= check(kk_plat_file_size(file) == 8, "file size mismatch");
        kk_plat_file_close(file);
    }
    ok &= check(kk_plat_file_stat("game:/smoke.bin", &is_directory, &file_size) == 1 &&
                !is_directory && file_size == 8, "mounted stat failed");

    mutex = kk_plat_mutex_create();
    ok &= check(mutex != 0, "mutex create failed");
    if (mutex != 0) {
        kk_plat_mutex_lock(mutex);
        ok &= check(kk_plat_mutex_try_lock(mutex) == 1, "recursive mutex try-lock failed");
        kk_plat_mutex_unlock(mutex);
        kk_plat_mutex_unlock(mutex);
        kk_plat_mutex_destroy(mutex);
    }

    ok &= check(kk_gm_init() == 0, "guest memory init failed");
    if (ok) {
        ok &= check(kk_gm_map(0x00010000u, 0x1000u) == 0, "guest page map failed");
        {
            KkGuestCall memset_call = kk_guest_find(0x820F70A0u);
            KkGuestRegs regs = {0};
            ok &= check(memset_call != 0, "guest memset function was not registered");
            if (memset_call != 0) {
                regs.r[3] = 0x00010000u;
                regs.r[4] = 0x5Au;
                regs.r[5] = 16u;
                ok &= check(memset_call(&regs, kk_gm_base()) == 1, "direct guest memset call was not handled");
                ok &= check(kk_gm_load_u32(0x00010000u) == 0x5A5A5A5Au,
                            "direct guest memset wrote the wrong bytes");
            }

            cpu.r[3] = 0x00010004u;
            cpu.r[4] = 0xA5u;
            cpu.r[5] = 4u;
            kk_game_guest_unresolved(0x820F70A0u, &cpu, kk_gm_base()); /* guest memset */
            ok &= check(kk_gm_load_u32(0x00010004u) == 0xA5A5A5A5u,
                        "guest CRT dispatch (memset) failed");
        }

        cpu.r[3] = 0x00010010u;
        kk_game_guest_unresolved(0x82107420u, &cpu, kk_gm_base()); /* QueryPerformanceCounter */
        ok &= check(kk_gm_load_u64(0x00010010u) != 0, "performance counter guest import failed");

        cpu.r[3] = 0x00010018u;
        kk_game_guest_unresolved(0x82107438u, &cpu, kk_gm_base()); /* QueryPerformanceFrequency */
        ok &= check(kk_gm_load_u64(0x00010018u) == 1000000000ull,
                    "performance frequency guest import failed");

        cpu.r[3] = 0;
        kk_game_guest_unresolved(0x82106C08u, &cpu, kk_gm_base()); /* GetTickCount */
        ok &= check(cpu.r[3] != 0, "GetTickCount guest import failed");

        cpu.r[3] = 0x00010020u;
        kk_game_guest_unresolved(0x82107970u, &cpu, kk_gm_base()); /* GetSystemTimeAsFileTime */
        ok &= check(kk_gm_load_u64(0x00010020u) > 116444736000000000ull,
                    "FILETIME guest import failed");

        cpu.r[3] = 0x00010028u;
        kk_game_guest_unresolved(0x82106F48u, &cpu, kk_gm_base()); /* GetLocalTime */
        ok &= check(kk_gm_load_u16(0x00010028u) >= 2020u &&
                    kk_gm_load_u16(0x00010028u) <= 2100u,
                    "SYSTEMTIME guest import failed");

        cpu.r[3] = 0;
        kk_game_guest_unresolved(0x821069D0u, &cpu, kk_gm_base()); /* GetCurrentThreadId */
        ok &= check(cpu.r[3] != 0, "GetCurrentThreadId guest import failed");

        /* The fallback bridge handles functions that the PPC-to-host lowerer cannot emit. */
        memcpy(kk_gm_base() + 0x10100u, "raw %s", 7);
        cpu.r[3] = 0x10200u;
        cpu.r[4] = 32u;
        cpu.r[5] = 0x10100u;
        kk_game_guest_unresolved(0x823EA248u, &cpu, kk_gm_base());
        ok &= check(cpu.r[3] == 6u &&
                    memcmp(kk_gm_base() + 0x10200u, "raw %s", 7) == 0,
                    "variadic formatting fallback failed");

        cpu.r[3] = 0x111u;
        cpu.r[4] = 0x222u;
        kk_game_guest_unresolved(0x82402FA8u, &cpu, kk_gm_base());
        ok &= check(s_last_guest_call == 0x82850EE8u, "obj_unlink tail-call fallback failed");

        cpu.r[3] = 0x333u;
        kk_game_guest_unresolved(0x82403790u, &cpu, kk_gm_base());
        ok &= check(s_last_guest_call == 0x82851540u, "obj_unlink_all tail-call fallback failed");

        cpu.r[1] = 0x00010000u;
        cpu.r[3] = 0x12345678u;
        cpu.r[4] = 0x00020000u;
        cpu.r[5] = 256u;
        cpu.r[6] = 0x00030000u;
        kk_game_guest_unresolved(0x823EBD30u, &cpu, kk_gm_base());
        ok &= check(cpu.r[3] == 0xABCDu && s_last_guest_call == 0x820FFDA0u &&
                    kk_gm_load_u32(0x00010004u) == 0x00030000u,
                    "guest action-dispatch fallback failed");
    }
    kk_gm_shutdown();

    kk_plat_file_mount("game", 0);
    snprintf(file_path, sizeof(file_path), "%s/smoke.bin", root);
    unlink(file_path);
    rmdir(root);

    if (!ok) return 1;
    puts("PASS Android POSIX files, mutexes and guest CRT dispatch");
    return 0;
}
