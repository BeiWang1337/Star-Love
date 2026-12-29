#include "api.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
            return 1;                                                         \
        }                                                                     \
    } while (0)

static void test_magic_bytes(uint64_t magic, const char *ascii8) {
    if (memcmp(&magic, ascii8, 8) != 0) {
        fprintf(stderr, "FAIL: magic 0x%016llx != \"%s\"\n",
                (unsigned long long)magic, ascii8);
        exit(1);
    }
}

int main(void) {
    /* 1. Verify command word encoding & custom selector macro */
    CHECK(STAR_HV_SELECTOR_4CC('S', 'T', 'A', 'R') == 0x53544152u, "4CC STAR");
    CHECK(STAR_HV_SELECTOR_4CC('X', '9', 'K', '2') == 0x58394B32u, "4CC X9K2");
    CHECK(STAR_CMD_WORD(STAR_CMD_APIC_DUMP) ==
              ((0x53544152ULL << 32) | (19ULL << 16) | 1ULL),
          "APIC_DUMP command word");
    CHECK(STAR_CMD_WORD(STAR_CMD_READ_GVA_CHAIN) ==
              ((0x53544152ULL << 32) | (19ULL << 16) | 21ULL),
          "READ_GVA_CHAIN command word");
    CHECK(STAR_CMD_WORD(STAR_CMD_WALK_GVA) ==
              ((0x53544152ULL << 32) | (19ULL << 16) | 22ULL),
          "WALK_GVA command word");
    CHECK(STAR_CMD_WORD(STAR_CMD_NTOS_LIST_PROCESSES) ==
              ((0x53544152ULL << 32) | (19ULL << 16) | 23ULL),
          "NTOS_LIST_PROCESSES command word");

    /* 2. Verify alignment rules required by Star-HV decoder (8 bytes) */
    CHECK(STAR_ALIGNOF(StarDumpHeader) == 8, "StarDumpHeader align");
    CHECK(STAR_ALIGNOF(StarBatchReadItem) == 8, "StarBatchReadItem align");
    CHECK(STAR_ALIGNOF(StarChainReadSpec) == 8, "StarChainReadSpec align");
    CHECK(STAR_ALIGNOF(StarInjectBlock) == 8, "StarInjectBlock align");
    CHECK(STAR_ALIGNOF(StarInjectBlockSmall) == 8, "StarInjectBlockSmall align");
    CHECK(STAR_ALIGNOF(StarNtosLayout) == 8, "StarNtosLayout align");
    CHECK(STAR_ALIGNOF(StarNtosProcessQuery) == 8, "StarNtosProcessQuery align");
    CHECK(STAR_ALIGNOF(StarNtosFoundProcess) == 8, "StarNtosFoundProcess align");
    CHECK(STAR_ALIGNOF(StarNtosProcessEntry) == 8, "StarNtosProcessEntry align");
    CHECK(STAR_ALIGNOF(StarNtosProcessList) == 8, "StarNtosProcessList align");
    CHECK(STAR_ALIGNOF(StarGvaWalkQuery) == 8, "StarGvaWalkQuery align");
    CHECK(STAR_ALIGNOF(StarGvaWalkLevel) == 8, "StarGvaWalkLevel align");
    CHECK(STAR_ALIGNOF(StarGvaWalk) == 8, "StarGvaWalk align");
    CHECK(STAR_ALIGNOF(StarXhciList) == 8, "StarXhciList align");
    CHECK(STAR_ALIGNOF(StarXhciDump) == 8, "StarXhciDump align");
    CHECK(STAR_ALIGNOF(StarMachineDump) == 8, "StarMachineDump align");
    CHECK(STAR_ALIGNOF(StarVtpmDump) == 8, "StarVtpmDump align");
    CHECK(STAR_ALIGNOF(StarNestedDump) == 8, "StarNestedDump align");
    CHECK(STAR_ALIGNOF(StarApicDump) == 8, "StarApicDump align");

    /* 3. Verify exact wire sizes against Rust `crates/hypercall` assertions */
    CHECK(sizeof(StarDumpHeader) == 40, "StarDumpHeader size");
    CHECK(sizeof(StarBatchReadItem) == 32, "StarBatchReadItem size");
    CHECK(sizeof(StarChainReadSpec) == 144, "StarChainReadSpec size");
    CHECK(sizeof(StarMouseRecord) == 112, "StarMouseRecord size");
    CHECK(sizeof(StarInjectEvent) == 40, "StarInjectEvent size");
    CHECK(sizeof(StarInjectBlock) == 20488, "StarInjectBlock size");
    CHECK(sizeof(StarInjectBlockSmall) == 88, "StarInjectBlockSmall size");
    CHECK(sizeof(StarInjectResult) == 560, "StarInjectResult size");
    CHECK(sizeof(StarControllerRecord) == 48, "StarControllerRecord size");
    CHECK(sizeof(StarDeviceRecord) == 436, "StarDeviceRecord size");
    CHECK(sizeof(StarInterfaceRecord) == 32, "StarInterfaceRecord size");
    CHECK(sizeof(StarEndpointRecord) == 40, "StarEndpointRecord size");
    CHECK(sizeof(StarControllerDump) == 1384, "StarControllerDump size");
    CHECK(sizeof(StarXhciList) == 23360, "StarXhciList size");
    CHECK(sizeof(StarXhciDump) == 11192, "StarXhciDump size");
    CHECK(sizeof(StarNtosLayout) == 24, "StarNtosLayout size");
    CHECK(sizeof(StarNtosTracking) == 48, "StarNtosTracking size");
    CHECK(sizeof(StarNtosProcessQuery) == 80, "StarNtosProcessQuery size");
    CHECK(sizeof(StarNtosFoundProcess) == 216, "StarNtosFoundProcess size");
    CHECK(sizeof(StarNtosProcessEntry) == 136, "StarNtosProcessEntry size");
    CHECK(sizeof(StarNtosProcessList) == 69696, "StarNtosProcessList size");
    CHECK(sizeof(StarGvaWalkQuery) == 24, "StarGvaWalkQuery size");
    CHECK(sizeof(StarGvaWalkLevel) == 24, "StarGvaWalkLevel size");
    CHECK(sizeof(StarGvaWalk) == 248, "StarGvaWalk size");
    CHECK(sizeof(StarNtosState) == 152, "StarNtosState size");
    CHECK(sizeof(StarNtosProcess) == 64, "StarNtosProcess size");
    CHECK(sizeof(StarNtosDump) == 32960, "StarNtosDump size");
    CHECK(sizeof(StarMachineDump) == 2432, "StarMachineDump size");
    CHECK(sizeof(StarVtpmDump) == 536, "StarVtpmDump size");
    CHECK(sizeof(StarNestedDump) == 1912, "StarNestedDump size");
    CHECK(sizeof(StarApicDump) == 9048, "StarApicDump size");

    /* 4. Verify little-endian ASCII magic constants */
    test_magic_bytes(STAR_MAGIC_APIC_DUMP, "STARAPIC");
    test_magic_bytes(STAR_MAGIC_NESTED_DUMP, "STARNEST");
    test_magic_bytes(STAR_MAGIC_MACHINE_DUMP, "STARMACH");
    test_magic_bytes(STAR_MAGIC_VTPM_DUMP, "STARVTPM");
    test_magic_bytes(STAR_MAGIC_XHCI_LIST, "STARXLST");
    test_magic_bytes(STAR_MAGIC_XHCI_INJECT, "STARXRES");
    test_magic_bytes(STAR_MAGIC_XHCI_DUMP, "STARXDMP");
    test_magic_bytes(STAR_MAGIC_NTOS_TRACKING, "STARNTOT");
    test_magic_bytes(STAR_MAGIC_NTOS_DUMP, "STARNTOS");
    test_magic_bytes(STAR_MAGIC_NTOS_FOUND, "STARNTOF");
    test_magic_bytes(STAR_MAGIC_NTOS_LIST, "STARNTOL");
    test_magic_bytes(STAR_MAGIC_GVA_WALK, "STARWALK");

    /* 4b. Verify WalkDiag decoding & level-aware skip stride */
    {
        uint64_t pd_zero = (uint64_t)STAR_WALK_REASON_ZERO_ENTRY |
                           ((uint64_t)STAR_WALK_LEVEL_PD << 8);
        CHECK(star_diag_reason(pd_zero) == STAR_WALK_REASON_ZERO_ENTRY, "diag reason");
        CHECK(star_diag_level(pd_zero) == STAR_WALK_LEVEL_PD, "diag level");
        CHECK(star_diag_skip_stride(pd_zero) == (1ULL << 21), "PD skip stride 2 MiB");
        CHECK(star_diag_bytes_to_next(pd_zero, 0x140001000ULL) == ((1ULL << 21) - 0x1000ULL),
              "PD skip bytes to next 2 MiB boundary");
    }

    /* 5. Verify header validator & mouse selector helper */
    {
        StarDumpHeader hdr;
        memset(&hdr, 0, sizeof(hdr));
        CHECK(star_validate_header(&hdr, STAR_MAGIC_XHCI_LIST, sizeof(StarXhciList)) == -1,
              "unwritten magic rejected");
        hdr.magic = STAR_MAGIC_XHCI_LIST;
        hdr.version = STAR_HV_ABI_VERSION;
        hdr.bytes = sizeof(StarXhciList);
        CHECK(star_validate_header(&hdr, STAR_MAGIC_XHCI_LIST, sizeof(StarXhciList)) == 0,
              "valid header accepted");
        hdr.version = STAR_HV_ABI_VERSION - 1;
        CHECK(star_validate_header(&hdr, STAR_MAGIC_XHCI_LIST, sizeof(StarXhciList)) == -2,
              "stale version rejected");
    }

    {
        StarXhciList *list = (StarXhciList *)calloc(1, sizeof(StarXhciList));
        StarMouseRecord best;
        CHECK(list != NULL, "calloc StarXhciList");
        list->header.magic = STAR_MAGIC_XHCI_LIST;
        list->header.present = STAR_XHCI_PRESENT_LAYER;
        list->header.version = STAR_HV_ABI_VERSION;
        list->header.bytes = sizeof(StarXhciList);

        list->device_count = 1;
        list->devices[0].controller = 0;
        list->devices[0].slot = 2;
        list->devices[0].vendor = 0x373Bu;
        list->devices[0].product = 0x1155u;

        /* Interface 0.0 is boot keyboard (030101), interface 0.1 is boot mouse (030102) */
        list->interface_count = 2;
        list->interfaces[0].controller = 0;
        list->interfaces[0].slot = 2;
        list->interfaces[0].number = 0;
        list->interfaces[0].class_code = 0x030101u;

        list->interfaces[1].controller = 0;
        list->interfaces[1].slot = 2;
        list->interfaces[1].number = 1;
        list->interfaces[1].class_code = 0x030102u;

        list->count = 2;
        list->mice[0].place = 1;
        list->mice[0].generation = 1;
        list->mice[0].controller = 0;
        list->mice[0].slot = 2;
        list->mice[0].interface_number = 0; /* keyboard aux */
        list->mice[0].flags = STAR_MOUSE_FLAG_ATTACHED | STAR_MOUSE_FLAG_INJECTABLE | STAR_MOUSE_FLAG_REPORT_PROTOCOL;

        list->mice[1].place = 0;
        list->mice[1].generation = 3;
        list->mice[1].controller = 0;
        list->mice[1].slot = 2;
        list->mice[1].interface_number = 1; /* real mouse */
        list->mice[1].flags = STAR_MOUSE_FLAG_ATTACHED | STAR_MOUSE_FLAG_INJECTABLE | STAR_MOUSE_FLAG_REPORT_PROTOCOL;

        CHECK(star_mouse_find_best(list, &best), "find best mouse");
        CHECK(best.place == 0 && best.generation == 3, "prefers non-keyboard interface mouse");
        {
            const StarDeviceRecord *dev = NULL;
            const StarInterfaceRecord *ifc = NULL;
            star_mouse_owner_info(list, &best, &dev, &ifc);
            CHECK(dev != NULL && dev->vendor == 0x373Bu && dev->product == 0x1155u, "owner device matched");
            CHECK(ifc != NULL && ifc->class_code == 0x030102u, "owner interface matched");
        }
        free(list);
    }

    /* 6. Verify page touch helpers do not crash and zero-initialize */
    {
        uint8_t *buf = (uint8_t *)malloc(0x2500);
        CHECK(buf != NULL, "malloc");
        star_touch_writable(buf, 0x2500);
        CHECK(buf[0] == 0 && buf[0x1000] == 0 && buf[0x24FF] == 0, "writable touch zeroed");
        buf[0] = 0xAB;
        buf[0x24FF] = 0xCD;
        star_touch_preserve_writable(buf, 0x2500);
        CHECK(buf[0] == 0xAB && buf[0x24FF] == 0xCD, "preserve touch kept data");
        star_touch_readable(buf, 0x2500);
        free(buf);
    }

    /* 7. On MSVC/Windows, verify SEH safe probe returns clean bool without crashing */
#if defined(_MSC_VER) && defined(_WIN32)
    {
        bool present = star_probe_seh();
        printf("MSVC SEH probe result: %s\n", present ? "Star-HV active" : "not under Star-HV (#UD caught cleanly)");
    }
#endif

    printf("ALL ABI CHECKS PASSED (VERSION=%u, SELECTOR=0x%08X)\n",
           STAR_HV_ABI_VERSION, (unsigned)STAR_HV_SELECTOR);
    return 0;
}
