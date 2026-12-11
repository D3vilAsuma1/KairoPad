/*
 * KairoPad Safe Observer runtime linker.
 *
 * This deliberately does not use the third-party payload SDK CRT runtime.
 * It supports only the small import/relocation surface emitted for the
 * ObserverProbe and fails closed on unknown dependencies or relocation types.
 *
 * No kernel memory inspection, credential changes, process-root/jail changes,
 * kernel patching, or kernel-symbol-table fallback is performed here.
 */
#include "safe_rtld.h"
#include "safe_rtld_bounds.h"

#include <stddef.h>
#include <stdint.h>

/* Minimal ELF64 definitions: keep this runtime independent of the SDK CRT
 * headers and of the SDK's compatibility-header symlink placeholders. */
typedef struct KpElf64Dyn {
    int64_t d_tag;
    union {
        uint64_t d_val;
        uint64_t d_ptr;
    } d_un;
} Elf64_Dyn;

typedef struct KpElf64Sym {
    uint32_t st_name;
    uint8_t st_info;
    uint8_t st_other;
    uint16_t st_shndx;
    uint64_t st_value;
    uint64_t st_size;
} Elf64_Sym;

typedef struct KpElf64Rela {
    uint64_t r_offset;
    uint64_t r_info;
    int64_t r_addend;
} Elf64_Rela;

typedef int64_t Elf64_Sxword;

#define DT_NULL       0
#define DT_NEEDED     1
#define DT_PLTRELSZ   2
#define DT_HASH       4
#define DT_STRTAB     5
#define DT_SYMTAB     6
#define DT_RELA       7
#define DT_RELASZ     8
#define DT_RELAENT    9
#define DT_STRSZ     10
#define DT_SYMENT    11
#define DT_PLTREL    20
#define DT_JMPREL    23

#define SHN_UNDEF     0u
#define SHN_ABS       0xfff1u
#define SHN_LORESERVE 0xff00u
#define STB_LOCAL     0u
#define STB_GLOBAL    1u
#define STB_WEAK      2u
#define STT_NOTYPE    0u
#define STT_OBJECT    1u
#define STT_FUNC      2u

#define R_X86_64_64       1u
#define R_X86_64_GLOB_DAT 6u
#define R_X86_64_JMP_SLOT 7u
#define R_X86_64_RELATIVE 8u

#define ELF64_R_SYM(info)  ((uint32_t)((uint64_t)(info) >> 32))
#define ELF64_R_TYPE(info) ((uint32_t)((uint64_t)(info) & 0xffffffffu))
#define ELF64_ST_BIND(info) ((uint8_t)(info) >> 4)
#define ELF64_ST_TYPE(info) ((uint8_t)(info) & 0x0fu)

#define KP_SYS_DYNLIB_DLSYM 591L
#define KP_SYS_KLOG         0x259L

#define KP_LIBKERNEL_HANDLE_A 1u
#define KP_LIBKERNEL_HANDLE_B 0x2001u
#define KP_LIBC_HANDLE        2u

#define KP_MAX_DYNAMIC_ENTRIES 256u
#define KP_MAX_NEEDED_LIBS       8u

#define KP_SYSLOG_CONSOLE 7L

extern unsigned char __image_start[] __attribute__((visibility("hidden")));
extern unsigned char __image_end[] __attribute__((visibility("hidden")));
extern unsigned char __kp_text_start[] __attribute__((visibility("hidden")));
extern unsigned char __kp_text_end[] __attribute__((visibility("hidden")));
extern unsigned char __kp_meta_start[] __attribute__((visibility("hidden")));
extern unsigned char __kp_meta_end[] __attribute__((visibility("hidden")));
extern unsigned char __kp_data_start[] __attribute__((visibility("hidden")));
extern unsigned char __kp_data_end[] __attribute__((visibility("hidden")));
extern Elf64_Dyn _DYNAMIC[] __attribute__((visibility("hidden")));

typedef struct KpLoadedLibrary {
    const char *name;
    uint32_t handle;
} KpLoadedLibrary;

