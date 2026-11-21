#version 440
// A cover turned into a slowly flowing backdrop: the blurred cover is
// domain-warped by two octaves of simplex noise, tinted in its dark parts,
// vignetted, saturated and dithered. Adapted from kawarp by Better Lyrics
// (MIT, https://github.com/better-lyrics/kawarp): its warp and output passes
// in one; the blur happens once beforehand (MultiEffect on a small cover).

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float intensity;
    float saturation;
    float dithering;
    float scale;
    vec2 resolution;
    vec4 tint;
    float tintIntensity;
};
layout(binding = 1) uniform sampler2D source;

vec3 mod289(vec3 x) { return x - floor(x * (1.0 / 289.0)) * 289.0; }
vec2 mod289(vec2 x) { return x - floor(x * (1.0 / 289.0)) * 289.0; }
vec3 permute(vec3 x) { return mod289(((x * 34.0) + 1.0) * x); }

float snoise(vec2 v)
{
    const vec4 C = vec4(0.211324865405187, 0.366025403784439, -0.577350269189626, 0.024390243902439);
    vec2 i = floor(v + dot(v, C.yy));
    vec2 x0 = v - i + dot(i, C.xx);
    vec2 i1 = (x0.x > x0.y) ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    vec4 x12 = x0.xyxy + C.xxzz;
    x12.xy -= i1;
    i = mod289(i);
    vec3 p = permute(permute(i.y + vec3(0.0, i1.y, 1.0)) + i.x + vec3(0.0, i1.x, 1.0));
    vec3 m = max(0.5 - vec3(dot(x0, x0), dot(x12.xy, x12.xy), dot(x12.zw, x12.zw)), 0.0);
    m = m * m;
    m = m * m;
    vec3 x = 2.0 * fract(p * C.www) - 1.0;
    vec3 h = abs(x) - 0.5;
    vec3 ox = floor(x + 0.5);
    vec3 a0 = x - ox;
    m *= 1.79284291400159 - 0.85373472095314 * (a0 * a0 + h * h);
    vec3 g;
    g.x = a0.x * x0.x + h.x * x0.y;
    g.yz = a0.yz * x12.xz + h.yz * x12.yw;
    return 130.0 * dot(m, g);
}

float hash(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

void main()
{
    // Zoom (scale > 1 crops into the middle, as kawarp's output does).
    vec2 uv = clamp((qt_TexCoord0 - 0.5) / scale + 0.5, 0.0, 1.0);
    float t = time * 0.05;
    vec2 centre = uv - 0.5;
    float centreWeight = 1.0 - smoothstep(0.0, 0.7, length(centre));
    float n1 = snoise(uv * 0.35 + vec2(t, t * 0.7));
    float n2 = snoise(uv * 0.35 + vec2(-t * 0.8, t * 0.5) + vec2(50.0, 50.0));
    float n3 = snoise(uv * 0.9 + vec2(t * 1.2, -t) + vec2(100.0, 0.0));
    float n4 = snoise(uv * 0.9 + vec2(-t, t * 1.1) + vec2(0.0, 100.0));
    vec2 warp = vec2(n1 * 0.65 + n3 * 0.35, n2 * 0.65 + n4 * 0.35) * centreWeight;
    vec4 colour = texture(source, clamp(uv + warp * intensity, 0.0, 1.0));

    // Dark parts lean to the tint (kawarp does this before its blur).
    float luma = dot(colour.rgb, vec3(0.299, 0.587, 0.114));
    colour.rgb = mix(colour.rgb, tint.rgb, (1.0 - smoothstep(0.0, 0.5, luma)) * tintIntensity);

    vec2 c = qt_TexCoord0 - 0.5;
    colour.rgb *= 1.0 - dot(c, c) * 0.3;
    float grey = dot(colour.rgb, vec3(0.299, 0.587, 0.114));
    colour.rgb = mix(vec3(grey), colour.rgb, saturation);
    vec2 pixel = floor(qt_TexCoord0 * resolution);
    colour.rgb += (hash(vec3(pixel, floor(time * 60.0))) - 0.5) * dithering;
    fragColor = vec4(colour.rgb, 1.0) * qt_Opacity;
}
