/**
 * @file api.h
 * @brief Star-HV Ring-3 / Ring-0 Hypercall C11 & C++17 Single-Header SDK
 *
 * Strictly matches `crates/hypercall` ABI version 19 (`VERSION = 19`).
 * Zero external dependencies: works on Windows (MSVC / clang-cl / clang / MinGW)
 * and Linux (GCC / Clang) on x86-64.
 *
 * Optional compile-time overrides (define before including `api.h`):
 *   - `#define STAR_HV_SELECTOR 0x53544152u`
 *       Override if the hypervisor was built with `STAR_HYPERCALL_SELECTOR`.
 *   - `#define STAR_HV_USE_EXTERNAL_ASM`
 *       Use `star_vmmcall_asm` from `sdk/star_vmmcall.asm` on MSVC
 *       (recommended when Control Flow Guard `/guard:cf` or CET is enabled).
 */
#ifndef STAR_HV_API_H
#define STAR_HV_API_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if !defined(__x86_64__) && !defined(_M_X64) && !defined(_M_AMD64)
  #error "Star-HV api.h requires an x86-64 (AMD64) target."
#endif

#if defined(_MSC_VER) && defined(_WIN32)
  #include <excpt.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------- */
/*  Toolchain Portability Macros                                              */
/* -------------------------------------------------------------------------- */

#if defined(__cplusplus)
  #define STAR_ALIGN8 alignas(8)
  #define STAR_ALIGNOF(T) alignof(T)
  #define STAR_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
  #define STAR_INLINE static inline
#elif defined(_MSC_VER) && !defined(__clang__)
  #if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
    #define STAR_ALIGN8 _Alignas(8)
    #define STAR_ALIGNOF(T) _Alignof(T)
    #define STAR_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
  #else
    #define STAR_ALIGN8 __declspec(align(8))
    #define STAR_ALIGNOF(T) __alignof(T)
    #define STAR_STATIC_ASSERT(cond, msg) typedef char star_abi_check_t[(cond) ? 1 : -1]
  #endif
  #define STAR_INLINE static __inline
#else
  #define STAR_ALIGN8 _Alignas(8)
  #define STAR_ALIGNOF(T) _Alignof(T)
  #define STAR_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
  #define STAR_INLINE static inline
#endif

/* -------------------------------------------------------------------------- */
/*  ABI Selector, Version & Register Word Encoding                            */
/* -------------------------------------------------------------------------- */

/**
 * Top 32-bit hypercall selector (`STAR_HYPERCALL_SELECTOR` env at HV build).
 * Default: ASCII `"STAR"` = 0x53544152 (big-endian word placed in RAX[63:32]).
 */
#ifndef STAR_HV_SELECTOR
  #define STAR_HV_SELECTOR 0x53544152u
#endif

/** Helper macro to build a 4-character selector integer, e.g. `'X','9','K','2'`. */
#define STAR_HV_SELECTOR_4CC(a, b, c, d) \
    ((((uint32_t)(uint8_t)(a)) << 24) | \
     (((uint32_t)(uint8_t)(b)) << 16) | \
     (((uint32_t)(uint8_t)(c)) << 8)  | \
     ((uint32_t)(uint8_t)(d)))

#define STAR_HV_ABI_VERSION 19u
#define STAR_HV_ALIGNMENT   8u
#define STAR_HV_UNKNOWN_U32 0xFFFFFFFFu

/** Encodes the 64-bit `RAX` command word: `(SELECTOR << 32) | (VERSION << 16) | code`. */
#define STAR_CMD_WORD(code) \
    ((((uint64_t)(uint32_t)(STAR_HV_SELECTOR)) << 32) | \
     (((uint64_t)(uint16_t)(STAR_HV_ABI_VERSION)) << 16) | \
     ((uint64_t)(uint16_t)(code)))

/* -------------------------------------------------------------------------- */
/*  Commands & Statuses                                                       */
/* -------------------------------------------------------------------------- */

enum {
    STAR_CMD_APIC_DUMP         = 1,
    STAR_CMD_NESTED_DUMP       = 2,
    STAR_CMD_MACHINE_DUMP      = 3,
    STAR_CMD_VTPM_DUMP         = 4,
    STAR_CMD_XHCI_ENUMERATE    = 5,
    STAR_CMD_XHCI_INJECT       = 6,
    STAR_CMD_XHCI_DUMP         = 7,
    STAR_CMD_NTOS_INITIALIZE   = 8,
    STAR_CMD_NTOS_DUMP         = 9,
    STAR_CMD_READ_GPA          = 10,
    STAR_CMD_WRITE_GPA         = 11,
    STAR_CMD_READ_GVA          = 12,
    STAR_CMD_WRITE_GVA         = 13,
    STAR_CMD_TRANSLATE_GVA     = 14,
    STAR_CMD_NTOS_TRACK        = 15,
    STAR_CMD_NTOS_UNTRACK      = 16,
    STAR_CMD_STOP              = 17,
    STAR_CMD_HANG              = 18, /**< Available only when built without `no-crash`. */
    STAR_CMD_NTOS_FIND_PROCESS = 19,
    STAR_CMD_READ_GVA_BATCH      = 20,
    STAR_CMD_READ_GVA_CHAIN      = 21,
    STAR_CMD_WALK_GVA            = 22,
    STAR_CMD_NTOS_LIST_PROCESSES = 23
};

enum {
    STAR_STATUS_OK              = 0,
    STAR_STATUS_VERSION         = 1,
    STAR_STATUS_UNKNOWN_COMMAND = 2,
    STAR_STATUS_MISALIGNED      = 3,
    STAR_STATUS_TOO_SMALL       = 4,
    STAR_STATUS_UNREACHABLE     = 5,
    STAR_STATUS_UNWRITABLE      = 6,
    STAR_STATUS_FAULTED         = 7,
    STAR_STATUS_BAD_ARGUMENT    = 8,
    STAR_STATUS_DENIED          = 9,
    STAR_STATUS_NOT_READY       = 10,
    STAR_STATUS_COUNT           = 11
};

STAR_INLINE bool star_status_ok(uint64_t status) {
    return status == STAR_STATUS_OK;
}

STAR_INLINE bool star_status_is_known(uint64_t status) {
    return status < STAR_STATUS_COUNT;
}

STAR_INLINE const char *star_status_name(uint64_t status) {
    switch (status) {
        case STAR_STATUS_OK:              return "ok";
        case STAR_STATUS_VERSION:         return "version mismatch";
        case STAR_STATUS_UNKNOWN_COMMAND: return "unknown command";
        case STAR_STATUS_MISALIGNED:      return "misaligned buffer or input";
        case STAR_STATUS_TOO_SMALL:       return "buffer or input too small";
        case STAR_STATUS_UNREACHABLE:     return "target address unreachable";
        case STAR_STATUS_UNWRITABLE:      return "destination unwritable";
        case STAR_STATUS_FAULTED:         return "caller buffer faulted / uncommitted";
        case STAR_STATUS_BAD_ARGUMENT:    return "bad argument";
        case STAR_STATUS_DENIED:          return "denied by build policy";
        case STAR_STATUS_NOT_READY:       return "subsystem not ready";
        default:                          return "unknown/foreign hypervisor response";
    }
}

/* -------------------------------------------------------------------------- */
/*  Common Dump Header & Magic Constants                                      */
/* -------------------------------------------------------------------------- */

#define STAR_MAGIC_APIC_DUMP     0x4349504152415453ULL /* "STARAPIC" */
#define STAR_MAGIC_NESTED_DUMP   0x5453454E52415453ULL /* "STARNEST" */
#define STAR_MAGIC_MACHINE_DUMP  0x4843414D52415453ULL /* "STARMACH" */
#define STAR_MAGIC_VTPM_DUMP     0x4D50545652415453ULL /* "STARVTPM" */
#define STAR_MAGIC_XHCI_LIST     0x54534C5852415453ULL /* "STARXLST" */
#define STAR_MAGIC_XHCI_INJECT   0x5345525852415453ULL /* "STARXRES" */
#define STAR_MAGIC_XHCI_DUMP     0x504D445852415453ULL /* "STARXDMP" */
#define STAR_MAGIC_NTOS_TRACKING 0x544F544E52415453ULL /* "STARNTOT" */
#define STAR_MAGIC_NTOS_DUMP     0x534F544E52415453ULL /* "STARNTOS" */
#define STAR_MAGIC_NTOS_FOUND    0x464F544E52415453ULL /* "STARNTOF" */
#define STAR_MAGIC_NTOS_LIST     0x4C4F544E52415453ULL /* "STARNTOL" */
#define STAR_MAGIC_GVA_WALK      0x4B4C415752415453ULL /* "STARWALK" */

typedef struct StarDumpHeader {
    STAR_ALIGN8 uint64_t magic;
    uint64_t present;
    uint32_t version;
    uint32_t bytes;
    uint32_t cpu_index;
    uint32_t apic_id;
    uint32_t cpl;
    uint32_t processors;
} StarDumpHeader;

STAR_STATIC_ASSERT(sizeof(StarDumpHeader) == 40, "StarDumpHeader must be 40 bytes");

/** Returns 0 if valid, or -1 (magic mismatch), -2 (version), -3 (size). */
STAR_INLINE int star_validate_header(const StarDumpHeader *hdr,
                                     uint64_t expected_magic,
                                     uint32_t expected_bytes) {
    if (!hdr) return -1;
    if (hdr->magic != expected_magic) return -1;
    if (hdr->version != STAR_HV_ABI_VERSION) return -2;
    if (hdr->bytes != expected_bytes) return -3;
    return 0;
}

/* -------------------------------------------------------------------------- */
/*  Memory Subsystem Types                                                    */
/* -------------------------------------------------------------------------- */

#define STAR_MAX_TRANSFER     (1ULL << 20) /* 1 MiB per single call */
#define STAR_MAX_BATCH_ITEMS  512u
#define STAR_MAX_BATCH_BYTES  (4ULL << 20) /* 4 MiB aggregate per batch */
#define STAR_MAX_CHAIN_DEPTH  16u
#define STAR_MAX_WALK_LEVELS  5u
#define STAR_CHAIN_POINTER_32 (1u << 0)

/** Optional R8[63:8] flags OR'd with `STAR_SPACE_*` on linear memory commands. */
#define STAR_MEM_FLAG_STRICT_PRESENT (1ULL << 8)

enum {
    STAR_SPACE_OWN   = 0,
    STAR_SPACE_GUEST = 1,
    STAR_SPACE_HOST  = 2
};

enum {
    STAR_MEM_PRESENT_WALK = (1ULL << 0)
};

enum {
    STAR_WALK_FLAG_PROTOTYPE_READ = (1u << 0),
    STAR_WALK_FLAG_FIVE_LEVEL     = (1u << 1),
    STAR_WALK_FLAG_STRICT_PRESENT = (1u << 2)
};

enum {
    STAR_WALK_REASON_NONE                   = 0,
    STAR_WALK_REASON_ZERO_ENTRY             = 1,
    STAR_WALK_REASON_NON_CANONICAL          = 2,
    STAR_WALK_REASON_TRANSITION             = 3,
    STAR_WALK_REASON_VAD_PROTOTYPE          = 4,
    STAR_WALK_REASON_PROTOTYPE_NOT_RESIDENT = 5,
    STAR_WALK_REASON_SOFTWARE_PTE           = 6,
    STAR_WALK_REASON_NON_RAM                = 7,
    STAR_WALK_REASON_NESTED_REFUSED         = 8,
    STAR_WALK_REASON_UNDESCRIBED            = 9,
    STAR_WALK_REASON_UNWRITABLE             = 10
};

