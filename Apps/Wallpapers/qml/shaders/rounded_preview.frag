#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    vec2 extent;
    vec2 cropScale;
    vec4 qt_SubRect_source;
};
layout(binding = 1) uniform sampler2D source;
void main() {
    vec2 halfSize = extent * 0.5;
    float r = clamp(radius, 0.0, min(halfSize.x, halfSize.y));
    vec2 q = abs((qt_TexCoord0 - 0.5) * extent) - (halfSize - r);
    float distance = length(max(q, vec2(0.0))) + min(max(q.x,q.y),0.0) - r;
    float aa = max(fwidth(distance) * 0.5, 0.01);
    float coverage = 1.0 - smoothstep(-aa, aa, distance);
    vec2 uv = (qt_TexCoord0 - 0.5) * cropScale + 0.5;
    fragColor = texture(source, qt_SubRect_source.xy + uv * qt_SubRect_source.zw) * (coverage * qt_Opacity);
}
