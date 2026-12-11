#ifndef KAIROPAD_PLATFORM_PS4_LOG_H
#define KAIROPAD_PLATFORM_PS4_LOG_H

/*
 * GoldHEN plugin logging adapter. Utilities.h supplies klog, and the PRX
 * translation units are compiled with the SDK's __USE_KLOG__ mode. Keep the
 * KairoPad message prefixes intact while routing them through klog.
 */
#include <Utilities.h>

#ifndef klog
#error "GoldHEN Utilities.h did not define klog"
#endif

#ifndef final_printf
#define final_printf(...) klog(__VA_ARGS__)
#endif

#endif /* KAIROPAD_PLATFORM_PS4_LOG_H */