enum {
    STAR_WALK_LEVEL_PHYSICAL = 0,
    STAR_WALK_LEVEL_PT       = 1,
    STAR_WALK_LEVEL_PD       = 2,
    STAR_WALK_LEVEL_PDPT     = 3,
    STAR_WALK_LEVEL_PML4     = 4,
    STAR_WALK_LEVEL_PML5     = 5
};

enum {
    STAR_MAPPING_KIND_PRESENT    = 0,
    STAR_MAPPING_KIND_TRANSITION = 1,
    STAR_MAPPING_KIND_PROTOTYPE  = 2,
    STAR_MAPPING_KIND_UNPAGED    = 3
};

STAR_INLINE uint8_t star_diag_reason(uint64_t diag) {
    return (uint8_t)(diag & 0xFFu);
}

STAR_INLINE uint8_t star_diag_level(uint64_t diag) {
    return (uint8_t)((diag >> 8) & 0xFu);
}

STAR_INLINE uint8_t star_diag_mapping_kind(uint64_t diag) {
    return (uint8_t)((diag >> 12) & 0xFu);
}

STAR_INLINE uint64_t star_diag_skip_stride(uint64_t diag) {
    uint8_t reason = star_diag_reason(diag);
    uint8_t level  = star_diag_level(diag);
    if (reason == STAR_WALK_REASON_NONE || reason == STAR_WALK_REASON_NON_CANONICAL) {
        return 0x1000ULL;
    }
    switch (level) {
        case STAR_WALK_LEVEL_PD:   return 1ULL << 21;
        case STAR_WALK_LEVEL_PDPT: return 1ULL << 30;
        case STAR_WALK_LEVEL_PML4: return 1ULL << 39;
        case STAR_WALK_LEVEL_PML5: return 1ULL << 48;
        default:                   return 0x1000ULL;
    }
}

STAR_INLINE uint64_t star_diag_bytes_to_next(uint64_t diag, uint64_t addr) {
    uint64_t stride = star_diag_skip_stride(diag);
    uint64_t rem = stride - (addr & (stride - 1ULL));
    return rem ? rem : 0x1000ULL;
}

STAR_INLINE const char *star_walk_reason_name(uint8_t reason) {
    switch (reason) {
        case STAR_WALK_REASON_NONE:                   return "none";
        case STAR_WALK_REASON_ZERO_ENTRY:             return "unmapped (zero entry)";
        case STAR_WALK_REASON_NON_CANONICAL:          return "non-canonical address";
        case STAR_WALK_REASON_TRANSITION:             return "Windows transition PTE (strict mode or invalid PFN)";
        case STAR_WALK_REASON_VAD_PROTOTYPE:          return "Windows VAD prototype PTE (MI_PTE_LOOKUP_NEEDED)";
        case STAR_WALK_REASON_PROTOTYPE_NOT_RESIDENT: return "Windows inline prototype PTE not resident";
        case STAR_WALK_REASON_SOFTWARE_PTE:           return "non-present software PTE (pagefile/demand-zero/guard)";
        case STAR_WALK_REASON_NON_RAM:                return "non-RAM / out-of-range physical address";
        case STAR_WALK_REASON_NESTED_REFUSED:         return "nested page tables refused access";
        case STAR_WALK_REASON_UNDESCRIBED:            return "guest physical address undescribed in NPT";
        case STAR_WALK_REASON_UNWRITABLE:             return "destination unwritable";
        default:                                      return "unknown walk reason";
    }
}

STAR_INLINE const char *star_walk_level_name(uint8_t level) {
    switch (level) {
        case STAR_WALK_LEVEL_PHYSICAL: return "PHYS";
        case STAR_WALK_LEVEL_PT:       return "PT";
        case STAR_WALK_LEVEL_PD:       return "PD";
        case STAR_WALK_LEVEL_PDPT:     return "PDPT";
        case STAR_WALK_LEVEL_PML4:     return "PML4";
        case STAR_WALK_LEVEL_PML5:     return "PML5";
        default:                       return "UNKNOWN";
    }
}

STAR_INLINE const char *star_mapping_kind_name(uint8_t kind) {
    switch (kind) {
        case STAR_MAPPING_KIND_PRESENT:    return "present";
        case STAR_MAPPING_KIND_TRANSITION: return "transition";
        case STAR_MAPPING_KIND_PROTOTYPE:  return "prototype";
        case STAR_MAPPING_KIND_UNPAGED:    return "unpaged";
        default:                           return "unknown";
    }
}

typedef struct StarGvaWalkQuery {
    STAR_ALIGN8 uint64_t address;
    uint64_t root;            /**< Guest CR3 root (0 = caller's CR3). */
    uint64_t space_and_flags; /**< `STAR_SPACE_* | STAR_MEM_FLAG_*`. */
} StarGvaWalkQuery;

typedef struct StarGvaWalkLevel {
    STAR_ALIGN8 uint64_t entry_gpa;
    uint64_t entry;
    uint32_t level;
    uint32_t index;
} StarGvaWalkLevel;

typedef struct StarGvaWalk {
    StarDumpHeader   header;
    uint64_t         address;
    uint64_t         root;
    uint64_t         gpa;
    uint64_t         span;
    uint64_t         leaf_size;
    uint64_t         diag;
    uint64_t         raw_entry;
    uint64_t         prototype_va;
    uint64_t         prototype_entry;
    uint32_t         resolved;
    uint32_t         depth;
    uint32_t         flags;
    uint32_t         mapping_kind;
    StarGvaWalkLevel levels[STAR_MAX_WALK_LEVELS];
} StarGvaWalk;

STAR_STATIC_ASSERT(sizeof(StarGvaWalkQuery) == 24, "StarGvaWalkQuery must be 24 bytes");
STAR_STATIC_ASSERT(sizeof(StarGvaWalkLevel) == 24, "StarGvaWalkLevel must be 24 bytes");
STAR_STATIC_ASSERT(sizeof(StarGvaWalk) == 248, "StarGvaWalk must be 248 bytes");

typedef struct StarBatchReadItem {
    STAR_ALIGN8 uint64_t address;
    uint64_t buffer;
    uint32_t length;
    uint32_t diag;   /**< Input: 0; Output: low 32 bits of WalkDiag on failure/truncation. */
    uint32_t bytes;  /**< Output: bytes copied for this entry. */
    uint32_t status; /**< Output: per-entry StarStatus word. */
} StarBatchReadItem;

STAR_STATIC_ASSERT(sizeof(StarBatchReadItem) == 32, "StarBatchReadItem must be 32 bytes");
STAR_STATIC_ASSERT(offsetof(StarBatchReadItem, diag) == 20, "BatchReadItem.diag offset mismatch");
STAR_STATIC_ASSERT(offsetof(StarBatchReadItem, bytes) == 24, "BatchReadItem.bytes offset mismatch");
STAR_STATIC_ASSERT(offsetof(StarBatchReadItem, status) == 28, "BatchReadItem.status offset mismatch");

typedef struct StarChainReadSpec {
    STAR_ALIGN8 uint64_t base;
    uint32_t depth;
    uint32_t flags; /**< 0 for 64-bit pointers, STAR_CHAIN_POINTER_32 for 32-bit/WOW64. */
    int64_t  offsets[STAR_MAX_CHAIN_DEPTH];
} StarChainReadSpec;

STAR_STATIC_ASSERT(sizeof(StarChainReadSpec) == 16 + STAR_MAX_CHAIN_DEPTH * 8,
                   "StarChainReadSpec size mismatch");
STAR_STATIC_ASSERT(offsetof(StarChainReadSpec, depth) == 8, "ChainReadSpec.depth offset mismatch");
STAR_STATIC_ASSERT(offsetof(StarChainReadSpec, flags) == 12, "ChainReadSpec.flags offset mismatch");
STAR_STATIC_ASSERT(offsetof(StarChainReadSpec, offsets) == 16, "ChainReadSpec.offsets offset mismatch");

typedef struct StarMemoryReply {
    uint64_t status;
    uint64_t bytes_or_pa;
    uint64_t extent_or_addr;
} StarMemoryReply;

/* -------------------------------------------------------------------------- */
/*  xHCI / USB Mouse Injection Types                                          */
/* -------------------------------------------------------------------------- */

#define STAR_XHCI_MAX_EVENTS          512u
#define STAR_XHCI_MAX_TARGETS         16u
#define STAR_XHCI_AXES                5u
#define STAR_XHCI_INJECT_STATUSES     7u
#define STAR_XHCI_MAX_CONTROLLERS     8u
#define STAR_XHCI_MAX_DEVICES         32u
#define STAR_XHCI_MAX_INTERFACES      64u
#define STAR_XHCI_MAX_ENDPOINTS       128u
#define STAR_XHCI_CONTROLLER_COUNTERS 17u
#define STAR_XHCI_REASON_BYTES        64u
#define STAR_XHCI_PRODUCT_BYTES       384u
#define STAR_XHCI_JOURNAL_ENTRIES     48u
#define STAR_XHCI_UNKNOWN_STATE       0xFFFFFFFFu

enum {
    STAR_XHCI_PRESENT_LAYER = (1ULL << 0)
};

enum {
    STAR_XHCI_LIST_TRUNCATED = (1u << 0)
};

enum {
    STAR_USB_DEV_DESCRIBED  = (1u << 0),
    STAR_USB_DEV_CONFIGURED = (1u << 1)
};

enum {
    STAR_MOUSE_FLAG_ATTACHED        = (1u << 0),
    STAR_MOUSE_FLAG_REPORT_PROTOCOL = (1u << 1),
    STAR_MOUSE_FLAG_REPORT_ID       = (1u << 2),
    STAR_MOUSE_FLAG_INJECTABLE      = (1u << 3)
};

enum {
    STAR_EVENT_FLAG_ALL_TARGETS = (1u << 0),
    STAR_EVENT_FLAG_RELEASE_ALL = (1u << 1),
    STAR_EVENT_FLAG_RAW_COUNTS  = (1u << 2)
};

#define STAR_MOUSE_BTN(n)    (1u << ((n) - 1u))
#define STAR_MOUSE_BTN_LEFT   STAR_MOUSE_BTN(1u)
#define STAR_MOUSE_BTN_RIGHT  STAR_MOUSE_BTN(2u)
#define STAR_MOUSE_BTN_MIDDLE STAR_MOUSE_BTN(3u)
#define STAR_MOUSE_BTN_X1     STAR_MOUSE_BTN(4u)
#define STAR_MOUSE_BTN_X2     STAR_MOUSE_BTN(5u)

enum {
    STAR_INJECT_QUEUED           = 0,
    STAR_INJECT_STALE_GENERATION = 1,
    STAR_INJECT_UNKNOWN_TARGET   = 2,
    STAR_INJECT_QUEUE_FULL       = 3,
    STAR_INJECT_NOT_ATTACHED     = 4,
    STAR_INJECT_NOT_INJECTABLE   = 5,
    STAR_INJECT_BAD_EVENT        = 6
};

enum {
    STAR_XHCI_PHASE_ATTACHED     = 0,
    STAR_XHCI_PHASE_CONFIGURING  = 1,
    STAR_XHCI_PHASE_RUNNING      = 2,
    STAR_XHCI_PHASE_HALTING      = 3,
    STAR_XHCI_PHASE_HALTED       = 4,
    STAR_XHCI_PHASE_RESETTING    = 5,
    STAR_XHCI_PHASE_FAIL_STOPPED = 6,
    STAR_XHCI_PHASE_LEGACY       = 7
};

