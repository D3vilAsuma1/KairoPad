#ifndef KAIROPAD_PS4_SAFE_RTLD_H
#define KAIROPAD_PS4_SAFE_RTLD_H

/* Minimal syscall-backed startup services for the Safe Observer only.
 * Hidden visibility keeps bootstrap calls out of the not-yet-relocated GOT. */
#define KP_SAFE_HIDDEN __attribute__((visibility("hidden")))

KP_SAFE_HIDDEN int kp_safe_rtld_init(void);
KP_SAFE_HIDDEN void kp_safe_early_log(const char *message);
KP_SAFE_HIDDEN long kp_safe_syscall3(long number, long arg1, long arg2, long arg3);

#endif /* KAIROPAD_PS4_SAFE_RTLD_H */