typedef struct KpDynamicInfo {
    Elf64_Sym *symtab;
    const char *strtab;
    size_t strsz;
    Elf64_Rela *rela;
    size_t relasz;
    Elf64_Rela *jmprel;
    size_t pltrelsz;
    uint32_t *hash;
    size_t symbol_count;
    size_t needed_offsets[KP_MAX_NEEDED_LIBS];
    size_t needed_count;
    int has_pltrel;
    int has_relaent;
    int has_syment;
    Elf64_Sxword pltrel_kind;
} KpDynamicInfo;

/* safe_crt.c clears the complete BSS range before calling this runtime.
 * Keep bootstrap metadata in BSS rather than zero-initializing it on the
 * stack: a compiler may lower `KpDynamicInfo info = {0}` to a call through
 * memset@plt, but the PLT is not usable until relocations have been applied.
 */
static KpDynamicInfo g_dynamic_info;
static uintptr_t g_image_base;
static uintptr_t g_image_end;
static KpSafeSegmentRange g_load_segments[3];
static KpLoadedLibrary g_libraries[KP_MAX_NEEDED_LIBS];
static size_t g_library_count;

/* Fixed-argument syscall wrappers avoid the SDK's variadic six-argument
 * wrapper, which reads arguments that callers may not have supplied. */
long
kp_safe_syscall3(long number, long arg1, long arg2, long arg3)
{
    long result = number;
    unsigned char error;

    __asm__ volatile("syscall"
                     : "+a"(result), "=@ccc"(error)
                     : "D"(arg1), "S"(arg2), "d"(arg3)
                     : "rcx", "r11", "memory");

    return error != 0u ? -result : result;
}

void
kp_safe_early_log(const char *message)
{
    if (message == NULL) {
        return;
    }

    (void)kp_safe_syscall3(KP_SYS_KLOG,
                           KP_SYSLOG_CONSOLE,
                           (long)(uintptr_t)message,
                           0L);
}

static int
kp_range_in_loaded_segments(uintptr_t address, size_t length)
{
    return kp_safe_range_in_segments(g_load_segments, 3u, address, length,
                                     KP_SAFE_SEGMENT_READ);
}

static int
kp_range_in_metadata(uintptr_t address, size_t length)
{
    return kp_safe_range_contains(g_load_segments[1].begin,
                                  g_load_segments[1].end,
                                  address, length);
}

static int
kp_range_in_writable_segment(uintptr_t address, size_t length)
{
    return kp_safe_range_in_segments(g_load_segments, 3u, address, length,
                                     KP_SAFE_SEGMENT_WRITE);
}

static int
kp_range_in_executable_segment(uintptr_t address, size_t length)
{
    return kp_safe_range_in_segments(g_load_segments, 3u, address, length,
                                     KP_SAFE_SEGMENT_EXEC);
}

static int
kp_metadata_offset_to_address(uint64_t offset, size_t length,
                              uintptr_t *address)
{
    uintptr_t candidate;

    if (address == NULL || offset > (uint64_t)(UINTPTR_MAX - g_image_base)) {
        return -1;
    }

    candidate = g_image_base + (uintptr_t)offset;
    if (!kp_range_in_metadata(candidate, length)) {
        return -1;
    }

    *address = candidate;
    return 0;
}

static int
kp_image_offset_to_address(uint64_t offset, size_t length,
                           uintptr_t *address)
{
    uintptr_t candidate;

    if (address == NULL || offset > (uint64_t)(UINTPTR_MAX - g_image_base)) {
        return -1;
    }

    candidate = g_image_base + (uintptr_t)offset;
    if (!kp_range_in_loaded_segments(candidate, length)) {
        return -1;
    }

    *address = candidate;
    return 0;
}

static int
kp_string_offset_valid(const char *table, size_t table_size, size_t offset)
{
    size_t i;

    if (table == NULL || offset >= table_size) {
        return 0;
    }

    for (i = offset; i < table_size; ++i) {
        if (table[i] == '\0') {
            return 1;
        }
    }

    return 0;
}

static int
kp_string_equals(const char *left, const char *right)
{
    size_t i = 0u;

    if (left == NULL || right == NULL) {
        return 0;
    }

    while (left[i] != '\0' && right[i] != '\0') {
        if (left[i] != right[i]) {
            return 0;
        }
        ++i;
    }

    return left[i] == right[i];
}

