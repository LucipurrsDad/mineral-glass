#version 440
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(binding = 1) uniform sampler2D backdrop;
layout(std140, binding = 0) uniform MineralUniforms {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    vec2 paneSize;
    vec2 backdropSize;
    vec2 backdropOrigin;
    int profile;
    float refraction;
    float viewAngle;
    vec4 amberSettings;
    vec4 gemstone;
    float transparency;
} u;

vec3 sampleMineralBackdrop(vec2 uv) {
    return texture(backdrop, uv).rgb;
}

#include "../shaders/mineral.glsl"

void main() {
    vec2 local = qt_TexCoord0 * u.paneSize;
    vec4 color = shadeMineral(local, .5 * u.paneSize, u.radius, u.backdropOrigin + local,
        u.backdropSize, u.profile, u.refraction, u.viewAngle, u.amberSettings.xyz,
        u.gemstone, u.transparency);
    fragColor = vec4(color.rgb * color.a, color.a) * u.qt_Opacity;
}
