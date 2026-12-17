#include <stdio.h>
#include <stdlib.h>

#include "kk/native_context.h"
#include "kk/platform/file.h"
#include "kk/platform/guest_memory.h"

void kk_plat_file_log(const char *text) {
    (void)text;
}

static void test_target(KkGmCpu *cpu, u8 *base) {
    (void)base;
    cpu->r[3] = 0x12345678u;
}

static int fail(const char *message) {
    fprintf(stderr, "guest-memory smoke: %s\n", message);
    kk_gm_shutdown();
    return 1;
}

int main(void) {
    KkGmCpu cpu = {0};
    KkGmNative saved;
    u32 result;

    if (kk_gm_init() != 0)
        return fail("could not reserve 4 GB guest address space");
    if (kk_gm_map(0x00010000u, 0x1000u) != 0)
        return fail("could not map a guest page");
    if (!kk_gm_mapped(0x00010000u, 4) || kk_gm_mapped(0x00020000u, 4))
        return fail("mapped-page tracking is incorrect");

    kk_gm_store_u32(0x00010000u, 0x12345678u);
    if (kk_gm_load_u32(0x00010000u) != 0x12345678u)
        return fail("big-endian guest load/store failed");

    if (kk_gm_stack_create(0x70000000u, 0x10000u) != 0)
        return fail("could not create guest stack");
    cpu.r[1] = 0x70010000u;
    cpu.lr = 0xABCDEF01u;
    kk_gm_cpu_set(&cpu);
    kk_gm_native_enter(&saved);
    kk_native_stack_store_u32(-4, 0xAABBCCDDu);
    if (!kk_gm_stack_written(0x7000FFFCu, 4))
        return fail("guest stack write tracking failed");
    if (kk_native_stack_load_u32(-4) != 0xAABBCCDDu)
        return fail("native guest-stack access failed");

    if (kk_gm_register(0x1000u, test_target) != 0)
        return fail("could not register native-call target");
    result = kk_native_call_u32_0(0x1000u, 0x5555u, -16);
    if (result != 0x12345678u || cpu.r[1] != 0x70010000u || cpu.lr != 0xABCDEF01u)
        return fail("native guest call did not preserve the caller context");

    kk_gm_native_leave(&saved);
    kk_gm_cpu_set(0);
    kk_gm_shutdown();
    puts("PASS guest-memory Android POSIX smoke");
    return 0;
}