static int
kp_raw_dlsym(uint32_t handle, const char *name, uintptr_t *address)
{
    uintptr_t resolved = 0u;
    long rc;

    if (name == NULL || address == NULL || handle == 0u) {
        return -1;
    }

    rc = kp_safe_syscall3(KP_SYS_DYNLIB_DLSYM,
                          (long)handle,
                          (long)(uintptr_t)name,
                          (long)(uintptr_t)&resolved);
    if (rc < 0L || resolved == 0u) {
        return -1;
    }

    *address = resolved;
    return 0;
}

static int
kp_select_libkernel_handle(uint32_t *handle)
{
    uintptr_t symbol = 0u;

    if (handle == NULL) {
        return -1;
    }

    if (kp_raw_dlsym(KP_LIBKERNEL_HANDLE_A, "getpid", &symbol) == 0) {
        *handle = KP_LIBKERNEL_HANDLE_A;
        return 0;
    }

    symbol = 0u;
    if (kp_raw_dlsym(KP_LIBKERNEL_HANDLE_B, "getpid", &symbol) == 0) {
        *handle = KP_LIBKERNEL_HANDLE_B;
        return 0;
    }

    return -1;
}

static int
kp_add_needed_library(const char *name)
{
    uint32_t handle = 0u;
    size_t i;

    if (name == NULL || g_library_count >= KP_MAX_NEEDED_LIBS) {
        return -1;
    }

    for (i = 0u; i < g_library_count; ++i) {
        if (kp_string_equals(g_libraries[i].name, name)) {
            return 0;
        }
    }

    if (kp_string_equals(name, "libkernel.sprx")) {
        if (kp_select_libkernel_handle(&handle) != 0) {
            kp_safe_early_log("[KairoPad][SAFE-RTLD] libkernel handle unavailable\n");
            return -1;
        }
    } else if (kp_string_equals(name, "libSceLibcInternal.sprx")) {
        handle = KP_LIBC_HANDLE;
    } else {
        kp_safe_early_log("[KairoPad][SAFE-RTLD] unsupported DT_NEEDED library\n");
        return -1;
    }

    g_libraries[g_library_count].name = name;
    g_libraries[g_library_count].handle = handle;
    ++g_library_count;
    return 0;
}

