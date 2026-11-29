#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 direction;
    float sigma;
};
layout(binding = 1) uniform sampler2D source;

void main() {
    // Dense discrete Gaussian, paired via bilinear interpolation. Unlike
    // sparse rings, every texel within the kernel has a nonzero weight.
    float s = max(sigma, 0.001);
    float support = min(16.0, ceil(3.0 * s));
    float invVariance = 0.5 / (s * s);
    vec4 sum = texture(source, qt_TexCoord0);
    float total = 1.0;
    for (int i = 0; i < 8; ++i) {
        float a = float(2*i + 1);
        if (a <= support) {
            float b = a + 1.0;
            float wa = exp(-a*a*invVariance);
            float wb = b <= support ? exp(-b*b*invVariance) : 0.0;
            float weight = wa + wb;
            if (weight > 0.000001) {
                vec2 offset = direction * ((a*wa + b*wb) / weight);
                sum += (texture(source, qt_TexCoord0 + offset)
                      + texture(source, qt_TexCoord0 - offset)) * weight;
                total += 2.0 * weight;
            }
        }
    }
    fragColor = sum * (qt_Opacity / total);
}
