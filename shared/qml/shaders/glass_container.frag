#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 extent;
    vec4 capsuleA;
    vec4 capsuleB;
    float cornerRadius;
    float smoothness;
    float fusion;
    float borderWidth;
    vec4 tintColor;
    vec4 borderColor;
    float backdropEnabled;
    float saturation;
    float noiseAmount;
    vec4 sampleRect;
};
layout(binding = 1) uniform sampler2D source;

float roundedBox(vec2 p, vec4 rect) {
    vec2 halfSize = rect.zw * .5;
    float r = clamp(cornerRadius, 0.0, min(halfSize.x, halfSize.y));
    vec2 q = abs(p - rect.xy - halfSize) - halfSize + r;
    return length(max(q, vec2(0))) + min(max(q.x, q.y), 0.0) - r;
}
float smoothUnion(float a, float b, float k) {
    if (k <= .001) return min(a, b);
    float h = max(k - abs(a-b), 0.0) / k;
    return min(a,b) - h*h*k*.25;
}
void main() {
    vec2 p = qt_TexCoord0 * extent;
    float sd = smoothUnion(roundedBox(p,capsuleA), roundedBox(p,capsuleB), smoothness);
    vec2 low = min(capsuleA.xy, capsuleB.xy);
    vec2 high = max(capsuleA.xy + capsuleA.zw, capsuleB.xy + capsuleB.zw);
    // Relax the neck into the final capsule by interpolating distances,
    // not colors or alpha. At rest there is no seam or double border.
    sd = mix(sd, roundedBox(p,vec4(low,high-low)), fusion);
    float aa = max(fwidth(sd)*.5,.01);
    float coverage = 1.0-smoothstep(-aa,aa,sd);
    if (coverage <= 0.0) { fragColor = vec4(0); return; }
    vec4 base = vec4(0);
    if (backdropEnabled > .5) {
        base = texture(source, sampleRect.xy + qt_TexCoord0 * sampleRect.zw);
        base.rgb = mix(vec3(dot(base.rgb,vec3(.2126,.7152,.0722))),base.rgb,saturation);
        if (noiseAmount > 0.0) {
            float grain = fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453)-.5;
            base.rgb = clamp(base.rgb+grain*noiseAmount,vec3(0),vec3(base.a));
        }
    }
    vec4 material = tintColor + base * (1.0-tintColor.a);
    float rim = borderWidth > 0.0 ? smoothstep(-borderWidth-aa,-borderWidth+aa,sd) : 0.0;
    vec4 edge = borderColor * rim;
    fragColor = (edge + material*(1.0-edge.a)) * (coverage*qt_Opacity);
}