static int
kp_collect_dynamic_info(KpDynamicInfo *info)
{
    enum {
        SEEN_HASH      = 1u << 0,
        SEEN_STRTAB    = 1u << 1,
        SEEN_STRSZ     = 1u << 2,
        SEEN_SYMTAB    = 1u << 3,
        SEEN_RELA      = 1u << 4,
        SEEN_RELASZ    = 1u << 5,
        SEEN_RELAENT   = 1u << 6,
        SEEN_SYMENT    = 1u << 7,
        SEEN_JMPREL    = 1u << 8,
        SEEN_PLTRELSZ  = 1u << 9,
        SEEN_PLTREL    = 1u << 10
    };
    uintptr_t dynamic_address = (uintptr_t)_DYNAMIC;
    uint32_t seen = 0u;
    size_t i;
    int found_null = 0;

#define KP_MARK_DYNAMIC_TAG(bit) do { \
        if ((seen & (bit)) != 0u) { \
            return -1; \
        } \
        seen |= (bit); \
    } while (0)

    if (info == NULL || dynamic_address == 0u ||
        !kp_range_in_metadata(dynamic_address, sizeof(Elf64_Dyn))) {
        return -1;
    }

    for (i = 0u; i < KP_MAX_DYNAMIC_ENTRIES; ++i) {
        uintptr_t entry_address;
        Elf64_Dyn *entry;
        size_t entry_offset = i * sizeof(Elf64_Dyn);

        if ((uintptr_t)entry_offset > UINTPTR_MAX - dynamic_address) {
            return -1;
        }
        entry_address = dynamic_address + (uintptr_t)entry_offset;
        if (!kp_range_in_metadata(entry_address, sizeof(Elf64_Dyn))) {
            return -1;
        }
        entry = (Elf64_Dyn *)entry_address;

        if (entry->d_tag == DT_NULL) {
            found_null = 1;
            break;
        }

        switch (entry->d_tag) {
        case DT_NEEDED:
            if (info->needed_count >= KP_MAX_NEEDED_LIBS) {
                return -1;
            }
#if SIZE_MAX < UINT64_MAX
            if (entry->d_un.d_val > (uint64_t)SIZE_MAX) {
                return -1;
            }
#endif
            info->needed_offsets[info->needed_count] =
                (size_t)entry->d_un.d_val;
            ++info->needed_count;
            break;
        case DT_HASH: {
            uintptr_t pointer;
            KP_MARK_DYNAMIC_TAG(SEEN_HASH);
            if (kp_metadata_offset_to_address(entry->d_un.d_ptr,
                                               2u * sizeof(uint32_t),
                                               &pointer) != 0) {
                return -1;
            }
            info->hash = (uint32_t *)pointer;
            break;
        }
        case DT_STRTAB: {
            uintptr_t pointer;
            KP_MARK_DYNAMIC_TAG(SEEN_STRTAB);
            if (kp_metadata_offset_to_address(entry->d_un.d_ptr, 1u,
                                               &pointer) != 0) {
                return -1;
            }
            info->strtab = (const char *)pointer;
            break;
        }
        case DT_STRSZ:
            KP_MARK_DYNAMIC_TAG(SEEN_STRSZ);
#if SIZE_MAX < UINT64_MAX
            if (entry->d_un.d_val > (uint64_t)SIZE_MAX) {
                return -1;
            }
#endif
            info->strsz = (size_t)entry->d_un.d_val;
            break;
        case DT_SYMTAB: {
            uintptr_t pointer;
            KP_MARK_DYNAMIC_TAG(SEEN_SYMTAB);
            if (kp_metadata_offset_to_address(entry->d_un.d_ptr, 1u,
                                               &pointer) != 0) {
                return -1;
            }
            info->symtab = (Elf64_Sym *)pointer;
            break;
        }
        case DT_RELA: {
            uintptr_t pointer;
            KP_MARK_DYNAMIC_TAG(SEEN_RELA);
            if (kp_metadata_offset_to_address(entry->d_un.d_ptr, 1u,
                                               &pointer) != 0) {
                return -1;
            }
            info->rela = (Elf64_Rela *)pointer;
            break;
        }
        case DT_RELASZ:
            KP_MARK_DYNAMIC_TAG(SEEN_RELASZ);
#if SIZE_MAX < UINT64_MAX
            if (entry->d_un.d_val > (uint64_t)SIZE_MAX) {
                return -1;
            }
#endif
            info->relasz = (size_t)entry->d_un.d_val;
            break;
        case DT_JMPREL: {
            uintptr_t pointer;
            KP_MARK_DYNAMIC_TAG(SEEN_JMPREL);
            if (kp_metadata_offset_to_address(entry->d_un.d_ptr, 1u,
                                               &pointer) != 0) {
                return -1;
            }
            info->jmprel = (Elf64_Rela *)pointer;
            break;
        }
        case DT_PLTRELSZ:
            KP_MARK_DYNAMIC_TAG(SEEN_PLTRELSZ);
#if SIZE_MAX < UINT64_MAX
            if (entry->d_un.d_val > (uint64_t)SIZE_MAX) {
                return -1;
            }
#endif
            info->pltrelsz = (size_t)entry->d_un.d_val;
            break;
        case DT_PLTREL:
            KP_MARK_DYNAMIC_TAG(SEEN_PLTREL);
            info->has_pltrel = 1;
            info->pltrel_kind = (Elf64_Sxword)entry->d_un.d_val;
            break;
        case DT_RELAENT:
            KP_MARK_DYNAMIC_TAG(SEEN_RELAENT);
            if (entry->d_un.d_val != sizeof(Elf64_Rela)) {
                return -1;
            }
            info->has_relaent = 1;
            break;
        case DT_SYMENT:
            KP_MARK_DYNAMIC_TAG(SEEN_SYMENT);
            if (entry->d_un.d_val != sizeof(Elf64_Sym)) {
                return -1;
            }
            info->has_syment = 1;
            break;
        default:
            break;
        }
    }

    if (!found_null || (seen & (SEEN_HASH | SEEN_STRTAB | SEEN_STRSZ |
                                SEEN_SYMTAB | SEEN_RELA | SEEN_RELASZ |
                                SEEN_RELAENT | SEEN_SYMENT)) !=
                       (SEEN_HASH | SEEN_STRTAB | SEEN_STRSZ |
                        SEEN_SYMTAB | SEEN_RELA | SEEN_RELASZ |
                        SEEN_RELAENT | SEEN_SYMENT) ||
        info->strtab == NULL || info->strsz == 0u ||
        info->symtab == NULL || info->hash == NULL || !info->has_syment) {
        return -1;
    }

    if (!kp_range_in_metadata((uintptr_t)info->strtab, info->strsz) ||
        !kp_range_in_metadata((uintptr_t)info->hash, 2u * sizeof(uint32_t))) {
        return -1;
    }

    {
        size_t bucket_count = (size_t)info->hash[0];
        size_t chain_count = (size_t)info->hash[1];
        size_t hash_words;

        if (bucket_count == 0u || chain_count == 0u ||
            bucket_count > (SIZE_MAX / sizeof(uint32_t)) - 2u ||
            chain_count > (SIZE_MAX / sizeof(uint32_t)) - 2u - bucket_count) {
            return -1;
        }
        hash_words = 2u + bucket_count + chain_count;
        if (hash_words > SIZE_MAX / sizeof(uint32_t) ||
            !kp_range_in_metadata((uintptr_t)info->hash,
                                  hash_words * sizeof(uint32_t))) {
            return -1;
        }
        info->symbol_count = chain_count;
    }

    if (info->symbol_count > SIZE_MAX / sizeof(Elf64_Sym) ||
        !kp_range_in_metadata((uintptr_t)info->symtab,
                              info->symbol_count * sizeof(Elf64_Sym))) {
        return -1;
    }

    if (info->relasz != 0u) {
        if (info->rela == NULL ||
            info->relasz % sizeof(Elf64_Rela) != 0u ||
            !kp_range_in_metadata((uintptr_t)info->rela, info->relasz)) {
            return -1;
        }
    } else if (info->rela != NULL) {
        return -1;
    }

    if (info->pltrelsz != 0u) {
        if (info->jmprel == NULL || !info->has_pltrel ||
            info->pltrel_kind != DT_RELA ||
            info->pltrelsz % sizeof(Elf64_Rela) != 0u ||
            !kp_range_in_metadata((uintptr_t)info->jmprel,
                                  info->pltrelsz)) {
            return -1;
        }
    } else if (info->jmprel != NULL || info->has_pltrel) {
        return -1;
    }

    for (i = 0u; i < info->needed_count; ++i) {
        size_t offset = info->needed_offsets[i];
        if (!kp_string_offset_valid(info->strtab, info->strsz, offset) ||
            kp_add_needed_library(info->strtab + offset) != 0) {
            return -1;
        }
    }

    if (info->needed_count != 2u || g_library_count != 2u) {
        return -1;
    }

