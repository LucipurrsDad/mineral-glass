// SPDX-License-Identifier: GPL-3.0-or-later
// Stops are premultiplied only for interpolation, so a clear stop adds no tint.
vec4 lgGradient(float height, float midpoint, vec4 top, vec4 center, vec4 bottom)
{
    bool upper = height < midpoint;
    vec4 start = upper ? top : center;
    vec4 end = upper ? center : bottom;
    float length = upper ? midpoint : 1.0 - midpoint;
    float t = smoothstep(0.0, 1.0, (height - (upper ? 0.0 : midpoint)) / max(length, 0.000001));
    return mix(vec4(start.rgb * start.a, start.a), vec4(end.rgb * end.a, end.a), t);
}

float lgGlassCoverage(float inside, float bevel, float interior)
{
    float edge = bevel > 0.0 ? 1.0 - smoothstep(0.0, bevel, inside) : 0.0;
    return mix(interior, 1.0, edge);
}

float lgGrain(vec2 devicePixel, float strength)
{
    vec3 hash = fract(floor(devicePixel.xyx) * 0.1031);
    hash += dot(hash, hash.yzx + 33.33);
    return (fract((hash.x + hash.y) * hash.z) - 0.5) * strength * 0.12;
}

vec3 lgClassicInkContrast(vec3 color, bool lightInk)
{
    float luminance = dot(color, vec3(.2126, .7152, .0722));
    if (lightInk) {
        return color * min(1.0, .48 / max(luminance, .001));
    }
    return mix(color, vec3(1.0), clamp((.52 - luminance) / max(1.0 - luminance, .001), 0.0, 1.0));
}