enum {
    STAR_XHCI_SIG_PIN  = 0,
    STAR_XHCI_SIG_MSI  = 1,
    STAR_XHCI_SIG_MSIX = 2
};

enum {
    STAR_HID_PROTO_UNSET  = 0,
    STAR_HID_PROTO_BOOT   = 1,
    STAR_HID_PROTO_REPORT = 2
};

enum {
    STAR_EP_HANDLING_GUEST    = 0,
    STAR_EP_HANDLING_TAKING   = 1,
    STAR_EP_HANDLING_REFUSED  = 2,
    STAR_EP_HANDLING_EMULATED = 3
};

enum {
    STAR_JOURNAL_WRITE     = 1,
    STAR_JOURNAL_COMMAND   = 2,
    STAR_JOURNAL_EVENT     = 3,
    STAR_JOURNAL_ARRIVAL   = 4,
    STAR_JOURNAL_MESSAGE   = 5,
    STAR_JOURNAL_CONFIG    = 6,
    STAR_JOURNAL_FAIL_STOP = 7,
    STAR_JOURNAL_RESET     = 8
};

enum {
    STAR_XHCI_TAKEOVER_TAKEN = 0,
    STAR_XHCI_TAKEOVER_LEFT  = 1
};

enum {
    STAR_XHCI_STAGE_REGISTERS = 0,
    STAR_XHCI_STAGE_SIZE      = 1,
    STAR_XHCI_STAGE_MAP       = 2,
    STAR_XHCI_STAGE_ARENA     = 3,
    STAR_XHCI_STAGE_HALT      = 4,
    STAR_XHCI_STAGE_INTERPOSE = 5
};

enum {
    STAR_AXIS_X     = 0,
    STAR_AXIS_Y     = 1,
    STAR_AXIS_Z     = 2,
    STAR_AXIS_WHEEL = 3,
    STAR_AXIS_PAN   = 4
};

typedef struct StarAxisExtent {
    int32_t min;
    int32_t max;
} StarAxisExtent;

typedef struct StarFraction {
    int64_t numerator;
    int64_t denominator;
} StarFraction;

typedef struct StarControllerRecord {
    uint32_t number;
    uint32_t function; /**< segment[31:16] | bus[15:8] | dev[7:3] | fn[2:0] */
    uint32_t vendor;
    uint32_t device;
    uint32_t phase;
    uint32_t signalling;
    uint32_t ports;
    uint32_t slots;
    uint32_t slots_in_use;
    uint32_t interrupters;
    uint32_t shadowed;
    uint32_t emulated;
} StarControllerRecord;

typedef struct StarDeviceRecord {
    uint32_t controller;
    uint32_t slot;
    uint32_t port;
    uint32_t speed;
    uint32_t vendor;
    uint32_t product;
    uint32_t class_code; /**< class[23:16] | subclass[15:8] | protocol[7:0] */
    uint32_t configuration;
    uint32_t interfaces;
    uint32_t flags;
    uint32_t product_index;
    uint32_t serial_index;
    uint32_t product_name_length;
    uint8_t  product_name[STAR_XHCI_PRODUCT_BYTES];
} StarDeviceRecord;

typedef struct StarInterfaceRecord {
    uint32_t controller;
    uint32_t slot;
    uint32_t number;
    uint32_t alternate;
    uint32_t class_code;
    uint32_t protocol;
    uint32_t endpoints;
    uint32_t reserved;
} StarInterfaceRecord;

typedef struct StarEndpointRecord {
    uint32_t controller;
    uint32_t slot;
    uint32_t interface_number;
    uint32_t address;
    uint32_t dci;
    uint32_t kind; /**< 0 control, 1 isoch, 2 bulk, 3 interrupt */
    uint32_t interval;
    uint32_t max_packet;
    uint32_t state;
    uint32_t handling;
} StarEndpointRecord;

typedef struct StarMouseRecord {
    uint32_t       place;
    uint32_t       generation;
    uint32_t       controller;
    uint32_t       slot;
    uint32_t       interface_number;
    uint32_t       flags;
    uint32_t       report_id;
    uint32_t       buttons;
    uint32_t       axes_present;
    uint32_t       reserved;
    StarAxisExtent axes[STAR_XHCI_AXES];
    StarFraction   multipliers[2]; /**< [0]=vertical wheel, [1]=horizontal pan */
} StarMouseRecord;

/** Large structure (~22.8 KiB): allocate on heap or static storage, not small stacks. */
typedef struct StarXhciList {
    StarDumpHeader       header;
    uint32_t             count;
    uint32_t             controller_count;
    uint32_t             device_count;
    uint32_t             interface_count;
    uint32_t             endpoint_count;
    uint32_t             flags;
    StarControllerRecord controllers[STAR_XHCI_MAX_CONTROLLERS];
    StarDeviceRecord     devices[STAR_XHCI_MAX_DEVICES];
    StarInterfaceRecord  interfaces[STAR_XHCI_MAX_INTERFACES];
    StarEndpointRecord   endpoints[STAR_XHCI_MAX_ENDPOINTS];
    StarMouseRecord      mice[STAR_XHCI_MAX_TARGETS];
} StarXhciList;

typedef struct StarInjectEvent {
    uint32_t place;
    uint32_t generation; /**< 0 targets whichever mouse currently holds `place`. */
    int32_t  dx;
    int32_t  dy;
    int32_t  wheel;
    int32_t  hwheel;
    uint32_t buttons_set;
    uint32_t buttons_clear;
    uint32_t flags;
    uint32_t reserved; /**< Must be 0. */
} StarInjectEvent;

/** Full batch block (~20 KiB): pass `(8 + count * sizeof(StarInjectEvent))` bytes to hypercall. */
typedef struct StarInjectBlock {
    STAR_ALIGN8 uint32_t count;
    uint32_t             flags; /**< Must be 0. */
    StarInjectEvent      events[STAR_XHCI_MAX_EVENTS];
} StarInjectBlock;

/** Compact 2-event wire-compatible block (88 bytes) safe for stack allocation. */
typedef struct StarInjectBlockSmall {
    STAR_ALIGN8 uint32_t count;
    uint32_t             flags;
    StarInjectEvent      events[2];
} StarInjectBlockSmall;

typedef struct StarInjectResult {
    StarDumpHeader header;
    uint32_t       count;
    uint32_t       queued;
    uint8_t        statuses[STAR_XHCI_MAX_EVENTS];
} StarInjectResult;

typedef struct StarJournalEntry {
    STAR_ALIGN8 uint64_t at;
    uint32_t kind;
    uint32_t a;
    uint64_t value;
} StarJournalEntry;

typedef struct StarControllerDump {
    uint32_t         function;
    uint32_t         vendor;
    uint32_t         device;
    uint32_t         number;
    uint32_t         takeover;
    uint32_t         stage;
    uint32_t         phase;
    uint32_t         journal_count;
    uint64_t         counters[STAR_XHCI_CONTROLLER_COUNTERS];
    StarJournalEntry journal[STAR_XHCI_JOURNAL_ENTRIES];
    uint8_t          reason[STAR_XHCI_REASON_BYTES];
} StarControllerDump;

typedef struct StarXhciDump {
    StarDumpHeader     header;
    uint32_t           capacity;
    uint32_t           mice;
    uint32_t           attached;
    uint32_t           injectable;
    uint64_t           injected[STAR_XHCI_INJECT_STATUSES];
    uint32_t           found;
    uint32_t           reserved;
    StarControllerDump controllers[STAR_XHCI_MAX_CONTROLLERS];
} StarXhciDump;

STAR_STATIC_ASSERT(sizeof(StarAxisExtent) == 8, "StarAxisExtent must be 8 bytes");
STAR_STATIC_ASSERT(sizeof(StarFraction) == 16, "StarFraction must be 16 bytes");
STAR_STATIC_ASSERT(sizeof(StarMouseRecord) == 112, "StarMouseRecord must be 112 bytes");
STAR_STATIC_ASSERT(sizeof(StarControllerRecord) == 48, "StarControllerRecord must be 48 bytes");
STAR_STATIC_ASSERT(sizeof(StarDeviceRecord) == 436, "StarDeviceRecord must be 436 bytes");
STAR_STATIC_ASSERT(sizeof(StarInterfaceRecord) == 32, "StarInterfaceRecord must be 32 bytes");
STAR_STATIC_ASSERT(sizeof(StarEndpointRecord) == 40, "StarEndpointRecord must be 40 bytes");
STAR_STATIC_ASSERT(sizeof(StarJournalEntry) == 24, "StarJournalEntry must be 24 bytes");
STAR_STATIC_ASSERT(sizeof(StarControllerDump) == 1384, "StarControllerDump must be 1384 bytes");
STAR_STATIC_ASSERT(sizeof(StarInjectEvent) == 40, "StarInjectEvent must be 40 bytes");
STAR_STATIC_ASSERT(sizeof(StarInjectBlock) == 8 + 512 * 40, "StarInjectBlock size mismatch");
STAR_STATIC_ASSERT(offsetof(StarInjectBlock, events) == 8, "InjectBlock.events offset mismatch");
STAR_STATIC_ASSERT(offsetof(StarInjectBlockSmall, events) == 8, "InjectBlockSmall.events offset mismatch");
STAR_STATIC_ASSERT(sizeof(StarInjectResult) == 48 + 512, "StarInjectResult size mismatch");
STAR_STATIC_ASSERT(sizeof(StarXhciList) == 64 + 8 * 48 + 32 * 436 + 64 * 32 + 128 * 40 + 16 * 112,
                   "StarXhciList size mismatch");
STAR_STATIC_ASSERT(sizeof(StarXhciDump) == 56 + 7 * 8 + 8 + 8 * 1384,
                   "StarXhciDump size mismatch");

STAR_INLINE const char *star_inject_status_name(uint8_t status) {
    switch (status) {
        case STAR_INJECT_QUEUED:           return "queued";
        case STAR_INJECT_STALE_GENERATION: return "stale generation (device replugged)";
        case STAR_INJECT_UNKNOWN_TARGET:   return "unknown mouse target place";
        case STAR_INJECT_QUEUE_FULL:       return "button queue full (motion still queued)";
        case STAR_INJECT_NOT_ATTACHED:     return "endpoint not attached";
        case STAR_INJECT_NOT_INJECTABLE:   return "no report in active HID protocol";
        case STAR_INJECT_BAD_EVENT:        return "bad event flags or reserved non-zero";
        default:                           return "unknown inject status";
    }
}

/* -------------------------------------------------------------------------- */
/*  NTOS Kernel / Process Lookup Types                                        */
/* -------------------------------------------------------------------------- */

#define STAR_NTOS_OFFSET_LIMIT   0x10000u
#define STAR_NTOS_ADDRESS_SPACES 4u
#define STAR_NTOS_MAX_PROCESSES  512u
#define STAR_NTOS_NAME_BYTES     64u
#define STAR_NTOS_SOURCES        4u
#define STAR_NTOS_OUTCOMES       7u

enum {
    STAR_NTOS_PRESENT_STATE     = (1ULL << 0),
    STAR_NTOS_PRESENT_PROCESSES = (1ULL << 1),
    STAR_NTOS_PRESENT_FOUND     = (1ULL << 2),
    STAR_NTOS_PRESENT_LIST      = (1ULL << 3)
};

enum {
    STAR_NTOS_INFO_FULL_NAME        = (1u << 0),
    STAR_NTOS_INFO_IMAGE_SIZE_VALID = (1u << 1),
    STAR_NTOS_INFO_TRACKING_ACTIVE  = (1u << 2),
    STAR_NTOS_INFO_EXITING          = (1u << 3)
};

