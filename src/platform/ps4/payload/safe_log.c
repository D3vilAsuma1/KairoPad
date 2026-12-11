/* Minimal klog_printf provider for XCP logging in the Safe Observer build. */
#include "safe_rtld.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

__attribute__((visibility("hidden"))) int
klog_printf(const char *format, ...)
{
    char buffer[640];
    va_list arguments;
    int length;

    if (format == NULL) {
        return -1;
    }

    va_start(arguments, format);
    length = vsnprintf(buffer, sizeof(buffer), format, arguments);
    va_end(arguments);

    if (length < 0) {
        return length;
    }

    (void)kp_safe_syscall3(0x259L, 7L, (long)(uintptr_t)buffer, 0L);
    return length;
}
