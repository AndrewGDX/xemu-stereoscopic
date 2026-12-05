// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(binding = 0) uniform sampler2D tex;
layout(binding = 1) uniform sampler2D pvideo_tex;
layout(push_constant, std430) uniform PushConstants
{
    float line_offset;
    vec2 display_size;
    bool pvideo_enable;
    vec2 pvideo_in_pos;
    vec4 pvideo_pos;
    vec4 pvideo_scale;
    bool pvideo_color_key_enable;
    vec3 pvideo_color_key;
    bool swap_eyes;
    bool top_bottom;
    float content_aspect;
    float fx[22];
};
layout(location = 0) out vec4 out_Color;

float luminance(vec3 c)
{
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

float modulation(float lum, float mid, float focus)
{
    float d = clamp(abs(lum - mid) / max(max(mid, 1.0 - mid), 1e-6), 0.0, 1.0);
    return clamp(1.0 - pow(d, focus), 0.0, 1.0);
}

vec3 color_effects(vec3 c)
{
    if (fx[9] != 0.0) {
        vec3 linear = pow(max(c, vec3(0)), vec3(2.2));
        float lum = luminance(linear);
        float m = modulation(lum, fx[12], fx[11]);
        float gamma = 1.0;
        if (m > 0.0) {
            float contrast = mix(1.0, fx[10], m);
            float adjusted = max(0.0, mix(fx[12], lum, contrast));
            float ratio = adjusted / max(lum, 1e-6);
            gamma =
                clamp(1.0 - log2(max(ratio, 1e-6)) * fx[13] * 0.25, 0.5, 1.5);
            linear = lum <= 1e-6 ? vec3(0) : linear * ratio;
        }
        c = clamp(pow(max(linear, vec3(0)), vec3((1.0 / 2.2) / gamma)), 0.0,
                  1.0);
    }
    if (fx[14] != 0.0) {
        float lum = luminance(pow(max(c, vec3(0)), vec3(2.2)));
        float amount = fx[15] * modulation(lum, fx[17], fx[16]);
        vec3 blend = mix(2.0 * c * c, 1.0 - 2.0 * (1.0 - c) * (1.0 - c),
                         greaterThanEqual(c, vec3(0.5)));
        c = clamp(mix(c, clamp(blend, 0.0, 1.0), amount), 0.0, 1.0);
    }
    if (fx[18] != 0.0) {
        float black = fx[19] / 255.0;
        float white = 255.0 / (255.0 - fx[20] - fx[19]);
        c *= vec3(1.0 + fx[21] * 0.1, 1.0, 1.0 - fx[21] * 0.1);
        c = clamp((c - black) * white, 0.0, 1.0);
    }
    return c;
}

vec4 scene(vec2 local, int eye)
{
    local.x = (local.x - 0.5) * (16.0 / 9.0) / content_aspect + 0.5;
    if (any(lessThan(local, vec2(0))) || any(greaterThan(local, vec2(1)))) {
        return vec4(0, 0, 0, 1);
    }
    float rel = display_size.y / float(textureSize(tex, 0).y) / line_offset;
    vec2 coord = vec2(local.x, rel * (1.0 - local.y));
    float edge = 1.0 / float(textureSize(tex, 0).x);
    coord.x = clamp(coord.x, edge, 1.0 - edge);
    vec4 c = texture(tex, vec2((coord.x + float(eye)) * 0.5, coord.y));
    if (pvideo_enable) {
        vec2 screen = vec2(local.x * display_size.x * 0.5,
                           display_size.y * (1.0 - local.y)) *
                      pvideo_scale.z;
        vec2 end = pvideo_pos.xy + pvideo_pos.zw;
        if (all(greaterThanEqual(screen, pvideo_pos.xy)) &&
            all(lessThanEqual(screen, end)) &&
            (!pvideo_color_key_enable || all(equal(c.rgb, pvideo_color_key)))) {
            vec2 st =
                (pvideo_in_pos + (screen - pvideo_pos.xy) * pvideo_scale.xy) /
                vec2(textureSize(pvideo_tex, 0));
            c = texture(pvideo_tex, st);
        }
    }
    return c;
}

void main()
{
    vec2 uv = gl_FragCoord.xy / display_size;
    if (top_bottom) {
        // Convert the TAB output into the SBS coordinates used by the effects.
        vec2 packed = gl_FragCoord.xy / (display_size * vec2(0.5, 2.0));
        float eye = packed.y < 0.5 ? 0.0 : 1.0;
        uv = vec2((packed.x + eye) * 0.5, packed.y * 2.0 - eye);
    }
    int slot = uv.x < 0.5 ? 0 : 1;
    float sign = slot == 0 ? 1.0 : -1.0;
    float shift = fx[0] / display_size.x;
    // Preserve StereoAdjust.fx's width-based vertical offset.
    float tilt = fx[1] / display_size.x;
    bool extend = fx[5] != 0.0;
    float offset = extend ? fx[8] / display_size.x : 0.0;
    float cut = fx[7] / display_size.x;
    float fade = (fx[2] + 0.001) / 50.0;
    float outer = smoothstep(0.0, fade, uv.x - offset) *
                  (1.0 - smoothstep(1.0 - fade, 1.0, uv.x + offset));
    float inner = 1.0 - smoothstep(0.5 - fade, 0.5, uv.x + offset) +
                  smoothstep(0.5, 0.5 + fade, uv.x - offset);
    float vertical =
        smoothstep(0.0, fade, uv.y - max(sign * tilt, 0.0)) *
        (1.0 - smoothstep(1.0 - fade, 1.0, uv.y - min(sign * tilt, 0.0)));
    float outerCut = smoothstep(0.0, 0.01, uv.x - cut) *
                     (1.0 - smoothstep(0.99, 1.0, uv.x + cut));
    float innerCut = 1.0 - smoothstep(0.49, 0.5, uv.x + cut) +
                     smoothstep(0.5, 0.51, uv.x - cut);
    vec2 sampleUV = uv + vec2(sign * shift, -sign * tilt);
    if (sampleUV.y < 0.0 || sampleUV.y > 1.0) {
        out_Color = vec4(0, 0, 0, 1);
        return;
    }
    sampleUV.x = slot == 0 ? min(sampleUV.x, 0.498 - (extend ? fx[6] : 0.0)) :
                             max(sampleUV.x, 0.5 + (extend ? fx[6] : 0.0));
    if (extend)
        sampleUV.x = clamp(sampleUV.x, fx[6], 0.998 - fx[6]);
    vec2 local = vec2(sampleUV.x * 2.0 - float(slot), sampleUV.y);
    local.x = clamp(local.x, 0.0, 1.0);
    int eye = swap_eyes ? 1 - slot : slot;
    vec4 c = scene(local, eye);
    c.rgb = color_effects(c.rgb);
    float mask =
        1.0 - max(fx[3] * (1.0 - outer * inner), fx[4] * (1.0 - vertical));
    if (extend && fx[7] != 0.0)
        mask -= 1.0 - outerCut * innerCut;
    out_Color = vec4(clamp(c.rgb * mask, 0.0, 1.0), 1);
}