enum {
    STAR_NTOS_LIST_TRUNCATED       = (1u << 0),
    STAR_NTOS_LIST_TRACKING_ACTIVE = (1u << 1)
};

enum {
    STAR_NTOS_QUERY_SKIP_LIST    = (1u << 0),
    STAR_NTOS_QUERY_SKIP_CID     = (1u << 1),
    STAR_NTOS_QUERY_SKIP_CPUS    = (1u << 2),
    STAR_NTOS_QUERY_SKIP_TRACKED = (1u << 3)
};

enum {
    STAR_NTOS_MATCH_NOT_FOUND            = 0,
    STAR_NTOS_MATCH_ACTIVE_PROCESS_LINKS = 1,
    STAR_NTOS_MATCH_CID_TABLE            = 2,
    STAR_NTOS_MATCH_PROCESSOR_THREAD     = 3,
    STAR_NTOS_MATCH_TRACKED_TABLE        = 4,
    STAR_NTOS_MATCH_TRUNCATED            = 5
};

enum {
    STAR_NTOS_LEVEL_NONE  = 0,
    STAR_NTOS_LEVEL_GUEST = 1,
    STAR_NTOS_LEVEL_INNER = 2
};

enum {
    STAR_NTOS_SRC_INTERCEPT = 0,
    STAR_NTOS_SRC_REFLECTED = 1,
    STAR_NTOS_SRC_HYPERCALL = 2,
    STAR_NTOS_SRC_ENTRY     = 3
};

enum {
    STAR_NTOS_OUT_ADDED       = 0,
    STAR_NTOS_OUT_CHANGED     = 1,
    STAR_NTOS_OUT_UNCHANGED   = 2,
    STAR_NTOS_OUT_UNREACHABLE = 3,
    STAR_NTOS_OUT_MISMATCH    = 4,
    STAR_NTOS_OUT_MALFORMED   = 5,
    STAR_NTOS_OUT_INVALID     = 6
};

typedef struct StarNtosLayout {
    STAR_ALIGN8 uint32_t flags; /**< Must be 0. */
    uint32_t kpcr_prcb;
    uint32_t kprcb_current_thread;
    uint32_t kthread_process;
    uint32_t eprocess_unique_process_id;
    uint32_t eprocess_section_base_address;
} StarNtosLayout;

typedef struct StarNtosTracking {
    StarDumpHeader header;
    uint64_t       level;
} StarNtosTracking;

typedef struct StarNtosProcessQuery {
    STAR_ALIGN8 uint32_t flags; /**< Bitmask of STAR_NTOS_QUERY_SKIP_*. */
    uint32_t name_len;          /**< ASCII byte count in `name`, 0 when querying by `pid`. */
    uint64_t pid;               /**< Target PID, 0 when querying by `name`. */
    uint8_t  name[STAR_NTOS_NAME_BYTES];
} StarNtosProcessQuery;

typedef struct StarNtosFoundProcess {
    StarDumpHeader header;
    uint32_t       found;  /**< 1 if resolved, 0 otherwise. */
    uint32_t       source; /**< STAR_NTOS_MATCH_*. */
    uint64_t       pid;
    uint64_t       cr3;    /**< `_KPROCESS.DirectoryTableBase & ADDRESS` (or observed_cr3[0]). */
    uint64_t       observed_cr3[STAR_NTOS_ADDRESS_SPACES];
    uint64_t       base_address;
    uint64_t       object; /**< Kernel `_EPROCESS` linear address. */
    uint64_t       kernel_base;
    StarNtosLayout layout;
    uint32_t       image_size; /**< PE SizeOfImage (valid when STAR_NTOS_INFO_IMAGE_SIZE_VALID). */
    uint32_t       info_flags; /**< Bitmask of STAR_NTOS_INFO_*. */
    uint8_t        image_file_name[STAR_NTOS_NAME_BYTES];
} StarNtosFoundProcess;

typedef struct StarNtosProcessEntry {
    STAR_ALIGN8 uint64_t pid;
    uint64_t cr3;
    uint64_t observed_cr3[STAR_NTOS_ADDRESS_SPACES];
    uint64_t base_address;
    uint64_t object;
    uint32_t image_size;
    uint32_t flags; /**< Bitmask of STAR_NTOS_INFO_*. */
    uint8_t  image_file_name[STAR_NTOS_NAME_BYTES];
} StarNtosProcessEntry;

/** Large structure (~68 KiB): allocate on heap or static storage. */
typedef struct StarNtosProcessList {
    StarDumpHeader       header;
    uint64_t             kernel_base;
    uint32_t             total;
    uint32_t             listed;
    uint32_t             flags; /**< Bitmask of STAR_NTOS_LIST_*. */
    uint32_t             reserved;
    StarNtosProcessEntry processes[STAR_NTOS_MAX_PROCESSES];
} StarNtosProcessList;

typedef struct StarNtosState {
    uint64_t       level;
    uint64_t       initializations;
    uint64_t       tracked;
    uint64_t       listed;
    uint64_t       evicted;
    StarNtosLayout layout;
    uint64_t       observed[STAR_NTOS_SOURCES];
    uint64_t       outcomes[STAR_NTOS_OUTCOMES];
} StarNtosState;

typedef struct StarNtosProcess {
    uint64_t id;
    uint64_t address_spaces[STAR_NTOS_ADDRESS_SPACES];
    uint64_t base_address;
    uint64_t object;
    uint64_t switches;
} StarNtosProcess;

/** Large structure (~32.9 KiB): allocate on heap or static storage. */
typedef struct StarNtosDump {
    StarDumpHeader  header;
    StarNtosState   state;
    StarNtosProcess processes[STAR_NTOS_MAX_PROCESSES];
} StarNtosDump;

STAR_STATIC_ASSERT(sizeof(StarNtosLayout) == 24, "StarNtosLayout must be 24 bytes");
STAR_STATIC_ASSERT(sizeof(StarNtosTracking) == 48, "StarNtosTracking must be 48 bytes");
STAR_STATIC_ASSERT(sizeof(StarNtosProcessQuery) == 80, "StarNtosProcessQuery must be 80 bytes");
STAR_STATIC_ASSERT(sizeof(StarNtosFoundProcess) == 216, "StarNtosFoundProcess must be 216 bytes");
STAR_STATIC_ASSERT(sizeof(StarNtosProcessEntry) == 136, "StarNtosProcessEntry must be 136 bytes");
STAR_STATIC_ASSERT(sizeof(StarNtosProcessList) == 64 + 512 * 136, "StarNtosProcessList size mismatch");
STAR_STATIC_ASSERT(sizeof(StarNtosState) == 152, "StarNtosState must be 152 bytes");
STAR_STATIC_ASSERT(sizeof(StarNtosProcess) == 64, "StarNtosProcess must be 64 bytes");
STAR_STATIC_ASSERT(sizeof(StarNtosDump) == 40 + 152 + 512 * 64, "StarNtosDump size mismatch");

STAR_INLINE const char *star_match_source_name(uint32_t source) {
    switch (source) {
        case STAR_NTOS_MATCH_NOT_FOUND:            return "not found";
        case STAR_NTOS_MATCH_ACTIVE_PROCESS_LINKS: return "ActiveProcessLinks";
        case STAR_NTOS_MATCH_CID_TABLE:            return "PspCidTable";
        case STAR_NTOS_MATCH_PROCESSOR_THREAD:     return "KiProcessorBlock";
        case STAR_NTOS_MATCH_TRACKED_TABLE:        return "CR3 tracked table";
        case STAR_NTOS_MATCH_TRUNCATED:            return "truncated (PspCidTable budget reached)";
        default:                                   return "unknown";
    }
}

/* -------------------------------------------------------------------------- */
/*  Diagnostic Dumps: Machine, vTPM, Nested, APIC                             */
/* -------------------------------------------------------------------------- */

#define STAR_MACHINE_CODES 0x100u
#define STAR_SPARSE_CODES  8u

enum {
    STAR_MACHINE_PRESENT_TIME       = (1ULL << 0),
    STAR_MACHINE_PRESENT_EXITS      = (1ULL << 1),
    STAR_MACHINE_PRESENT_HYPERCALLS = (1ULL << 2),
    STAR_MACHINE_PRESENT_NESTED     = (1ULL << 3),
    STAR_MACHINE_PRESENT_MEMORY     = (1ULL << 4)
};

enum { STAR_TIME_WALL = (1ULL << 0) };
enum { STAR_CLOCK_TSC = 0, STAR_CLOCK_HPET = 1, STAR_CLOCK_PM_TIMER = 2 };

typedef struct StarTime {
    uint64_t flags;
    uint64_t uptime_nanos;
    uint64_t wall_nanos;
    uint64_t timestamp;
    uint64_t frequency;
    uint32_t source;
    uint32_t bits;
} StarTime;

typedef struct StarExits {
    uint64_t total;
    uint64_t sparse_entries;
} StarExits;

typedef struct StarHypercalls {
    uint64_t answered[STAR_STATUS_COUNT];
} StarHypercalls;

typedef struct StarNestedExits {
    uint64_t total;
    uint64_t reflected;
    uint64_t answered;
    uint64_t unanswered;
} StarNestedExits;

typedef struct StarMemoryStats {
    uint64_t reserved_bytes;
    uint64_t metadata_bytes;
    uint64_t allocated_bytes;
    uint64_t free_bytes;
} StarMemoryStats;

typedef struct StarSparseCount {
    uint64_t code;
    uint64_t count;
} StarSparseCount;

typedef struct StarMachineDump {
    StarDumpHeader  header;
    StarTime        time;
    StarExits       exits;
    StarHypercalls  hypercalls;
    StarNestedExits nested;
    StarMemoryStats memory;
    uint64_t        codes[STAR_MACHINE_CODES];
    StarSparseCount sparse[STAR_SPARSE_CODES];
} StarMachineDump;

#define STAR_VTPM_ERROR_BYTES   128u
#define STAR_VTPM_SLICE_KINDS   3u
#define STAR_VTPM_SLICE_ENDINGS 4u

enum {
    STAR_VTPM_PRESENT_TAKEOVER  = (1ULL << 0),
    STAR_VTPM_PRESENT_ENCLAVE   = (1ULL << 1),
    STAR_VTPM_PRESENT_INTERFACE = (1ULL << 2),
    STAR_VTPM_PRESENT_COMMANDS  = (1ULL << 3),
    STAR_VTPM_PRESENT_SCHEDULE  = (1ULL << 4)
};

enum {
    STAR_VTPM_OUTCOME_PENDING   = 0,
    STAR_VTPM_OUTCOME_PRESENTED = 1,
    STAR_VTPM_OUTCOME_KEPT      = 2,
    STAR_VTPM_OUTCOME_PARTIAL   = 3
};

typedef struct StarVtpmTakeover {
    uint32_t outcome;
    uint32_t stage;
    uint32_t firmware_method;
    uint32_t presented_method;
    uint8_t  error[STAR_VTPM_ERROR_BYTES];
} StarVtpmTakeover;

typedef struct StarVtpmEnclave {
    uint64_t flags;
    uint32_t generation;
    uint32_t request_sequence;
    uint32_t status_sequence;
    uint32_t status;
    uint64_t fault_code;
    uint64_t fault_info[2];
    uint64_t fault_rip;
} StarVtpmEnclave;

typedef struct StarVtpmInterface {
    uint64_t control;
    uint64_t first_page;
    uint64_t command_at;
    uint64_t response_at;
    uint32_t command_size;
    uint32_t response_size;
    uint32_t pages;
    uint32_t flags;
    uint32_t interface_id;
    uint32_t locality_state;
    uint32_t locality_status;
    uint32_t request;
    uint32_t status;
    uint32_t cancel;
    uint32_t start;
    uint32_t sequence;
} StarVtpmInterface;

