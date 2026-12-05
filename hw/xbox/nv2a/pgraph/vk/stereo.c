/* Vulkan stereo state. SPDX-License-Identifier: LGPL-2.0-or-later */
#include "renderer.h"

void pgraph_vk_stereo_image_failed(PGRAPHState *pg, const char *resource,
                                   VkResult result,
                                   const VkImageCreateInfo *image)
{
    PGRAPHVkState *r = pg->vk_renderer_state;
    const char *error;
    switch (result) {
    case VK_ERROR_OUT_OF_DEVICE_MEMORY:
        error = "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        break;
    case VK_ERROR_OUT_OF_HOST_MEMORY:
        error = "VK_ERROR_OUT_OF_HOST_MEMORY";
        break;
    case VK_ERROR_FORMAT_NOT_SUPPORTED:
        error = "VK_ERROR_FORMAT_NOT_SUPPORTED";
        break;
    case VK_ERROR_DEVICE_LOST:
        error = "VK_ERROR_DEVICE_LOST";
        break;
    default:
        error = "Vulkan image creation error";
        break;
    }
    g_autofree char *reason = g_strdup_printf(
        "Failed to create stereo %s: %s (%d), %ux%ux%u, %u layers, "
        "%u mip levels, format=%d. Falling back to mono. "
        "Try a lower resolution scale and restart xemu to retry stereo.",
        resource, error, result, image->extent.width, image->extent.height,
        image->extent.depth, image->arrayLayers, image->mipLevels, image->format);
    xemu_stereo_set_available(false, reason);
    r->stereo_allocation_failed = true;

    const VkPhysicalDeviceMemoryProperties *props;
    vmaGetMemoryProperties(r->allocator, &props);
    VmaBudget budgets[VK_MAX_MEMORY_HEAPS];
    vmaGetHeapBudgets(r->allocator, budgets);
    for (uint32_t i = 0; i < props->memoryHeapCount; i++) {
        fprintf(stderr,
                "stereo: memory heap %u: usage=%" PRIu64 ", budget=%" PRIu64
                ", allocated=%" PRIu64 " bytes\n",
                i, (uint64_t)budgets[i].usage, (uint64_t)budgets[i].budget,
                (uint64_t)budgets[i].statistics.allocationBytes);
    }
}

void pgraph_vk_stereo_update(PGRAPHState *pg)
{
    PGRAPHVkState *r = pg->vk_renderer_state;
    XemuStereoSettings next = xemu_stereo_get();
    bool enabled = r->supports_stereo && xemu_stereo_available() && next.mode;
    if (enabled != r->stereo_enabled ||
        next.generation != r->stereo.generation) {
        fprintf(stderr,
                "stereo: mode=%d, rendering=%s, separation=%g, convergence=%g, "
                "dominant_eye=%d, swap_eyes=%d, downsampling=%d\n",
                next.mode, enabled ? "stereo" : "mono", next.separation,
                next.convergence, next.dominant_eye, next.swap_eyes,
                next.downsampling);
    }
    if (enabled != r->stereo_enabled ||
        (enabled && next.shadow_map_depth != r->stereo.shadow_map_depth)) {
        NV2AState *d = container_of(pg, NV2AState, pgraph);
        pgraph_vk_finish(pg, VK_FINISH_REASON_FLUSH);
        /* Downloads use the left image. New surfaces upload that image to both
         * eyes, including targets that the guest does not clear every frame. */
        pgraph_vk_surface_flush(d);
        r->stereo_enabled = enabled;
        pgraph_vk_mark_textures_possibly_dirty(d, 0,
                                               memory_region_size(d->vram));
        for (int i = 0; i < NV2A_MAX_TEXTURES; i++) {
            pg->texture_dirty[i] = true;
        }
        pgraph_mark_all_state_dirty(pg);
    }
    if (next.generation != r->stereo.generation) {
        pg->shader_uniform_inputs_dirty = true;
    }
    if (next.mono_reflections != r->stereo.mono_reflections) {
        for (int i = 0; i < NV2A_MAX_TEXTURES; i++) {
            pg->texture_dirty[i] = true;
        }
    }
    r->stereo = next;
    r->stereo_allocation_failed = false;
}
