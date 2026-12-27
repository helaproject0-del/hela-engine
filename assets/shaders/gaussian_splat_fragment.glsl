#version 330 core

in vec2 vOffsetPixels;
in vec4 vConic;
in vec4 vColorAlpha;
in vec2 vQuadCoord;

out vec4 FragColor;

void main() {
    // 2D Gaussian density power: -0.5 * (A*dx^2 + 2*B*dx*dy + C*dy^2)
    float power = -0.5 * (vConic.x * vOffsetPixels.x * vOffsetPixels.x +
                          2.0 * vConic.y * vOffsetPixels.x * vOffsetPixels.y +
                          vConic.z * vOffsetPixels.y * vOffsetPixels.y);

    // Points outside the 3-sigma ellipse
    if (power > 0.0 || power < -4.5) {
        discard;
    }

    float gaussianWeight = exp(power);
    float alpha = vColorAlpha.a * gaussianWeight;

    // Smooth boundary taper when Gaussian radius is clamped to prevent visible box clipping
    float clampFactor = vConic.w;
    if (clampFactor > 0.0 && clampFactor < 0.999) {
        float boxDist = max(abs(vQuadCoord.x), abs(vQuadCoord.y));
        if (boxDist > 0.7) {
            float edgeFade = 1.0 - smoothstep(0.7, 1.0, boxDist);
            alpha *= edgeFade;
        }
    }

    if (alpha < 0.01) {
        discard;
    }

    // Standard alpha blending (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)
    // to prevent HDR bloom runaway / blinding white blowout
    FragColor = vec4(vColorAlpha.rgb, alpha);
}