typedef struct StarVtpmCommands {
    uint64_t polls;
    uint64_t started;
    uint64_t completed;
    uint64_t refused;
    uint64_t dropped;
    uint64_t cancels;
    uint64_t last_command;
    uint64_t last_response;
    uint64_t last_started;
    uint64_t last_completed;
    uint64_t latency_total;
    uint64_t latency_max;
} StarVtpmCommands;

typedef struct StarVtpmSchedule {
    uint64_t hz;
    uint64_t ticks;
    uint64_t starving;
    uint64_t calls;
    uint64_t slices[STAR_VTPM_SLICE_KINDS];
    uint64_t endings[STAR_VTPM_SLICE_ENDINGS];
    uint64_t running;
    uint64_t work;
    uint64_t slice;
    uint64_t duty;
} StarVtpmSchedule;

typedef struct StarVtpmDump {
    StarDumpHeader    header;
    StarVtpmTakeover  takeover;
    StarVtpmEnclave   enclave;
    StarVtpmInterface interface_regs;
    StarVtpmCommands  commands;
    StarVtpmSchedule  schedule;
} StarVtpmDump;

#define STAR_NESTED_CODES 0xC0u

enum {
    STAR_NESTED_PRESENT_GUEST  = (1ULL << 0),
    STAR_NESTED_PRESENT_SLOT   = (1ULL << 1),
    STAR_NESTED_PRESENT_BLOCK  = (1ULL << 2),
    STAR_NESTED_PRESENT_COUNTS = (1ULL << 3)
};

typedef struct StarNestedGuest {
    uint64_t flags;
    uint64_t host_save;
    uint64_t nested_cr3;
    uint32_t asid;
    uint32_t asid_base;
    uint32_t asid_count;
    uint32_t asids_advertised;
} StarNestedGuest;

typedef struct StarNestedSlot {
    uint64_t flags;
    uint64_t vmcb12;
    uint64_t guest_nested_cr3;
    uint64_t composed_root;
    uint64_t msrpm12;
    uint64_t reflect[3];
    uint64_t decide[3];
    uint32_t index;
    uint32_t format;
    uint32_t asid12;
    uint32_t physical_bits;
} StarNestedSlot;

typedef struct StarNestedBlock {
    uint64_t intercepts[3];
    uint64_t nested_cr3;
    uint64_t nested_paging;
    uint64_t interrupt_control;
    uint64_t virtualization_control;
    uint64_t msr_permissions;
    uint64_t io_permissions;
    uint32_t asid;
    uint32_t tlb_control;
} StarNestedBlock;

typedef struct StarNestedCounts {
    uint64_t exits;
    uint64_t reflected;
    uint64_t answered;
    uint64_t unanswered;
    uint64_t synthesized;
    uint64_t entered;
    uint64_t refused;
    uint64_t faults_described;
    uint64_t faults_handed;
    uint64_t faults_served;
    uint64_t flush_points;
    uint64_t page_faults;
    uint64_t others;
    uint64_t unarmed;
} StarNestedCounts;

typedef struct StarNestedDump {
    StarDumpHeader   header;
    StarNestedGuest  guest;
    StarNestedSlot   slot;
    StarNestedBlock  block;
    StarNestedCounts counts;
    uint64_t         codes[STAR_NESTED_CODES];
} StarNestedDump;

#define STAR_APIC_ABSENT           0x100u
#define STAR_APIC_PAGE_BYTES       4096u
#define STAR_APIC_BANK_SLOTS       8u
#define STAR_APIC_LVT_ENTRIES      7u
#define STAR_APIC_SOURCES          6u
#define STAR_APIC_PHYSICAL_ENTRIES 512u
#define STAR_APIC_LOGICAL_ENTRIES  60u

enum {
    STAR_APIC_PRESENT_EMULATED = (1ULL << 0),
    STAR_APIC_PRESENT_REAL     = (1ULL << 1),
    STAR_APIC_PRESENT_AVIC     = (1ULL << 2),
    STAR_APIC_PRESENT_BACKING  = (1ULL << 3),
    STAR_APIC_PRESENT_PHYSICAL = (1ULL << 4),
    STAR_APIC_PRESENT_LOGICAL  = (1ULL << 5)
};

typedef struct StarApicEmulated {
    uint64_t base;
    uint64_t command;
    uint64_t timer_deadline;
    uint64_t timer_frequency;
    uint64_t epoch;
    uint64_t flags;
    uint32_t mode;
    uint32_t id;
    uint32_t xapic_id;
    uint32_t version;
    uint32_t task_priority;
    uint32_t processor_priority;
    uint32_t arbitration_priority;
    uint32_t logical_destination;
    uint32_t destination_format;
    uint32_t spurious;
    uint32_t error_status;
    uint32_t timer_divide;
    uint32_t timer_initial;
    uint32_t timer_remaining;
    uint32_t timer_mode;
    uint32_t requested_count;
    uint32_t in_service_count;
    uint32_t requested;
    uint32_t deliverable;
    uint32_t blocked;
    uint32_t startup;
    uint32_t startup_page;
    uint32_t arrivals;
    uint32_t level;
    uint32_t declined;
    uint32_t dropped;
    uint32_t clamped;
    uint32_t kicks;
    uint32_t nudges;
    uint32_t debt_kind;
    uint32_t debts_owed;
    uint32_t debts_released;
    uint32_t debts_abandoned;
    uint32_t debts_strandings;
    uint32_t debts_phantoms;
    uint32_t debts_blocked;
    uint32_t debts_blockings;
    uint32_t lvt[STAR_APIC_LVT_ENTRIES];
    uint32_t request[STAR_APIC_BANK_SLOTS];
    uint32_t in_service[STAR_APIC_BANK_SLOTS];
    uint32_t trigger_mode[STAR_APIC_BANK_SLOTS];
    uint32_t external[STAR_APIC_BANK_SLOTS];
} StarApicEmulated;

typedef struct StarApicReal {
    uint64_t flags;
    uint64_t timer_deadline;
    uint32_t mode;
    uint32_t id;
    uint32_t version;
    uint32_t entries;
    uint32_t logical_destination;
    uint32_t extended;
    uint32_t timer_mode;
    uint32_t timer_initial;
    uint32_t timer_remaining;
    uint32_t in_service_top;
    uint32_t in_service[STAR_APIC_BANK_SLOTS];
    uint32_t trigger_mode[STAR_APIC_BANK_SLOTS];
    uint32_t sources[STAR_APIC_SOURCES];
} StarApicReal;

typedef struct StarAvicInfo {
    uint64_t flags;
    uint64_t apic_bar;
    uint64_t backing_page;
    uint64_t register_page;
    uint64_t logical_table;
    uint64_t physical_table;
    uint64_t policy_physical_table;
    uint64_t policy_logical_table;
    uint32_t max_index;
    uint32_t policy_max_index;
    uint32_t physical_entries;
    uint32_t logical_entries;
} StarAvicInfo;

/** Large structure (~9 KiB): allocate on heap or static storage. */
typedef struct StarApicDump {
    StarDumpHeader   header;
    StarApicEmulated emulated;
    StarApicReal     real;
    StarAvicInfo     avic;
    uint8_t          backing[STAR_APIC_PAGE_BYTES];
    uint64_t         physical[STAR_APIC_PHYSICAL_ENTRIES];
    uint32_t         logical[STAR_APIC_LOGICAL_ENTRIES];
} StarApicDump;

STAR_STATIC_ASSERT(sizeof(StarMachineDump) == 40 + 48 + 16 + 88 + 32 + 32 + 256 * 8 + 8 * 16,
                   "StarMachineDump size mismatch");
STAR_STATIC_ASSERT(sizeof(StarVtpmDump) == 40 + (16 + 128) + 56 + (32 + 48) + 96 + (8 + 3 + 4) * 8,
                   "StarVtpmDump size mismatch");
STAR_STATIC_ASSERT(sizeof(StarNestedDump) == 40 + 40 + 104 + 80 + 112 + 0xC0 * 8,
                   "StarNestedDump size mismatch");
STAR_STATIC_ASSERT(sizeof(StarApicEmulated) == 352, "StarApicEmulated must be 352 bytes");
STAR_STATIC_ASSERT(sizeof(StarApicReal) == 144, "StarApicReal must be 144 bytes");
STAR_STATIC_ASSERT(sizeof(StarAvicInfo) == 80, "StarAvicInfo must be 80 bytes");
STAR_STATIC_ASSERT(sizeof(StarApicDump) == 40 + 352 + 144 + 80 + 4096 + 512 * 8 + 60 * 4,
                   "StarApicDump size mismatch");

/* -------------------------------------------------------------------------- */
/*  Low-Level VMMCALL Transport                                               */
/* -------------------------------------------------------------------------- */

typedef struct StarRawRegs {
    uint64_t rax; /**< in: STAR_CMD_WORD(cmd), out: StarStatus */
    uint64_t rdi; /**< in: arg1 */
    uint64_t rsi; /**< in: arg2 */
    uint64_t rdx; /**< in: arg3, out: reply value */
    uint64_t r8;  /**< in: arg4 */
    uint64_t r9;  /**< in: arg5 */
    uint64_t rcx; /**< out: reply extent */
} StarRawRegs;

#if defined(_MSC_VER) && !defined(__clang__)
  #if defined(STAR_HV_USE_EXTERNAL_ASM)
    extern void star_vmmcall_asm(StarRawRegs *regs);
  #else
    #pragma section(".text")
    /* 48-byte Win64 stub saving non-volatile rdi/rsi and pointer rcx on stack. */
    __declspec(allocate(".text"))
    static const uint8_t star_vmmcall_stub_bytes_[48] = {
        0x57,                         /* push rdi */
        0x56,                         /* push rsi */
        0x51,                         /* push rcx */
        0x48, 0x8B, 0x01,             /* mov  rax, [rcx + 0x00] */
        0x48, 0x8B, 0x79, 0x08,       /* mov  rdi, [rcx + 0x08] */
        0x48, 0x8B, 0x71, 0x10,       /* mov  rsi, [rcx + 0x10] */
        0x48, 0x8B, 0x51, 0x18,       /* mov  rdx, [rcx + 0x18] */
        0x4C, 0x8B, 0x41, 0x20,       /* mov  r8,  [rcx + 0x20] */
        0x4C, 0x8B, 0x49, 0x28,       /* mov  r9,  [rcx + 0x28] */
        0x0F, 0x01, 0xD9,             /* vmmcall */
        0x4C, 0x8B, 0x1C, 0x24,       /* mov  r11, [rsp] */
        0x49, 0x89, 0x03,             /* mov  [r11 + 0x00], rax */
        0x49, 0x89, 0x53, 0x18,       /* mov  [r11 + 0x18], rdx */
        0x49, 0x89, 0x4B, 0x30,       /* mov  [r11 + 0x30], rcx */
        0x59,                         /* pop  rcx */
        0x5E,                         /* pop  rsi */
        0x5F,                         /* pop  rdi */
        0xC3                          /* ret */
    };

    /* Pure 15-byte Win64 leaf stub (zero stack mutations, zero non-volatile edits)
     * used by SEH-safe hypervisor detection outside Star-HV in header-only mode:
     *   uint64_t star_probe_leaf(uint64_t cmd_word_in_rcx) */
    __declspec(allocate(".text"))
    static const uint8_t star_probe_leaf_bytes_[15] = {
        0x48, 0x89, 0xC8,             /* mov rax, rcx */
        0x31, 0xD2,                   /* xor edx, edx */
        0x45, 0x31, 0xC0,             /* xor r8d, r8d */
        0x45, 0x31, 0xC9,             /* xor r9d, r9d */
        0x0F, 0x01, 0xD9,             /* vmmcall */
        0xC3                          /* ret */
    };
  #endif
