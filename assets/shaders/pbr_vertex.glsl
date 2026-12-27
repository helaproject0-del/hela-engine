#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in vec2 aTexCoord;
layout (location = 4) in vec4 aTangent;
layout (location = 5) in uvec4 aSkinIndices;
layout (location = 6) in vec4 aSkinWeights;
layout (location = 7) in mat4 aInstanceMatrix;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpaceMatrixNear;
uniform mat4 uLightSpaceMatrixMid;
uniform mat4 uLightSpaceMatrixFar;
uniform mat4 uLightSpaceMatrix;
uniform vec2 uUVScale;
uniform sampler2D uSkinMatrixTexture;
uniform int uSkinningEnabled;
uniform int uUseInstancing;

out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
out vec2 TexCoord;
out vec4 FragPosLightSpaceNear;
out vec4 FragPosLightSpaceMid;
out vec4 FragPosLightSpaceFar;
out vec4 FragPosLightSpace;
out mat3 TBN;

mat4 GetSkinMatrix(uint boneIndex) {
    int row = int(boneIndex);
    return mat4(texelFetch(uSkinMatrixTexture, ivec2(0, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(1, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(2, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(3, row), 0));
}

void main() {
    vec4 localPosition = vec4(aPos, 1.0);
    vec3 localNormal = aNormal;
    vec3 localTangent = aTangent.xyz;
    float tanSign = (aTangent.w < 0.0) ? -1.0 : 1.0;
    if (uSkinningEnabled != 0 && dot(aSkinWeights, vec4(1.0)) > 0.0) {
        mat4 skin = mat4(0.0);
        skin += GetSkinMatrix(aSkinIndices.x) * aSkinWeights.x;
        skin += GetSkinMatrix(aSkinIndices.y) * aSkinWeights.y;
        skin += GetSkinMatrix(aSkinIndices.z) * aSkinWeights.z;
        skin += GetSkinMatrix(aSkinIndices.w) * aSkinWeights.w;
        localPosition = skin * localPosition;
        localNormal = mat3(skin) * localNormal;
        localTangent = mat3(skin) * localTangent;
    }
    mat4 modelMat = (uUseInstancing != 0) ? aInstanceMatrix : uModel;
    FragPos = vec3(modelMat * localPosition);
    mat3 normalMatrix = mat3(transpose(inverse(modelMat)));

    vec3 N = normalize(normalMatrix * localNormal);
    vec3 tanWorld = normalMatrix * localTangent;
    vec3 T;
    if (length(tanWorld) > 0.001) {
        vec3 tanNorm = normalize(tanWorld);
        vec3 orthoT = tanNorm - dot(tanNorm, N) * N;
        if (length(orthoT) > 0.001) {
            T = normalize(orthoT);
        } else {
            vec3 up = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
            T = normalize(cross(up, N));
        }
    } else {
        vec3 up = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        T = normalize(cross(up, N));
    }
    vec3 B = cross(N, T) * tanSign;
    TBN = mat3(T, B, N);

    Normal = N;
    Color = aColor;
    TexCoord = aTexCoord * uUVScale;
    FragPosLightSpaceNear = uLightSpaceMatrixNear * vec4(FragPos, 1.0);
    FragPosLightSpaceMid  = uLightSpaceMatrixMid  * vec4(FragPos, 1.0);
    FragPosLightSpaceFar  = uLightSpaceMatrixFar  * vec4(FragPos, 1.0);
    FragPosLightSpace = FragPosLightSpaceFar;

    gl_Position = uProjection * uView * vec4(FragPos, 1.0);
}
