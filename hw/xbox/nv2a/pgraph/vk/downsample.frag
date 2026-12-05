// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(binding = 0) uniform sampler2D tex;
layout(push_constant, std430) uniform PushConstants
{
    ivec2 output_size;
    int method;
    int eyes;
    bool top_bottom;
};
layout(location = 0) out vec4 out_Color;

vec4 fetch_pixel(ivec2 p, ivec2 lo, ivec2 hi)
{
    return texelFetch(tex, clamp(p, lo, hi), 0);
}

void main()
{
    ivec2 source_size = textureSize(tex, 0);
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int axis = top_bottom ? 1 : 0;
    int eye = pixel[axis] / (output_size[axis] / eyes);
    ivec2 lo = ivec2(0);
    ivec2 hi = source_size - 1;
    lo[axis] = eye * (source_size[axis] / eyes);
    hi[axis] = (eye + 1) * (source_size[axis] / eyes) - 1;
    vec2 ratio = vec2(source_size) / vec2(output_size);
    vec2 center = (vec2(pixel) + 0.5) * ratio;
    if (method == 2) {
        // Keep exact center ties stable at integer reduction factors.
        out_Color = fetch_pixel(
            ((2 * pixel + 1) * source_size) / (2 * output_size), lo, hi);
    } else if (method == 3) {
        vec2 p = center - 0.5;
        ivec2 base = ivec2(floor(p));
        vec2 f = fract(p);
        out_Color = mix(mix(fetch_pixel(base, lo, hi),
                            fetch_pixel(base + ivec2(1, 0), lo, hi), f.x),
                        mix(fetch_pixel(base + ivec2(0, 1), lo, hi),
                            fetch_pixel(base + ivec2(1, 1), lo, hi), f.x),
                        f.y);
    } else {
        vec2 start = vec2(pixel) * ratio;
        vec2 end = vec2(pixel + 1) * ratio;
        vec4 sum = vec4(0);
        for (int y = int(floor(start.y)); y < int(ceil(end.y)); y++) {
            for (int x = int(floor(start.x)); x < int(ceil(end.x)); x++) {
                vec2 overlap = max(vec2(0), min(end, vec2(x + 1, y + 1)) -
                                                max(start, vec2(x, y)));
                sum += fetch_pixel(ivec2(x, y), lo, hi) * overlap.x * overlap.y;
            }
        }
        out_Color = sum / (ratio.x * ratio.y);
    }
}