#endif

STAR_INLINE void star_vmmcall_raw(StarRawRegs *regs) {
#if defined(__GNUC__) || defined(__clang__)
    uint64_t v_rax   = regs->rax;
    uint64_t v_rdi   = regs->rdi;
    uint64_t v_rsi   = regs->rsi;
    uint64_t v_rdx   = regs->rdx;
    uint64_t v_r8    = regs->r8;
    uint64_t v_r9    = regs->r9;
    register uint64_t r8_reg __asm__("r8") = v_r8;
    register uint64_t r9_reg __asm__("r9") = v_r9;
    uint64_t out_rcx = 0;
    __asm__ __volatile__(
        "vmmcall"
        : "+a"(v_rax), "+d"(v_rdx), "=c"(out_rcx)
        : "D"(v_rdi), "S"(v_rsi), "r"(r8_reg), "r"(r9_reg)
        : "memory"
    );
    regs->rax = v_rax;
    regs->rdx = v_rdx;
    regs->rcx = out_rcx;
#elif defined(STAR_HV_USE_EXTERNAL_ASM)
    star_vmmcall_asm(regs);
#else
    typedef void (*star_stub_fn_t)(StarRawRegs *);
    star_stub_fn_t fn = (star_stub_fn_t)(const void *)star_vmmcall_stub_bytes_;
    fn(regs);
#endif
}

STAR_INLINE uint64_t star_issue_buffer(uint16_t cmd,
                                       void *out_buf,
                                       size_t out_bytes,
                                       const void *in_buf,
                                       size_t in_bytes,
                                       uint64_t r9_extra) {
    StarRawRegs r;
    r.rax = STAR_CMD_WORD(cmd);
    r.rdi = (uint64_t)(uintptr_t)out_buf;
    r.rsi = (uint64_t)out_bytes;
    r.rdx = (uint64_t)(uintptr_t)in_buf;
    r.r8  = (uint64_t)in_bytes;
    r.r9  = r9_extra;
    r.rcx = 0;
    star_vmmcall_raw(&r);
    return r.rax;
}

/* -------------------------------------------------------------------------- */
/*  Demand-Zero Page Commit Helpers                                           */
/* -------------------------------------------------------------------------- */

/** Faults in every 4 KiB page of a writable buffer so Star-HV sees present PTEs. */
STAR_INLINE void star_touch_writable(void *buf, size_t len) {
    volatile uint8_t *p = (volatile uint8_t *)buf;
    size_t off = 0;
    if (!p || len == 0) return;
    while (off < len) {
        p[off] = 0;
        off += 0x1000u;
    }
    p[len - 1u] = 0;
}

/** Preserves existing bytes while committing writable PTEs (e.g. BatchReadItem[]). */
STAR_INLINE void star_touch_preserve_writable(void *buf, size_t len) {
    volatile uint8_t *p = (volatile uint8_t *)buf;
    size_t off = 0;
    if (!p || len == 0) return;
    while (off < len) {
        uint8_t v = p[off];
        p[off] = v;
        off += 0x1000u;
    }
    {
        uint8_t v = p[len - 1u];
        p[len - 1u] = v;
    }
}

/** Faults in every 4 KiB page of a readable buffer. */
STAR_INLINE void star_touch_readable(const void *buf, size_t len) {
    const volatile uint8_t *p = (const volatile uint8_t *)buf;
    size_t off = 0;
    if (!p || len == 0) return;
    while (off < len) {
        (void)p[off];
        off += 0x1000u;
    }
    (void)p[len - 1u];
}

/* -------------------------------------------------------------------------- */
/*  Memory Read / Write / Translate / Batch / Chain API                       */
/* -------------------------------------------------------------------------- */

STAR_INLINE StarMemoryReply star_memory_xfer_retry(uint16_t cmd,
                                                   uint64_t space,
                                                   uint64_t root,
                                                   uint64_t target,
                                                   void *buf,
                                                   size_t len,
                                                   bool is_write) {
    StarRawRegs r;
    StarMemoryReply reply;
    r.rax = STAR_CMD_WORD(cmd);
    r.rdi = target;
    r.rsi = (uint64_t)(uintptr_t)buf;
    r.rdx = (uint64_t)len;
    r.r8  = space;
    r.r9  = root;
    r.rcx = 0;
    star_vmmcall_raw(&r);

    if (r.rax == STAR_STATUS_FAULTED && buf && len > 0) {
        uint64_t done = (r.rdx < (uint64_t)len) ? r.rdx : (uint64_t)len;
        if (done < (uint64_t)len) {
            size_t rest_len = len - (size_t)done;
            uint8_t *rest_ptr = (uint8_t *)buf + (size_t)done;
            StarRawRegs r2;
            if (is_write) {
                star_touch_readable(rest_ptr, rest_len);
            } else {
                star_touch_writable(rest_ptr, rest_len);
            }
            r2.rax = STAR_CMD_WORD(cmd);
            r2.rdi = target + done;
            r2.rsi = (uint64_t)(uintptr_t)rest_ptr;
            r2.rdx = (uint64_t)rest_len;
            r2.r8  = space;
            r2.r9  = root;
            r2.rcx = 0;
            star_vmmcall_raw(&r2);
            reply.bytes_or_pa = done + r2.rdx;
            reply.status = (done > 0 && r2.rax == STAR_STATUS_UNREACHABLE) ? STAR_STATUS_OK : r2.rax;
            reply.extent_or_addr = r2.rcx;
            return reply;
        }
        r.rax = STAR_STATUS_OK;
    }

    reply.status = r.rax;
    reply.bytes_or_pa = r.rdx;
    reply.extent_or_addr = r.rcx;
    return reply;
}

/** Reads `len <= STAR_MAX_TRANSFER` bytes of guest/host physical memory (`space`). */
STAR_INLINE StarMemoryReply star_read_gpa(uint64_t space, uint64_t gpa, void *out, size_t len) {
    return star_memory_xfer_retry(STAR_CMD_READ_GPA, space, 0, gpa, out, len, false);
}

/** Writes `len <= STAR_MAX_TRANSFER` bytes to physical memory (`space`). */
STAR_INLINE StarMemoryReply star_write_gpa(uint64_t space, uint64_t gpa, const void *data, size_t len) {
    return star_memory_xfer_retry(STAR_CMD_WRITE_GPA, space, 0, gpa, (void *)(uintptr_t)data, len, true);
}

/**
 * Reads `len <= STAR_MAX_TRANSFER` bytes at linear `gva` using `cr3_root` (0 = caller).
 *
 * Partial-read & diagnostic contract (ABI v19):
 *   - Copies sequentially and stops at the first unreachable target byte.
 *   - Full copy (`bytes_or_pa == len`): `status == STAR_STATUS_OK`, `extent_or_addr == 0`.
 *   - Partial copy (`0 < bytes_or_pa < len`): `status == STAR_STATUS_OK`, `bytes_or_pa`
 *     is exact bytes copied, and `extent_or_addr` holds `WalkDiag` for `gva + bytes_or_pa`.
 *   - Byte-0 failure: `status == STAR_STATUS_UNREACHABLE`, `bytes_or_pa == 0`, and
 *     `extent_or_addr` holds `WalkDiag` (`star_diag_reason/level/skip_stride`).
 *   - Windows `MMPTE_TRANSITION` (leaf & trimmed PT/PD) and inline `MMPTE_PROTOTYPE`
 *     pages resident in RAM are recovered automatically unless `STAR_MEM_FLAG_STRICT_PRESENT`
 *     is OR'd into `space` (or via `star_read_gva_with_flags`).
 */
STAR_INLINE StarMemoryReply star_read_gva(uint64_t space, uint64_t cr3_root, uint64_t gva, void *out, size_t len) {
    return star_memory_xfer_retry(STAR_CMD_READ_GVA, space, cr3_root, gva, out, len, false);
}

/** Reads linear `gva` with explicit `mem_flags` (e.g. `STAR_MEM_FLAG_STRICT_PRESENT`). */
STAR_INLINE StarMemoryReply star_read_gva_with_flags(uint64_t space, uint64_t mem_flags, uint64_t cr3_root, uint64_t gva, void *out, size_t len) {
    return star_memory_xfer_retry(STAR_CMD_READ_GVA, space | mem_flags, cr3_root, gva, out, len, false);
}

/** Writes `len <= STAR_MAX_TRANSFER` bytes at linear `gva` (requires hardware P=1). */
STAR_INLINE StarMemoryReply star_write_gva(uint64_t space, uint64_t cr3_root, uint64_t gva, const void *data, size_t len) {
    return star_memory_xfer_retry(STAR_CMD_WRITE_GVA, space, cr3_root, gva, (void *)(uintptr_t)data, len, true);
}

/**
 * Translates linear `gva` through `cr3_root` (0 = caller).
 * - On `STAR_STATUS_OK`: `bytes_or_pa` = GPA, `extent_or_addr` = contiguous span.
 * - On failure: `bytes_or_pa` = raw failing page-table entry (or GPA at `PHYS`),
 *   `extent_or_addr` = `WalkDiag`.
 */
STAR_INLINE StarMemoryReply star_translate_gva(uint64_t space, uint64_t cr3_root, uint64_t gva) {
    StarRawRegs r;
    StarMemoryReply reply;
    r.rax = STAR_CMD_WORD(STAR_CMD_TRANSLATE_GVA);
    r.rdi = gva;
    r.rsi = 0;
    r.rdx = 0;
    r.r8  = space;
    r.r9  = cr3_root;
    r.rcx = 0;
    star_vmmcall_raw(&r);
    reply.status = r.rax;
    reply.bytes_or_pa = r.rdx;
    reply.extent_or_addr = r.rcx;
    return reply;
}

/** Translates linear `gva` with explicit `mem_flags` (e.g. `STAR_MEM_FLAG_STRICT_PRESENT`). */
STAR_INLINE StarMemoryReply star_translate_gva_with_flags(uint64_t space, uint64_t mem_flags, uint64_t cr3_root, uint64_t gva) {
    return star_translate_gva(space | mem_flags, cr3_root, gva);
}

/**
 * Walks every guest paging level for `gva` in one `VMMCALL` and writes full
 * per-level raw entries, optional inline prototype PTE lookup, resolved GPA,
 * and `WalkDiag` into `out`.
 */
STAR_INLINE uint64_t star_walk_gva(uint64_t space_and_flags,
                                   uint64_t cr3_root,
                                   uint64_t gva,
                                   StarGvaWalk *out) {
    StarGvaWalkQuery q;
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    q.address = gva;
    q.root = cr3_root;
    q.space_and_flags = space_and_flags;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_WALK_GVA, out, sizeof(*out), &q, sizeof(q), 0);
}

/**
 * Scatter-gather linear memory read (`count <= STAR_MAX_BATCH_ITEMS`, aggregate <= 4 MiB).
 * Tip: pre-commit destination buffers (`star_touch_writable`) before calling.
 */