#undef KP_MARK_DYNAMIC_TAG
    return 0;
}

static int
kp_resolve_symbol(const KpDynamicInfo *info, size_t symbol_index,
                  uintptr_t *value)
{
    const Elf64_Sym *symbol;
    const char *name;
    uint8_t binding;
    uint8_t type;
    size_t i;

    if (info == NULL || value == NULL || info->symtab == NULL ||
        symbol_index >= info->symbol_count) {
        return -1;
    }

    symbol = &info->symtab[symbol_index];
    binding = (uint8_t)ELF64_ST_BIND(symbol->st_info);
    type = (uint8_t)ELF64_ST_TYPE(symbol->st_info);

    if (type != STT_NOTYPE && type != STT_OBJECT && type != STT_FUNC) {
        return -1;
    }

    /* Validate binding before handling SHN_ABS or any other section index. */
    if (binding != STB_LOCAL && binding != STB_GLOBAL &&
        binding != STB_WEAK) {
        return -1;
    }

    if (symbol->st_shndx != SHN_UNDEF) {
        uintptr_t address;
        size_t symbol_size;

        /* SHN_ABS is already an absolute ELF value, not an image offset. */
        if (symbol->st_shndx == SHN_ABS) {
            *value = (uintptr_t)symbol->st_value;
            return 0;
        }

        if (symbol->st_shndx >= SHN_LORESERVE) {
            return -1;
        }
#if SIZE_MAX < UINT64_MAX
        if (symbol->st_size > (uint64_t)SIZE_MAX) {
            return -1;
        }
#endif
        symbol_size = symbol->st_size == 0u ? 1u : (size_t)symbol->st_size;
        if (kp_image_offset_to_address(symbol->st_value, symbol_size,
                                       &address) != 0) {
            return -1;
        }

        /* Defined function symbols must resolve into the RX PT_LOAD only. */
        if (type == STT_FUNC &&
            !kp_range_in_executable_segment(address, symbol_size)) {
            return -1;
        }

        *value = address;
        return 0;
    }

    if ((binding != STB_GLOBAL && binding != STB_WEAK) ||
        !kp_string_offset_valid(info->strtab, info->strsz,
                                (size_t)symbol->st_name)) {
        return -1;
    }
    name = info->strtab + symbol->st_name;
    if (name[0] == '\0') {
        return -1;
    }

    for (i = 0u; i < g_library_count; ++i) {
        uintptr_t address = 0u;
        if (kp_raw_dlsym(g_libraries[i].handle, name, &address) == 0) {
            *value = address;
            return 0;
        }
    }

    if (binding == STB_WEAK) {
        *value = 0u;
        return 0;
    }

    kp_safe_early_log("[KairoPad][SAFE-RTLD] unresolved strong import\n");
    return -1;
}

