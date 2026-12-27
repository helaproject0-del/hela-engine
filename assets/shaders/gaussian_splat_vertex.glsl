#version 330 core

// Per-vertex quad corners: (-1,-1), (1,-1), etc.
layout (location = 0) in vec2 aQuadCorner;

// Per-instance splat attributes
layout (location = 1) in vec4 aScreenPosRadius; // x: screenX, y: screenY, z: ndcDepth [-1..1], w: radius in pixels
layout (location = 2) in vec4 aConic;           // x: A, y: B, z: C of conic inverse covariance, w: splat scale
layout (location = 3) in vec4 aColorAlpha;      // x: R, y: G, z: B, w: Alpha

uniform vec2 uViewportSize; // width, height in pixels

out vec2 vOffsetPixels;
out vec4 vConic;
out vec4 vColorAlpha;
out vec2 vQuadCoord;

void main() {
    float radius = aScreenPosRadius.w;
    vec2 screenCenter = aScreenPosRadius.xy;
    float depthNDC = aScreenPosRadius.z;

    // Expand billboard quad in screen pixel space
    vec2 offset = aQuadCorner * radius;
    vec2 pixelPos = screenCenter + offset;

    // Convert pixel position [0..W, 0..H] into NDC [-1..1]
    vec2 ndcPos;
    ndcPos.x = (pixelPos.x / uViewportSize.x) * 2.0 - 1.0;
    ndcPos.y = 1.0 - (pixelPos.y / uViewportSize.y) * 2.0;

    gl_Position = vec4(ndcPos, depthNDC, 1.0);

    vOffsetPixels = offset;
    vConic = aConic;
    vColorAlpha = aColorAlpha;
    vQuadCoord = aQuadCorner;
}
