#include "arch/acpi.h"
#include "arch/fb.h"
#include "arch/smp.h"
#include "arch/time.h"
#include "common/log.h"
#include "common/panic.h"
#include "config/config.h"
#include "dev/acpi.h"
#include "dev/disk.h"
#include "dev/dtb.h"
#include "dev/virtio/virtio_blk.h"
#include "fs/fat.h"
#include "fs/vfs.h"
#include "graphics/draw.h"
#include "lib/macros.h"
#include "memory/heap.h"
#include "memory/pmm.h"
#include "protocol/protocol.h"
#include "ui/menu.h"
#include "ui/screen.h"

#ifdef __UEFI
#include "arch/uefi/disk.h"
#endif

#ifdef __ARCH_X86_64
#include "arch/x86_64/bios/disk.h"
#include "arch/x86_64/smp.h"
#endif

#include <stddef.h>

#define VERSION_MAJOR 4
#define VERSION_MINOR 0

#ifdef __BUILD_DEBUG
#define VERSION_TAG " (debug)"
#else
#define VERSION_TAG ""
#endif

#define VERSION_STRING "Tartarus v" MACROS_STRINGIFY(VERSION_MAJOR) "." MACROS_STRINGIFY(VERSION_MINOR) VERSION_TAG

static size_t boot_menu(fb_t *fb) {
    const char **names = heap_alloc(g_config.boot_entry_count * sizeof(const char *));
    for(size_t i = 0; i < g_config.boot_entry_count; i++) names[i] = g_config.boot_entries[i].name;

    screen_t *screen = screen_fb_create(fb);
    menu_t menu = {.title = VERSION_STRING, .items = names, .item_count = g_config.boot_entry_count, .default_item = g_config_selected_entry, .timeout = g_config.timeout};
    size_t selected = menu_run(screen, &menu);
    screen_fb_destroy(screen);
    heap_free(names);

    draw_fill_rect(fb, 0, 0, fb->width, fb->height, 0x000000);
    return selected;
}

[[noreturn]] void core() {
    log(LOG_LEVEL_INFO, "%s", VERSION_STRING);

    for(size_t i = 0; i < g_pmm_map_size; i++) {
        log(LOG_LEVEL_DEBUG, "pmm_map[%zu] = { base: %#" LOGFMT_X64 ", length: %#" LOGFMT_X64 ", type: %u }", i, g_pmm_map[i].base, g_pmm_map[i].length, g_pmm_map[i].type);
    }
    log(LOG_LEVEL_INFO, "Loaded physical memory map (%zu entries)", g_pmm_map_size);

#ifdef __ARCH_X86_64
    g_x86_64_smp_reserved_init_page = pmm_alloc(PMM_AREA_LOWMEM, 1);
#endif

    // ACPI init
    g_rsdp = arch_acpi_find_rsdp();

    // Time init
    arch_time_initialize();

    // Discover disks
#ifdef __PLATFORM_X86_64_BIOS
    x86_64_bios_disk_initialize();
#endif
#ifdef __UEFI
    uefi_disk_initialize();
#else
    dtb_init_devices();
    virtio_blk_initialize();
#endif

    if(g_disks == nullptr) panic("Failed to find usable block devices");

    int disk_count = 0;
    for(disk_t *disk = g_disks; disk != nullptr; disk = disk->next) disk_count++;
    log(LOG_LEVEL_INFO, "Initialized %i disks", disk_count);

    // Load config
    vfs_node_t *config_node = nullptr;
    for(disk_t *disk = g_disks; disk != nullptr; disk = disk->next) {
        for(disk_part_t *partition = disk->partitions; partition != nullptr; partition = partition->next) {
            vfs_t *fat_fs = fat_initialize(partition);
            if(fat_fs == nullptr) continue;
            vfs_node_t *node = vfs_lookup(fat_fs, "/tartarus.cfg");
            if(node == nullptr) continue;
            config_node = node;
        }
    }
    if(config_node == nullptr) panic("could not locate a config file");

    size_t config_size = config_node->ops->get_size(config_node);
    char *buffer_data = heap_alloc(config_size);
    if(config_node->ops->read(config_node, buffer_data, 0, config_size) != config_size) panic("failed to read config");
    config_load(buffer_data, config_size);
    heap_free(buffer_data);

    log(LOG_LEVEL_INFO, "Config loaded (%u:%u)", config_node->vfs->partition->disk->id, config_node->vfs->partition->id);

    // Acquire framebuffer
    size_t fbw = g_config.framebuffer_width;
    size_t fbh = g_config.framebuffer_height;
    log(LOG_LEVEL_INFO, "Requesting framebuffer for resolution %zux%zu", fbw, fbh);

    fb_t *fb = nullptr;
    if((fb = arch_fb_acquire(fbw, fbh, g_config.framebuffer_strict_rgb))) {
        log(LOG_LEVEL_INFO, "Got framebuffer with resolution %ux%u", fb->width, fb->height);
    } else {
        log(LOG_LEVEL_WARN, "Failed to acquire framebuffer");
    }

    // Boot menu
    if(g_config.timeout != 0) {
        if(fb != nullptr) {
            g_config_selected_entry = boot_menu(fb);
        } else {
            log(LOG_LEVEL_INFO, "Skipping boot menu, no framebuffer available");
        }
    }
    log(LOG_LEVEL_INFO, "Booting entry `%s`", g_config.boot_entries[g_config_selected_entry].name);

    // Find kernel
    const char *kernel_path = g_config.boot_entries[g_config_selected_entry].kernel;
    vfs_node_t *kernel_node = vfs_lookup(config_node->vfs, kernel_path);
    if(kernel_node == nullptr) panic("kernel not present at \"%s\"", kernel_path);

    // Handoff to protocol
    switch(g_config.boot_entries[g_config_selected_entry].protocol) {
        case PROTOCOL_TARTARUS: protocol_tartarus(&g_config.boot_entries[g_config_selected_entry].protocol_tartarus, kernel_node, fb); break;
    }

    __builtin_unreachable();
}