static int
kp_add_signed(uintptr_t base, Elf64_Sxword addend, uintptr_t *result)
{
    uint64_t magnitude;

    if (result == NULL) {
        return -1;
    }

    if (addend >= 0) {
        magnitude = (uint64_t)addend;
        if (magnitude > (uint64_t)(UINTPTR_MAX - base)) {
            return -1;
        }
        *result = base + (uintptr_t)magnitude;
        return 0;
    }

    magnitude = (uint64_t)(-(addend + 1)) + 1u;
    if (magnitude > (uint64_t)base) {
        return -1;
    }
    *result = base - (uintptr_t)magnitude;
    return 0;
}

static void
kp_write_u64(uintptr_t address, uint64_t value)
{
    volatile uint8_t *destination = (volatile uint8_t *)address;
    size_t i;

    for (i = 0u; i < sizeof(value); ++i) {
        destination[i] = (uint8_t)(value >> (i * 8u));
    }
}

static int
kp_apply_one_relocation(const KpDynamicInfo *info, const Elf64_Rela *rela)
{
    uint32_t type;
    size_t symbol_index;
    uintptr_t target;
    uintptr_t symbol_value = 0u;
    uintptr_t relocated_value = 0u;

    if (info == NULL || rela == NULL ||
        !kp_range_in_metadata((uintptr_t)rela, sizeof(Elf64_Rela)) ||
        rela->r_offset > (uint64_t)(g_image_end - g_image_base) ||
        sizeof(uint64_t) >
            (uint64_t)(g_image_end - g_image_base) - rela->r_offset) {
        return -1;
    }

    target = g_image_base + (uintptr_t)rela->r_offset;
    /* Relocation writes must fit wholly inside one RW PT_LOAD range. */
    if (!kp_range_in_writable_segment(target, sizeof(uint64_t))) {
        kp_safe_early_log("[KairoPad][SAFE-RTLD] relocation target outside writable LOAD segment\n");
        return -1;
    }
    type = (uint32_t)ELF64_R_TYPE(rela->r_info);
    symbol_index = (size_t)ELF64_R_SYM(rela->r_info);

    switch (type) {
    case R_X86_64_RELATIVE:
        if (symbol_index != 0u ||
            kp_add_signed(g_image_base, rela->r_addend,
                          &relocated_value) != 0 ||
            !kp_range_in_loaded_segments(relocated_value, 1u)) {
            kp_safe_early_log(
                "[KairoPad][SAFE-RTLD] RELATIVE value outside loaded segments\n");
            return -1;
        }
        break;
    case R_X86_64_GLOB_DAT:
    case R_X86_64_JMP_SLOT:
        if (kp_resolve_symbol(info, symbol_index, &symbol_value) != 0) {
            return -1;
        }
        /* The x86-64 ABI defines these as S (the addend is ignored). */
        relocated_value = symbol_value;
        break;
    case R_X86_64_64:
        if (kp_resolve_symbol(info, symbol_index, &symbol_value) != 0 ||
            kp_add_signed(symbol_value, rela->r_addend,
                          &relocated_value) != 0) {
            return -1;
        }
        break;
    default:
        kp_safe_early_log("[KairoPad][SAFE-RTLD] unsupported relocation type\n");
        return -1;
    }

    kp_write_u64(target, (uint64_t)relocated_value);
    return 0;
}

