/*
 * Minimal entry point for KairoPad Safe Observer.
 *
 * Deliberately excludes the SDK's __kernel_init(), __rtld_init(), and
 * __patch_init() startup chain. The restricted resolver runs before main().
 */
#include "safe_rtld.h"

#include <stddef.h>
#include <stdint.h>

extern void (*__init_array_start[])(int, char **, char **)
    __attribute__((visibility("hidden")));
extern void (*__init_array_end[])(int, char **, char **)
    __attribute__((visibility("hidden")));
extern void (*__fini_array_start[])(void)
    __attribute__((visibility("hidden")));
extern void (*__fini_array_end[])(void)
    __attribute__((visibility("hidden")));
extern unsigned char __bss_start[] __attribute__((visibility("hidden")));
extern unsigned char __bss_end[] __attribute__((visibility("hidden")));

extern int main(int argc, char **argv, char **envp);

int
_start(void)
{
    uintptr_t bss_begin = (uintptr_t)__bss_start;
    uintptr_t bss_end = (uintptr_t)__bss_end;
    uintptr_t init_begin;
    uintptr_t init_end;
    uintptr_t fini_begin;
    uintptr_t fini_end;
    uintptr_t cursor;
    size_t count;
    size_t i;
    int status;

    if (bss_begin == 0u || bss_end < bss_begin) {
        kp_safe_early_log("[KairoPad][SAFE-CRT] invalid BSS boundaries\n");
        return 120;
    }

    for (cursor = bss_begin; cursor < bss_end; ++cursor) {
        *(volatile unsigned char *)cursor = 0u;
    }

    if (kp_safe_rtld_init() != 0) {
        kp_safe_early_log("[KairoPad][SAFE-CRT] runtime initialization failed\n");
        return 121;
    }

    init_begin = (uintptr_t)__init_array_start;
    init_end = (uintptr_t)__init_array_end;
    if (init_begin != 0u && init_end >= init_begin) {
        count = (size_t)((init_end - init_begin) /
                         sizeof(void (*)(int, char **, char **)));
        for (i = 0u; i < count; ++i) {
            __init_array_start[i](0, NULL, NULL);
        }
    }

    status = main(0, NULL, NULL);

    fini_begin = (uintptr_t)__fini_array_start;
    fini_end = (uintptr_t)__fini_array_end;
    if (fini_begin != 0u && fini_end >= fini_begin) {
        count = (size_t)((fini_end - fini_begin) / sizeof(void (*)(void)));
        for (i = count; i > 0u; --i) {
            __fini_array_start[i - 1u]();
        }
    }

    return status;
}