STAR_INLINE StarMemoryReply star_read_gva_batch(uint64_t space,
                                                uint64_t cr3_root,
                                                StarBatchReadItem *items,
                                                size_t count) {
    StarRawRegs r;
    StarMemoryReply reply;
    r.rax = STAR_CMD_WORD(STAR_CMD_READ_GVA_BATCH);
    r.rdi = (uint64_t)(uintptr_t)items;
    r.rsi = 0;
    r.rdx = (uint64_t)count;
    r.r8  = space;
    r.r9  = cr3_root;
    r.rcx = 0;
    star_vmmcall_raw(&r);

    if (r.rax == STAR_STATUS_FAULTED && items && count > 0) {
        uint64_t done = (r.rdx < (uint64_t)count) ? r.rdx : (uint64_t)count;
        if (done < (uint64_t)count) {
            size_t rest_cnt = count - (size_t)done;
            StarBatchReadItem *rest_items = items + (size_t)done;
            StarRawRegs r2;
            star_touch_preserve_writable(rest_items, rest_cnt * sizeof(StarBatchReadItem));
            r2.rax = STAR_CMD_WORD(STAR_CMD_READ_GVA_BATCH);
            r2.rdi = (uint64_t)(uintptr_t)rest_items;
            r2.rsi = 0;
            r2.rdx = (uint64_t)rest_cnt;
            r2.r8  = space;
            r2.r9  = cr3_root;
            r2.rcx = 0;
            star_vmmcall_raw(&r2);
            reply.status = r2.rax;
            reply.bytes_or_pa = done + r2.rdx;
            reply.extent_or_addr = r2.rcx;
            return reply;
        }
        r.rax = STAR_STATUS_OK;
    }

    reply.status = r.rax;
    reply.bytes_or_pa = r.rdx;
    reply.extent_or_addr = r.rcx;
    return reply;
}

/**
 * Resolves a multi-level pointer chain in one `VMMCALL` and reads `out_len` bytes.
 * On return, `bytes_or_pa` holds bytes read and `extent_or_addr` holds final GVA
 * (or the failing link address on error). Pass `out = NULL, out_len = 0` to resolve only.
 */
STAR_INLINE StarMemoryReply star_read_gva_chain(uint64_t space,
                                                uint64_t cr3_root,
                                                uint64_t base,
                                                const int64_t *offsets,
                                                size_t depth,
                                                uint32_t chain_flags,
                                                void *out,
                                                size_t out_len) {
    StarChainReadSpec spec;
    StarRawRegs r;
    StarMemoryReply reply;
    size_t i;

    if (depth > STAR_MAX_CHAIN_DEPTH || (depth > 0 && !offsets) ||
        (chain_flags & ~STAR_CHAIN_POINTER_32) != 0) {
        reply.status = STAR_STATUS_BAD_ARGUMENT;
        reply.bytes_or_pa = 0;
        reply.extent_or_addr = 0;
        return reply;
    }

    memset(&spec, 0, sizeof(spec));
    spec.base = base;
    spec.depth = (uint32_t)depth;
    spec.flags = chain_flags;
    for (i = 0; i < depth; ++i) {
        spec.offsets[i] = offsets[i];
    }

    r.rax = STAR_CMD_WORD(STAR_CMD_READ_GVA_CHAIN);
    r.rdi = (uint64_t)(uintptr_t)&spec;
    r.rsi = (out && out_len > 0) ? (uint64_t)(uintptr_t)out : 0ULL;
    r.rdx = (uint64_t)out_len;
    r.r8  = space;
    r.r9  = cr3_root;
    r.rcx = 0;
    star_vmmcall_raw(&r);

    if (r.rax == STAR_STATUS_FAULTED && out && out_len > 0) {
        star_touch_writable(out, out_len);
        r.rax = STAR_CMD_WORD(STAR_CMD_READ_GVA_CHAIN);
        r.rdi = (uint64_t)(uintptr_t)&spec;
        r.rsi = (uint64_t)(uintptr_t)out;
        r.rdx = (uint64_t)out_len;
        r.r8  = space;
        r.r9  = cr3_root;
        r.rcx = 0;
        star_vmmcall_raw(&r);
    }

    reply.status = r.rax;
    reply.bytes_or_pa = r.rdx;
    reply.extent_or_addr = r.rcx;
    return reply;
}

/**
 * Coalesced linear read across `> 1 MiB` transfers and unmapped page holes
 * (similar to `hv-read`'s `read_exact`), copying all mapped bytes into `out`.
 * Returns total readable bytes copied and sets `*out_last_status` (if non-NULL).
 */
STAR_INLINE size_t star_read_gva_exact(uint64_t space,
                                       uint64_t cr3_root,
                                       uint64_t gva,
                                       void *out,
                                       size_t len,
                                       uint64_t *out_last_status) {
    size_t offset = 0;
    size_t copied = 0;
    size_t holes = 0;
    uint8_t *dst = (uint8_t *)out;

    if (!dst || len == 0) {
        if (out_last_status) *out_last_status = STAR_STATUS_OK;
        return 0;
    }
    star_touch_writable(dst, len);

    while (offset < len) {
        size_t want = len - offset;
        StarMemoryReply r;
        if (want > (size_t)STAR_MAX_TRANSFER) {
            want = (size_t)STAR_MAX_TRANSFER;
        }
        r = star_read_gva(space, cr3_root, gva + (uint64_t)offset, dst + offset, want);
        if (r.status == STAR_STATUS_OK && r.bytes_or_pa > 0) {
            size_t got = (size_t)r.bytes_or_pa;
            if (got > want) got = want;
            copied += got;
            offset += got;
            if (got < want && r.extent_or_addr != 0) {
                uint64_t cur = gva + (uint64_t)offset;
                uint64_t skip64 = star_diag_bytes_to_next(r.extent_or_addr, cur);
                size_t skip = (skip64 > (uint64_t)(len - offset)) ? (len - offset) : (size_t)skip64;
                memset(dst + offset, 0, skip);
                offset += skip;
                ++holes;
                if (holes >= 0x10000u) {
                    if (out_last_status) *out_last_status = STAR_STATUS_UNREACHABLE;
                    return copied;
                }
            }
            continue;
        }
        if (r.status == STAR_STATUS_UNREACHABLE || (r.status == STAR_STATUS_OK && r.bytes_or_pa == 0)) {
            uint64_t cur = gva + (uint64_t)offset;
            uint64_t skip64 = star_diag_bytes_to_next(r.extent_or_addr, cur);
            size_t to_next = (skip64 > (uint64_t)(len - offset)) ? (len - offset) : (size_t)skip64;
            memset(dst + offset, 0, to_next);
            offset += to_next;
            ++holes;
            if (holes >= 0x10000u) {
                if (out_last_status) *out_last_status = STAR_STATUS_UNREACHABLE;
                return copied;
            }
            continue;
        }
        if (out_last_status) *out_last_status = r.status;
        return copied;
    }

    if (out_last_status) *out_last_status = STAR_STATUS_OK;
    return copied;
}

/**
 * Reads `SizeOfImage` from a PE32/PE32+ image header at `image_base` (works even
 * when the header page was trimmed to a Windows transition or inline prototype PTE).
 */
STAR_INLINE bool star_pe_image_size(uint64_t space,
                                    uint64_t cr3_root,
                                    uint64_t image_base,
                                    uint32_t *out_size) {
    uint8_t dos[64];
    uint8_t nt[88];
    uint32_t e_lfanew;
    uint16_t magic;
    uint32_t img_size;
    StarMemoryReply r;

    if (!out_size || image_base == 0 || (image_base & 0xFFFULL) != 0) return false;
    r = star_read_gva(space, cr3_root, image_base, dos, sizeof(dos));
    if (r.status != STAR_STATUS_OK || r.bytes_or_pa != sizeof(dos)) return false;
    if (dos[0] != 'M' || dos[1] != 'Z') return false;
    memcpy(&e_lfanew, dos + 60, sizeof(e_lfanew));
    if (e_lfanew < 0x40u || e_lfanew > 0x1000u - 0x60u) return false;

    r = star_read_gva(space, cr3_root, image_base + e_lfanew, nt, sizeof(nt));
    if (r.status != STAR_STATUS_OK || r.bytes_or_pa != sizeof(nt)) return false;
    if (nt[0] != 'P' || nt[1] != 'E' || nt[2] != 0 || nt[3] != 0) return false;
    memcpy(&magic, nt + 24, sizeof(magic));
    if (magic != 0x20Bu && magic != 0x10Bu) return false;
    memcpy(&img_size, nt + 80, sizeof(img_size));
    if (img_size < 0x1000u || img_size > 0x80000000u) return false;
    *out_size = img_size;
    return true;
}

/**
 * Checks whether Star-HV is active under the caller without using Windows SEH.
 * WARNING: raises #UD (illegal instruction) if executed on bare hardware or a
 * hypervisor that does not intercept `VMMCALL`. Use `star_probe_seh()` on MSVC/Win32.
 */
STAR_INLINE bool star_ping_unsafe(void) {
    uint64_t canary = 0x5354415248563138ULL;
    uint64_t mirror = 0;
    StarMemoryReply reply = star_read_gva(STAR_SPACE_OWN, 0, (uint64_t)(uintptr_t)&canary, &mirror, sizeof(mirror));
    return reply.status == STAR_STATUS_OK && reply.bytes_or_pa == sizeof(mirror) && mirror == canary;
}

#if defined(_MSC_VER) && defined(_WIN32)
/**
 * Safe hypervisor presence probe on Windows/MSVC using leaf SEH (`#UD` 0xC000001D
 * guarded), followed by a GVA self-readback check so foreign hypervisors never
 * false-positive. Safe to call even when Star-HV is not loaded.
 */
#if !defined(__clang__) && !defined(STAR_HV_USE_EXTERNAL_ASM)
__declspec(noinline)
#endif
STAR_INLINE bool star_probe_seh(void) {
    bool answered = false;
    __try {
#if !defined(__clang__) && !defined(STAR_HV_USE_EXTERNAL_ASM)
        typedef uint64_t (*star_probe_leaf_fn_t)(uint64_t);
        star_probe_leaf_fn_t leaf = (star_probe_leaf_fn_t)(const void *)star_probe_leaf_bytes_;
        answered = (leaf(STAR_CMD_WORD(STAR_CMD_READ_GPA)) == STAR_STATUS_OK);
#else
        StarRawRegs r;
        memset(&r, 0, sizeof(r));
        r.rax = STAR_CMD_WORD(STAR_CMD_READ_GPA);
        star_vmmcall_raw(&r);
        answered = (r.rax == STAR_STATUS_OK);
#endif
    } __except (_exception_code() == 0xC000001DuL ? 1 : 0) {
        return false;
    }
    if (!answered) return false;
    return star_ping_unsafe();
}
#endif

/* -------------------------------------------------------------------------- */
/*  xHCI & Mouse Injection API                                                */
/* -------------------------------------------------------------------------- */

/** Enumerates taken-over xHCI controllers, USB topology, and mice (`out` ~23 KiB). */
STAR_INLINE uint64_t star_xhci_enumerate(StarXhciList *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_XHCI_ENUMERATE, out, sizeof(*out), NULL, 0, 0);
}

/** Reads xHCI takeover statistics and controller journals (`out` ~11 KiB). */
STAR_INLINE uint64_t star_xhci_dump(StarXhciDump *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_XHCI_DUMP, out, sizeof(*out), NULL, 0, 0);
}

/**
 * Injects `block->count` events (`1..=512`). Only the header (8 bytes) plus
 * `count * sizeof(StarInjectEvent)` bytes of `block` are passed to Star-HV.
 */
STAR_INLINE uint64_t star_xhci_inject(const StarInjectBlock *block, StarInjectResult *out) {
    size_t in_bytes;
    if (!block || !out || block->count > STAR_XHCI_MAX_EVENTS) {
        return STAR_STATUS_BAD_ARGUMENT;
    }
    in_bytes = offsetof(StarInjectBlock, events) + (size_t)block->count * sizeof(StarInjectEvent);
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_XHCI_INJECT, out, sizeof(*out), block, in_bytes, 0);
}