static int
kp_apply_relocations(const KpDynamicInfo *info, Elf64_Rela *relocations,
                     size_t relocation_size)
{
    size_t count;
    size_t i;

    if (relocation_size == 0u) {
        return 0;
    }
    if (relocations == NULL || relocation_size % sizeof(Elf64_Rela) != 0u ||
        !kp_range_in_metadata((uintptr_t)relocations, relocation_size)) {
        return -1;
    }

    count = relocation_size / sizeof(Elf64_Rela);
    for (i = 0u; i < count; ++i) {
        if (kp_apply_one_relocation(info, &relocations[i]) != 0) {
            return -1;
        }
    }

    return 0;
}

int
kp_safe_rtld_init(void)
{
    KpDynamicInfo *info = &g_dynamic_info;

    g_image_base = (uintptr_t)__image_start;
    g_image_end = (uintptr_t)__image_end;
    g_load_segments[0].begin = (uintptr_t)__kp_text_start;
    g_load_segments[0].end = (uintptr_t)__kp_text_end;
    g_load_segments[0].flags = KP_SAFE_SEGMENT_READ | KP_SAFE_SEGMENT_EXEC;
    g_load_segments[1].begin = (uintptr_t)__kp_meta_start;
    g_load_segments[1].end = (uintptr_t)__kp_meta_end;
    g_load_segments[1].flags = KP_SAFE_SEGMENT_READ | KP_SAFE_SEGMENT_WRITE;
    g_load_segments[2].begin = (uintptr_t)__kp_data_start;
    g_load_segments[2].end = (uintptr_t)__kp_data_end;
    g_load_segments[2].flags = KP_SAFE_SEGMENT_READ | KP_SAFE_SEGMENT_WRITE;
    g_library_count = 0u;

    if (g_image_end <= g_image_base ||
        g_load_segments[0].begin != g_image_base ||
        g_load_segments[0].end <= g_load_segments[0].begin ||
        g_load_segments[1].end <= g_load_segments[1].begin ||
        g_load_segments[2].end <= g_load_segments[2].begin ||
        g_load_segments[0].end > g_load_segments[1].begin ||
        g_load_segments[1].end > g_load_segments[2].begin ||
        g_load_segments[2].end != g_image_end) {
        kp_safe_early_log("[KairoPad][SAFE-RTLD] invalid LOAD segment boundaries\n");
        return -1;
    }

    kp_safe_early_log("[KairoPad][SAFE-RTLD] initializing restricted resolver\n");

    if (kp_collect_dynamic_info(info) != 0) {
        kp_safe_early_log("[KairoPad][SAFE-RTLD] invalid dynamic metadata/dependency\n");
        return -1;
    }

    if (kp_apply_relocations(info, info->rela, info->relasz) != 0 ||
        kp_apply_relocations(info, info->jmprel, info->pltrelsz) != 0) {
        kp_safe_early_log("[KairoPad][SAFE-RTLD] relocation failed\n");
        return -1;
    }

    kp_safe_early_log("[KairoPad][SAFE-RTLD] imports and relocations ready\n");
    return 0;
}
