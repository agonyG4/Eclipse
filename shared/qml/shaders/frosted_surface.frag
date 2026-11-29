#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 extent;
    float cornerRadius;
    vec4 sampleRect;
    vec2 blurStep;
    float saturation;
    float noiseAmount;
};
layout(binding = 1) uniform sampler2D source;

void main() {
    vec2 uv = sampleRect.xy + qt_TexCoord0 * sampleRect.zw;
    vec2 d = blurStep;
    // Symmetric weighted kernel on a downsampled backdrop. One pass per
    // small control, no full-window blur or per-control render target.
    vec4 p = texture(source, uv) * 4.0;
    p += (texture(source, uv + vec2(d.x * .5,0)) + texture(source, uv - vec2(d.x * .5,0))
        + texture(source, uv + vec2(0,d.y * .5)) + texture(source, uv - vec2(0,d.y * .5))) * 2.0;
    p += texture(source, uv + d * .5) + texture(source, uv - d * .5)
        + texture(source, uv + vec2(d.x,-d.y) * .5) + texture(source, uv - vec2(d.x,-d.y) * .5);
    p += (texture(source, uv + vec2(d.x,0)) + texture(source, uv - vec2(d.x,0))
        + texture(source, uv + vec2(0,d.y)) + texture(source, uv - vec2(0,d.y))) * .5;
    p /= 18.0;
    p.rgb = mix(vec3(dot(p.rgb, vec3(.2126,.7152,.0722))), p.rgb, saturation);
    float grain = fract(sin(dot(qt_TexCoord0, vec2(12.9898,78.233))) * 43758.5453) - .5;
    p.rgb = clamp(p.rgb + grain * noiseAmount, vec3(0.0), vec3(p.a));
    float r = clamp(cornerRadius, 0.0, min(extent.x,extent.y)*.5);
    vec2 q = abs((qt_TexCoord0 - .5)*extent) - (extent*.5-r);
    float sd = length(max(q,vec2(0))) + min(max(q.x,q.y),0.0)-r;
    float aa = max(fwidth(sd)*.5,.01);
    fragColor = p * ((1.0-smoothstep(-aa,aa,sd))*qt_Opacity);
}
