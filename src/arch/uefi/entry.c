#include "arch/cpu.h"
#include "common/log.h"
#include "common/panic.h"
#include "core.h"
#include "dev/dtb.h"
#include "efi/efierr.h"
#include "lib/mem.h"
#include "memory/pmm.h"

#include "arch/uefi/uefi.h"

#ifdef __ARCH_RISCV64
#include "arch/riscv64/cpu.h"
#include "arch/riscv64/sbi.h"

#include <efi/protocol/riscv/efiboot.h>
#endif

#if defined(__ARCH_X86_64) && defined(__BUILD_DEBUG)
static void qemu_debug_log(char ch) {
    asm volatile("outb %0, %1" : : "a"(ch), "Nd"(0xE9));
}

static log_sink_t g_qemu_debug_sink = {.level = LOG_LEVEL_DEBUG, .char_out = qemu_debug_log};
#endif

#define PAGES_RESERVED_FOR_UEFI 64

[[noreturn]] EFI_STATUS efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table) {
    g_uefi_system_table = system_table;
    g_uefi_image_handle = image_handle;

#if defined(__ARCH_X86_64) && defined(__BUILD_DEBUG)
    qemu_debug_log('\n');
    log_sink_add(&g_qemu_debug_sink);
#endif
#if defined(__ARCH_RISCV64) && defined(__BUILD_DEBUG)
    static log_sink_t g_sbi_putchar_sink = {.level = LOG_LEVEL_DEBUG, .char_out = riscv64_sbi_legacy_putc};
    log_sink_add(&g_sbi_putchar_sink);
#else
    log_sink_add(&g_uefi_log_sink);
#endif

#if defined(__ARCH_RISCV64)
    EFI_GUID riscv_boot_guid = RISCV_EFI_BOOT_PROTOCOL_GUID;

    RISCV_EFI_BOOT_PROTOCOL *p = nullptr;
    EFI_STATUS s = system_table->BootServices->LocateProtocol(&riscv_boot_guid, nullptr, (void **) &p);
    if(s != EFI_SUCCESS) panic("Failed to locate RISCV_EFI_BOOT_PROTOCOL");
    UINTN hartid;
    if(p->GetBootHartId(p, &hartid) != EFI_SUCCESS) panic("Failed to get boot hart id");

    g_riscv64_cpu_bsp_hart_id = hartid;
#endif

    arch_cpu_init();

    // Initialize physical memory
    UINTN map_size = 0;
    EFI_MEMORY_DESCRIPTOR *map = nullptr;
    UINTN map_key;
    UINTN descriptor_size;
    UINT32 descriptor_version;
    EFI_STATUS status = system_table->BootServices->GetMemoryMap(&map_size, map, &map_key, &descriptor_size, &descriptor_version);
    if(status == EFI_BUFFER_TOO_SMALL) {
        map_size += descriptor_size * 6;
        status = system_table->BootServices->AllocatePool(EfiBootServicesData, map_size, (void **) &map);
        if(EFI_ERROR(status)) panic("unable to allocate pool for UEFI memory map");
        status = system_table->BootServices->GetMemoryMap(&map_size, map, &map_key, &descriptor_size, &descriptor_version);
        if(EFI_ERROR(status)) panic("unable retrieve the UEFI memory map");
    }

    size_t reserved_for_uefi = 0;
    for(UINTN i = 0; i < map_size; i += descriptor_size) {
        EFI_MEMORY_DESCRIPTOR *entry = (EFI_MEMORY_DESCRIPTOR *) ((uintptr_t) map + i);
        pmm_map_type_t type;
        switch(entry->Type) {
            case EfiConventionalMemory:      type = PMM_MAP_TYPE_FREE; break;
            case EfiBootServicesCode:
            case EfiBootServicesData:        type = PMM_MAP_TYPE_EFI_RECLAIMABLE; break;
            case EfiACPIReclaimMemory:       type = PMM_MAP_TYPE_ACPI_RECLAIMABLE; break;
            case EfiACPIMemoryNVS:           type = PMM_MAP_TYPE_ACPI_NVS; break;
            case EfiLoaderCode:
            case EfiLoaderData:              type = PMM_MAP_TYPE_ALLOCATED; break;
            case EfiRuntimeServicesCode:
            case EfiRuntimeServicesData:
            case EfiUnusableMemory:
            case EfiMemoryMappedIO:
            case EfiMemoryMappedIOPortSpace:
            case EfiPalCode:
            case EfiMaxMemoryType:
            case EfiReservedMemoryType:
            default:                         type = PMM_MAP_TYPE_RESERVED; break;
        }

        if(type == PMM_MAP_TYPE_FREE) {
            size_t reserve = PAGES_RESERVED_FOR_UEFI - reserved_for_uefi;
            if(entry->NumberOfPages < reserve) reserve = entry->NumberOfPages;
            if(reserve > 0) {
                pmm_map_add(entry->PhysicalStart, reserve * PMM_GRANULARITY, PMM_MAP_TYPE_EFI_RECLAIMABLE);
                reserved_for_uefi += reserve;
                if(reserve == entry->NumberOfPages) continue;
            }

            EFI_PHYSICAL_ADDRESS start_address = entry->PhysicalStart + reserve * PMM_GRANULARITY;
            UINTN pages = entry->NumberOfPages - reserve;

            EFI_PHYSICAL_ADDRESS address = start_address;
            status = system_table->BootServices->AllocatePages(AllocateAddress, EfiLoaderData, pages, &address);
            if(!EFI_ERROR(status)) {
                pmm_map_add(start_address, pages * PMM_GRANULARITY, PMM_MAP_TYPE_FREE);
                continue;
            }

            for(EFI_PHYSICAL_ADDRESS j = start_address; j < start_address + pages * PMM_GRANULARITY; j += PMM_GRANULARITY) {
                address = j;
                status = system_table->BootServices->AllocatePages(AllocateAddress, EfiLoaderData, 1, &address);
                if(EFI_ERROR(status)) continue;
                pmm_map_add(j, PMM_GRANULARITY, PMM_MAP_TYPE_FREE);
            }
            continue;
        }

        pmm_map_add(entry->PhysicalStart, entry->NumberOfPages * PMM_GRANULARITY, type);
    }

#ifndef __ARCH_X86_64
    // Check for DTB
    EFI_GUID dtb_guid = EFI_DTB_TABLE_GUID;
    for(UINTN i = 0; i < g_uefi_system_table->NumberOfTableEntries; i++) {
        EFI_CONFIGURATION_TABLE *table = &g_uefi_system_table->ConfigurationTable[i];

        if(uefi_compare_guid(&table->VendorGuid, &dtb_guid)) {
            dtb_init(table->VendorTable);
            break;
        }
    }
#endif

    core();
    __builtin_unreachable();
}