/**
 * Helper to select the best injectable physical mouse from `list`:
 * prioritizes attached + injectable + report protocol mice whose owning USB
 * interface class is NOT boot keyboard (`0x030101`), falling back to any
 * attached + injectable mouse if needed.
 */
STAR_INLINE bool star_mouse_find_best(const StarXhciList *list, StarMouseRecord *out_mouse) {
    uint32_t i;
    uint32_t mice_n;
    const StarMouseRecord *fallback = NULL;

    if (!list || !out_mouse) return false;
    if ((list->header.present & STAR_XHCI_PRESENT_LAYER) == 0) return false;
    mice_n = list->count < STAR_XHCI_MAX_TARGETS ? list->count : STAR_XHCI_MAX_TARGETS;

    for (i = 0; i < mice_n; ++i) {
        const StarMouseRecord *m = &list->mice[i];
        bool is_ready = (m->flags & (STAR_MOUSE_FLAG_ATTACHED | STAR_MOUSE_FLAG_INJECTABLE)) ==
                        (STAR_MOUSE_FLAG_ATTACHED | STAR_MOUSE_FLAG_INJECTABLE);
        if (!is_ready) continue;
        if (!fallback) fallback = m;

        /* Prefer mice with Report Protocol + standard relative axes (X, Y) on non-keyboard interfaces. */
        if ((m->flags & STAR_MOUSE_FLAG_REPORT_PROTOCOL) != 0) {
            uint32_t iface_n = list->interface_count < STAR_XHCI_MAX_INTERFACES
                                   ? list->interface_count
                                   : STAR_XHCI_MAX_INTERFACES;
            bool is_kbd = false;
            uint32_t j;
            for (j = 0; j < iface_n; ++j) {
                const StarInterfaceRecord *ifc = &list->interfaces[j];
                if (ifc->controller == m->controller &&
                    ifc->slot == m->slot &&
                    ifc->number == m->interface_number) {
                    is_kbd = (ifc->class_code == 0x030101u);
                    break;
                }
            }
            if (!is_kbd) {
                *out_mouse = *m;
                return true;
            }
        }
    }

    if (fallback) {
        *out_mouse = *fallback;
        return true;
    }
    return false;
}

/**
 * Looks up the owning USB device and HID interface records for `mouse` inside
 * `list` (useful for reading VID/PID, `product_name`, or `class_code`).
 */
STAR_INLINE void star_mouse_owner_info(const StarXhciList *list,
                                       const StarMouseRecord *mouse,
                                       const StarDeviceRecord **out_device,
                                       const StarInterfaceRecord **out_interface) {
    uint32_t i;
    if (out_device) *out_device = NULL;
    if (out_interface) *out_interface = NULL;
    if (!list || !mouse) return;

    if (out_device) {
        uint32_t dev_n = list->device_count < STAR_XHCI_MAX_DEVICES
                             ? list->device_count
                             : STAR_XHCI_MAX_DEVICES;
        for (i = 0; i < dev_n; ++i) {
            const StarDeviceRecord *d = &list->devices[i];
            if (d->controller == mouse->controller && d->slot == mouse->slot) {
                *out_device = d;
                break;
            }
        }
    }
    if (out_interface) {
        uint32_t ifc_n = list->interface_count < STAR_XHCI_MAX_INTERFACES
                             ? list->interface_count
                             : STAR_XHCI_MAX_INTERFACES;
        for (i = 0; i < ifc_n; ++i) {
            const StarInterfaceRecord *ifc = &list->interfaces[i];
            if (ifc->controller == mouse->controller &&
                ifc->slot == mouse->slot &&
                ifc->number == mouse->interface_number) {
                *out_interface = ifc;
                break;
            }
        }
    }
}

/** Injects 1 or 2 `StarInjectEvent`s cleanly on stack (no 20 KiB allocation). */
STAR_INLINE uint64_t star_mouse_inject_small(const StarInjectEvent *events,
                                             uint32_t count,
                                             uint8_t *out_statuses) {
    StarInjectBlockSmall blk;
    StarInjectResult res;
    uint64_t st;
    uint32_t i;

    if (!events || count == 0 || count > 2u) return STAR_STATUS_BAD_ARGUMENT;
    memset(&blk, 0, sizeof(blk));
    blk.count = count;
    for (i = 0; i < count; ++i) {
        blk.events[i] = events[i];
    }
    memset(&res, 0, sizeof(res));
    st = star_issue_buffer(
        STAR_CMD_XHCI_INJECT,
        &res,
        sizeof(res),
        &blk,
        offsetof(StarInjectBlockSmall, events) + (size_t)count * sizeof(StarInjectEvent),
        0);
    if (st == STAR_STATUS_OK && out_statuses) {
        for (i = 0; i < count; ++i) {
            out_statuses[i] = res.statuses[i];
        }
    }
    return st;
}

STAR_INLINE uint64_t star_mouse_move(uint32_t place,
                                     uint32_t generation,
                                     int32_t dx,
                                     int32_t dy,
                                     uint32_t event_flags,
                                     uint8_t *out_inject_status) {
    StarInjectEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.place = place;
    ev.generation = generation;
    ev.dx = dx;
    ev.dy = dy;
    ev.flags = event_flags;
    return star_mouse_inject_small(&ev, 1u, out_inject_status);
}

STAR_INLINE uint64_t star_mouse_button(uint32_t place,
                                       uint32_t generation,
                                       uint32_t buttons_set,
                                       uint32_t buttons_clear,
                                       uint32_t event_flags,
                                       uint8_t *out_inject_status) {
    StarInjectEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.place = place;
    ev.generation = generation;
    ev.buttons_set = buttons_set;
    ev.buttons_clear = buttons_clear;
    ev.flags = event_flags;
    return star_mouse_inject_small(&ev, 1u, out_inject_status);
}

/** Sends button press followed by release in one hypercall (2 events). */
STAR_INLINE uint64_t star_mouse_click(uint32_t place,
                                      uint32_t generation,
                                      uint32_t button_mask,
                                      uint32_t event_flags,
                                      uint8_t out_statuses[2]) {
    StarInjectEvent evs[2];
    memset(evs, 0, sizeof(evs));
    evs[0].place = place;
    evs[0].generation = generation;
    evs[0].buttons_set = button_mask;
    evs[0].flags = event_flags;

    evs[1].place = place;
    evs[1].generation = generation;
    evs[1].buttons_clear = button_mask;
    evs[1].flags = event_flags;
    return star_mouse_inject_small(evs, 2u, out_statuses);
}

STAR_INLINE uint64_t star_mouse_wheel(uint32_t place,
                                      uint32_t generation,
                                      int32_t wheel,
                                      int32_t hwheel,
                                      uint32_t event_flags,
                                      uint8_t *out_inject_status) {
    StarInjectEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.place = place;
    ev.generation = generation;
    ev.wheel = wheel;
    ev.hwheel = hwheel;
    ev.flags = event_flags;
    return star_mouse_inject_small(&ev, 1u, out_inject_status);
}

STAR_INLINE uint64_t star_mouse_release_all(uint32_t place,
                                            uint32_t generation,
                                            uint32_t event_flags,
                                            uint8_t *out_inject_status) {
    return star_mouse_button(
        place, generation, 0u, 0u, event_flags | STAR_EVENT_FLAG_RELEASE_ALL, out_inject_status);
}

/* -------------------------------------------------------------------------- */
/*  NTOS Kernel / Process Lookup API                                          */
/* -------------------------------------------------------------------------- */

STAR_INLINE uint64_t star_ntos_find_process(const StarNtosProcessQuery *query,
                                            StarNtosFoundProcess *out) {
    if (!query || !out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(
        STAR_CMD_NTOS_FIND_PROCESS, out, sizeof(*out), query, sizeof(*query), 0);
}

STAR_INLINE uint64_t star_ntos_find_by_pid(uint64_t pid,
                                           uint32_t query_flags,
                                           StarNtosFoundProcess *out) {
    StarNtosProcessQuery q;
    memset(&q, 0, sizeof(q));
    q.flags = query_flags;
    q.pid = pid;
    return star_ntos_find_process(&q, out);
}

STAR_INLINE uint64_t star_ntos_find_by_name(const char *ascii_image_name,
                                            uint32_t query_flags,
                                            StarNtosFoundProcess *out) {
    StarNtosProcessQuery q;
    size_t len;
    if (!ascii_image_name || !ascii_image_name[0]) return STAR_STATUS_BAD_ARGUMENT;
    memset(&q, 0, sizeof(q));
    q.flags = query_flags;
    len = strlen(ascii_image_name);
    if (len > STAR_NTOS_NAME_BYTES) len = STAR_NTOS_NAME_BYTES;
    memcpy(q.name, ascii_image_name, len);
    q.name_len = (uint32_t)len;
    return star_ntos_find_process(&q, out);
}

STAR_INLINE uint64_t star_ntos_initialize(const StarNtosLayout *layout,
                                          StarNtosTracking *out) {
    if (!layout || !out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(
        STAR_CMD_NTOS_INITIALIZE, out, sizeof(*out), layout, sizeof(*layout), 0);
}

STAR_INLINE uint64_t star_ntos_track(uint64_t max_distinct_processes,
                                     StarNtosTracking *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(
        STAR_CMD_NTOS_TRACK, out, sizeof(*out), NULL, 0, max_distinct_processes);
}

STAR_INLINE uint64_t star_ntos_untrack(StarNtosTracking *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_NTOS_UNTRACK, out, sizeof(*out), NULL, 0, 0);
}

/**
 * Reads `StarNtosDump` (~32.9 KiB): CR3-tracked process table (requires
 * `star_ntos_track` to populate). Allocate `out` on heap/static storage.
 */
STAR_INLINE uint64_t star_ntos_dump(StarNtosDump *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_NTOS_DUMP, out, sizeof(*out), NULL, 0, 0);
}

/**
 * Enumerates live Windows processes from `ActiveProcessLinks` on demand with
 * zero persistent CR3-intercept overhead (`out` ~68 KiB: allocate on heap/static).
 */
STAR_INLINE uint64_t star_ntos_list_processes(StarNtosProcessList *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_NTOS_LIST_PROCESSES, out, sizeof(*out), NULL, 0, 0);
}

/* -------------------------------------------------------------------------- */
/*  Diagnostic Dumps & Control API                                            */
/* -------------------------------------------------------------------------- */

STAR_INLINE uint64_t star_machine_dump(StarMachineDump *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_MACHINE_DUMP, out, sizeof(*out), NULL, 0, 0);
}

STAR_INLINE uint64_t star_vtpm_dump(StarVtpmDump *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_VTPM_DUMP, out, sizeof(*out), NULL, 0, 0);
}

STAR_INLINE uint64_t star_nested_dump(StarNestedDump *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_NESTED_DUMP, out, sizeof(*out), NULL, 0, 0);
}

/** Reads `StarApicDump` (~9 KiB): allocate `out` on heap/static storage. */
STAR_INLINE uint64_t star_apic_dump(StarApicDump *out) {
    if (!out) return STAR_STATUS_BAD_ARGUMENT;
    memset(out, 0, sizeof(*out));
    return star_issue_buffer(STAR_CMD_APIC_DUMP, out, sizeof(*out), NULL, 0, 0);
}

/** Triggers controlled hypervisor stop (only permitted when trusted-guest && !no-crash). */
STAR_INLINE uint64_t star_stop(void) {
    return star_issue_buffer(STAR_CMD_STOP, NULL, 0, NULL, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif /* STAR_HV_API_H */
