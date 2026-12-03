/* Vulkan stereo state. SPDX-License-Identifier: LGPL-2.0-or-later */
#include "renderer.h"

void pgraph_vk_stereo_update(PGRAPHState *pg)
{
    PGRAPHVkState *r = pg->vk_renderer_state;
    XemuStereoSettings next = xemu_stereo_get();
    bool enabled = r->supports_stereo && xemu_stereo_available() && next.mode;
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
