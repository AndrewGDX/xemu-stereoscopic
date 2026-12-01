/* SPDX-License-Identifier: GPL-2.0-or-later
 * Standalone geometry fixture using the public nxdk pbkit interfaces.
 */
#include <hal/debug.h>
#include <hal/video.h>
#include <pbkit/pbkit.h>
#include <stdint.h>
#include <string.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

#define FIELD(mask, value) (((value) << __builtin_ctz(mask)) & (mask))

typedef struct Vertex {
    float position[4];
    float color[4];
} Vertex;

static const uint32_t vertex_program[] = {
#include "vs.inl"
};

static void shader(void)
{
    uint32_t *p = pb_begin();
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_START, 0);
    p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
                 FIELD(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE,
                       NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM) |
                     FIELD(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE,
                           NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_CXT_WRITE_EN, 0);
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_LOAD, 0);
    pb_end(p);
    for (unsigned instruction = 0; instruction < sizeof(vertex_program) / 16;
         instruction++) {
        p = pb_begin();
        pb_push(p++, NV097_SET_TRANSFORM_PROGRAM, 4);
        memcpy(p, vertex_program + instruction * 4, 16);
        pb_end(p + 4);
    }
    p = pb_begin();
#include "ps.inl"
    pb_end(p);
}

static void rectangle(Vertex *out, float x, float y, float w, float r, float g,
                      float b)
{
    static const float corners[6][2] = {
        { -1, -1 }, { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { 1, -1 },
    };
    for (unsigned i = 0; i < 6; i++) {
        out[i] = (Vertex){ { x + corners[i][0] * 0.08f,
                             y + corners[i][1] * 0.25f, 0.5f, w },
                           { r, g, b, 1 } };
    }
}

int main(void)
{
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
    int status = pb_init();
    if (status) {
        debugPrint("pb_init: %d\n", status);
        return status;
    }
    Vertex *vertices =
        MmAllocateContiguousMemoryEx(24 * sizeof(Vertex), 0, 0x3ffb000, 0,
                                     PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!vertices) {
        pb_kill();
        return 1;
    }
    rectangle(vertices, -0.6f, 0.3f, 0.2f, 1, 0, 0);
    rectangle(vertices + 6, 0, 0.3f, 1, 0, 1, 0);
    rectangle(vertices + 12, 0.6f, 0.3f, 4, 0, 0, 1);
    rectangle(vertices + 18, 0, -0.5f, 0.01f, 1, 1, 0);
    pb_show_front_screen();
    for (;;) {
        pb_wait_for_vbl();
        pb_reset();
        pb_target_back_buffer();
        pb_erase_depth_stencil_buffer(0, 0, 640, 480);
        pb_fill(0, 0, 640, 480, 0xff202020);
        shader();
        uint32_t *p = pb_begin();
        pb_push(p++, NV097_SET_VERTEX_DATA_ARRAY_FORMAT, 16);
        for (unsigned i = 0; i < 16; i++) {
            *p++ = NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F;
        }
        const unsigned indices[] = { 0, 3 };
        for (unsigned i = 0; i < 2; i++) {
            unsigned index = indices[i];
            p = pb_push1(p, NV097_SET_VERTEX_DATA_ARRAY_FORMAT + index * 4,
                         FIELD(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE,
                               NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F) |
                             FIELD(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_SIZE, 4) |
                             FIELD(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_STRIDE,
                                   sizeof(Vertex)));
            p = pb_push1(p, NV097_SET_VERTEX_DATA_ARRAY_OFFSET + index * 4,
                         ((uint32_t)vertices + i * 16) & 0x03ffffff);
        }
        p = pb_push1(p, NV097_SET_DEPTH_TEST_ENABLE, 1);
        p = pb_push1(p, NV097_SET_DEPTH_MASK, 1);
        p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_TRIANGLES);
        p = pb_push1(p, NV097_DRAW_ARRAYS, FIELD(NV097_DRAW_ARRAYS_COUNT, 23));
        p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
        pb_end(p);
        pb_erase_text_screen();
        pb_print("Stereo test: red W=.2, green W=1, blue W=4, yellow W=.01\n");
        pb_draw_text_screen();
        while (pb_busy()) {
        }
        while (pb_finished()) {
        }
    }
}
