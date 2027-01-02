#pragma once

// With HIGH defined, for the high quality (see ShadersHigh.hpp), colors leave the shaders linear: PostProcess
// converts them at the end.
namespace shaders {

// Shared by every lit fragment shader. Lighting is linear: the parameter colors, which are sRGB,
// are converted before they get here, by linear() in Renderer.cpp or by the vertex shaders.
// Doing it here would repeat it for every pixel.
inline constexpr const char* kCommon = R"(#version 330 core
uniform vec3 uEye;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uAmbient;
uniform float uFogDensity;
uniform vec3 uSkyTop;
uniform vec3 uSkyHorizon;
// Two shadow maps: a sharp one around the camera and a coarse one for the whole island.
uniform mat4 uNearShadowMatrix, uFarShadowMatrix;
uniform sampler2DShadow uNearShadowMap, uFarShadowMap;
uniform vec3 uNearShadow, uFarShadow;  // texel in texture units, texel in meters, depth bias
uniform float uShadowStrength;

#ifdef HIGH
uniform float uTime, uClouds;
uniform mat4 uLiveShadowMatrix;  // of the creatures, around the camera
uniform sampler2DShadow uLiveShadowMap;
uniform vec3 uLiveShadow;
vec3 toDisplay(vec3 c) { return max(c, 0.0); }
#else
vec3 toDisplay(vec3 c) { return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)); }
#endif

vec3 skyColor(vec3 direction) {
    vec3 sky = mix(uSkyHorizon, uSkyTop, pow(clamp(direction.y, 0.0, 1.0), 0.55));
    float sun = max(dot(direction, uSunDirection), 0.0);
    return sky + uSunColor * (0.18 * pow(sun, 60.0) + 2.0 * smoothstep(0.9993, 0.9997, sun));
}

vec3 shadowPosition(mat4 matrix, vec3 position, vec3 normal, vec3 settings) {
    return (matrix * vec4(position + normal * settings.y * 2.0, 1.0)).xyz;
}

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
               mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

#ifdef HIGH
const float kCloudHeight = 700.0;
// How thick the clouds are above a place, from 0 to 1.
float cloudAt(vec2 p, int details) {
    p = p * 0.0011 + uTime * vec2(0.0060, 0.0035);
    float sum = 0.0, amplitude = 0.5;
    for (int i = 0; i < details; ++i) {
        sum += amplitude * valueNoise(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p + 3.7;
        amplitude *= 0.5;
    }
    sum /= 1.0 - amplitude * 2.0;
    return smoothstep(0.78 - 0.45 * uClouds, 1.02 - 0.40 * uClouds, sum);
}
#endif

float shadowSample(sampler2DShadow map, vec3 p, vec3 settings) {
    p = p * 0.5 + 0.5;
#ifdef HIGH
    float soft = 0.0;
    for (int i = 0; i < 12; ++i) {
        float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) / 12.0) * 2.6;
        soft += texture(map, vec3(p.xy + vec2(cos(a), sin(a)) * r * settings.x, p.z - settings.z));
    }
    return soft / 12.0;
#endif
    float lit = 0.0;
    for (int y = 0; y < 2; ++y)  // each lookup already blends 2x2 texels
        for (int x = 0; x < 2; ++x)
            lit += texture(map, vec3(p.xy + (vec2(x, y) * 2.0 - 1.0) * settings.x, p.z - settings.z));
    return lit / 4.0;
}

float sunlight(vec3 position, vec3 normal) {
    vec3 near = shadowPosition(uNearShadowMatrix, position, normal, uNearShadow);
    float coarse = smoothstep(0.85, 0.98, max(max(abs(near.x), abs(near.y)), abs(near.z)));
    float lit = 1.0;
    if (coarse < 1.0) lit = shadowSample(uNearShadowMap, near, uNearShadow);
    if (coarse > 0.0) {
        vec3 far = shadowPosition(uFarShadowMatrix, position, normal, uFarShadow);
        bool covered = all(lessThan(abs(far), vec3(1.0)));
        lit = mix(lit, covered ? shadowSample(uFarShadowMap, far, uFarShadow) : 1.0, coarse);
    }
#ifdef HIGH
    vec3 live = shadowPosition(uLiveShadowMatrix, position, normal, uLiveShadow);
    if (all(lessThan(abs(live), vec3(0.99)))) lit = min(lit, shadowSample(uLiveShadowMap, live, uLiveShadow));
    if (uClouds > 0.0) lit *= 1.0 - 0.55 * cloudAt(position.xz + uSunDirection.xz / uSunDirection.y * (kCloudHeight - position.y), 3);
#endif
    return mix(1.0, lit, uShadowStrength);
}

vec3 light(vec3 albedo, vec3 position, vec3 normal) {
    float sun = max(dot(normal, uSunDirection), 0.0);
    if (sun > 0.0) sun *= sunlight(position, normal);
    vec3 ambient = mix(vec3(0.55, 0.52, 0.45), vec3(0.85, 0.95, 1.1), normal.y * 0.5 + 0.5) * uAmbient;
    return albedo * (ambient + uSunColor * uSunIntensity * sun);
}

vec3 fog(vec3 color, vec3 position) {
    float d = distance(position, uEye) * uFogDensity;
#ifdef HIGH
    // Lighter and warmer towards the sun.
    vec3 direction = normalize(position - uEye);
    vec3 air = uSkyHorizon * 0.92 + uSunColor * 0.22 * pow(max(dot(direction, uSunDirection), 0.0), 5.0);
    // The edge of a very thin triangle may give a color without meaning: it must not shine.
    return mix(air, min(max(color, 0.0), 15.0), exp(-d * d - d * 0.12));
#else
    return mix(uSkyHorizon, color, exp(-d * d));
#endif
}
)";

inline constexpr const char* kSkyVertex = R"(#version 330 core
out vec2 vNdc;
void main() {
    vNdc = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    gl_Position = vec4(vNdc, 1.0, 1.0);
}
)";
inline constexpr const char* kSkyFragment = R"(
in vec2 vNdc;
out vec4 color;
uniform vec3 uViewForward, uViewRight, uViewUp;  // right and up scaled to the edge of the view
void main() {
    vec3 direction = normalize(uViewForward + uViewRight * vNdc.x + uViewUp * vNdc.y), sky = skyColor(direction);
#ifdef HIGH
    if (direction.y > 0.012 && uClouds > 0.0) {
        vec2 p = uEye.xz + direction.xz / direction.y * (kCloudHeight - uEye.y);
        float thick = cloudAt(p, 6);
        if (thick > 0.0) {
            // Darker where more cloud stands between this place and the sun.
            float towardsSun = cloudAt(p + uSunDirection.xz * 160.0, 4), sun = max(dot(direction, uSunDirection), 0.0);
            vec3 cloud = mix(vec3(1.25, 1.22, 1.18), vec3(0.52, 0.60, 0.72), 0.75 * towardsSun * thick) + uSunColor * 0.6 * pow(sun, 8.0) * (1.0 - thick);
            sky = mix(sky, cloud, thick * 0.92 * smoothstep(0.012, 0.16, direction.y));
        }
    }
#endif
    color = vec4(toDisplay(sky), 1.0);
}
)";

inline constexpr const char* kTerrainVertex = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aSurface;  // normal * 127, river distance in 1/8 m
uniform mat4 uViewProjection;
out vec3 vPosition, vNormal;
out float vRiverDistance;
void main() {
    vPosition = aPosition;
    vNormal = aSurface.xyz / 127.0;
    vRiverDistance = aSurface.w / 8.0;
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
}
)";
inline constexpr const char* kTerrainFragment = R"(
in vec3 vPosition, vNormal;
in float vRiverDistance;
out vec4 color;
uniform vec3 uSand, uGrass, uDryGrass, uRock, uSnow;
uniform float uSeaLevel, uSandHeight, uSnowHeight;
void main() {
    vec3 n = normalize(vNormal);
    float broad = valueNoise(vPosition.xz * 0.045);
    float fine = valueNoise(vPosition.xz * 0.6) * 0.6 + valueNoise(vPosition.xz * 2.3) * 0.4;
    float altitude = vPosition.y - uSeaLevel;

    vec3 c = mix(uGrass, uDryGrass, smoothstep(0.35, 0.8, broad));
    c = mix(c, uRock, smoothstep(0.55, 0.85, altitude / uSnowHeight + (fine - 0.5) * 0.2));
    c = mix(c, uRock, smoothstep(0.80, 0.68, n.y + (fine - 0.5) * 0.1));
    float snow = smoothstep(uSnowHeight - 4.0, uSnowHeight + 4.0, altitude + (fine - 0.5) * 8.0);
    c = mix(c, uSnow, snow * smoothstep(0.5, 0.7, n.y));
    c = mix(c, uSand, smoothstep(uSandHeight + 0.5, uSandHeight - 0.3, altitude + (fine - 0.5) * 0.8));
    // Pebbly river bed and banks.
    c = mix(c, mix(uSand, uRock, 0.35 + 0.5 * fine) * 0.8,
            smoothstep(1.4, 0.3, vRiverDistance + (fine - 0.5)) * smoothstep(-0.5, 1.0, altitude));
    c *= 0.86 + 0.28 * fine;
    color = vec4(toDisplay(fog(light(c, vPosition, n), vPosition)), 1.0);
}
)";

inline constexpr const char* kObjectVertex = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 iPosition;
layout(location = 3) in vec3 iScale;
layout(location = 4) in float iYaw;
layout(location = 5) in vec3 iColor;
uniform mat4 uViewProjection;
out vec3 vPosition, vNormal, vColor;
vec3 turn(vec3 v) {
    float c = cos(iYaw), s = sin(iYaw);
    return vec3(c * v.x + s * v.z, v.y, c * v.z - s * v.x);
}
void main() {
    vPosition = iPosition + turn(aPosition * iScale);
    vNormal = turn(aNormal / iScale);
    vColor = pow(iColor, vec3(2.2));  // to linear
    gl_Position = uViewProjection * vec4(vPosition, 1.0);
}
)";
inline constexpr const char* kObjectFragment = R"(
in vec3 vPosition, vNormal, vColor;
out vec4 color;
void main() {
    vec3 n = normalize(vNormal);
    color = vec4(toDisplay(fog(light(vColor, vPosition, n), vPosition)), 1.0);
}
)";

inline constexpr const char* kBirdVertex = R"(#version 330 core
layout(location = 0) in vec4 aVertex;  // position for a wingspan of 1, part
layout(location = 1) in vec3 iPosition;
layout(location = 2) in vec3 iFacing;
layout(location = 3) in vec4 iPose;    // roll, inner and outer wing angles, fold
layout(location = 4) in vec3 iColor;
uniform mat4 uViewProjection;
uniform float uWingspan;
out vec3 vPosition, vColor;
void main() {
    vec3 p = aVertex.xyz;
    if (aVertex.w == 1.0) {
        float side = sign(p.x), along = abs(p.x) - 0.04;
        float inner = min(along, 0.21), outer = max(along - 0.21, 0.0);
        vec3 open = vec3(side * (0.04 + cos(iPose.y) * inner + cos(iPose.z) * outer),
                         p.y + sin(iPose.y) * inner + sin(iPose.z) * outer, p.z);
        // Folded: laid back along the body.
        vec3 folded = vec3(side * (0.065 + 0.05 * inner - 0.1 * outer), 0.045 - p.z * 0.5 - along * 0.05,
                           p.z * 0.5 + along * 0.55 - 0.03);
        p = mix(open, folded, iPose.w);
    }
    vec3 right = normalize(cross(iFacing, vec3(0, 1, 0)));
    vec3 up = cross(right, iFacing);
    vec3 leaning = right * cos(iPose.x) - up * sin(iPose.x);
    up = cross(leaning, iFacing);
    vPosition = iPosition + (leaning * p.x + up * p.y - iFacing * p.z) * uWingspan;
    vec3 c = iColor;
    if (aVertex.w == 0.0) c = mix(c * 0.9, min(c * 1.35 + 0.1, 1.0), smoothstep(0.02, -0.05, aVertex.y));  // pale belly
    if (aVertex.w == 1.0) c *= mix(0.95, 0.4, smoothstep(0.30, 0.46, abs(aVertex.x))) * (1.0 - 0.18 * smoothstep(-0.02, 0.06, aVertex.z));
    if (aVertex.w == 2.0) c = vec3(0.95, 0.6, 0.1);
    if (aVertex.w == 3.0) c = vec3(0.03);
    vColor = pow(c, vec3(2.2));  // to linear
    gl_Position = uViewProjection * vec4(vPosition, 1.0);
}
)";
inline constexpr const char* kBirdFragment = R"(
in vec3 vPosition, vColor;
out vec4 color;
void main() {
    // Wings bend and show both sides: take the normal of the triangle, on the visible side.
    vec3 n = normalize(cross(dFdx(vPosition), dFdy(vPosition)));
    if (dot(n, uEye - vPosition) < 0.0) n = -n;
    color = vec4(toDisplay(fog(light(vColor, vPosition, n), vPosition)), 1.0);
}
)";

inline constexpr const char* kWalkerVertex = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec4 aLimb;   // part of the swing, y and z of its joint; fur, see WalkerVertex
layout(location = 4) in vec4 iPlace;  // position, scale
layout(location = 5) in vec4 iPose;   // yaw, walk phase, swing angle, roll (lying on its side)
layout(location = 6) in float iLight;
uniform mat4 uViewProjection;
out vec3 vPosition, vNormal, vColor, vBody;
out float vFur;
#ifdef FUR
uniform float uLayer, uFurLength;  // layer: 0 on the skin to 1 at the end of the hairs
out float vLayer;
#endif
void main() {
    vBody = aPosition;
    vFur = aLimb.w;
    float a = sin(iPose.y) * iPose.z * aLimb.x;
    mat3 swing = mat3(1.0, 0.0, 0.0, 0.0, cos(a), sin(a), 0.0, -sin(a), cos(a));
    vec3 joint = vec3(0.0, aLimb.y, aLimb.z);
    vec3 p = swing * (aPosition - joint) + joint;
    float s = sin(iPose.w), c = cos(iPose.w);
    mat3 roll = mat3(c, s, 0.0, -s, c, 0.0, 0.0, 0.0, 1.0);
    p = roll * p + vec3(0.0, abs(s) * 0.5, 0.0);
    s = sin(iPose.x);
    c = cos(iPose.x);
    mat3 turn = mat3(c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c);
    vPosition = turn * p * iPlace.w + iPlace.xyz;
    vNormal = turn * roll * swing * aNormal;
#ifdef FUR
    vLayer = uLayer;
    // The hairs lie towards the back and hang down.
    vec3 hair = normalize(normalize(vNormal) + uLayer * (turn * vec3(0.0, 0.0, -0.55) + vec3(0.0, -0.50, 0.0)));
    vPosition += hair * uLayer * uFurLength * iPlace.w * max(aLimb.w, 0.0);
#endif
    vColor = pow(max(mix(aColor, vec3(1.0), iLight), 0.0), vec3(2.2));  // to linear
    gl_Position = uViewProjection * vec4(vPosition, 1.0);
}
)";

// Fur made of thin locks that hang down, soft light around the outline, and wet eyes.
inline constexpr const char* kWalkerFragment = R"(
in vec3 vPosition, vNormal, vColor, vBody;
in float vFur;
out vec4 color;
float solidNoise(vec3 p) {
    float layer = floor(p.y), part = smoothstep(0.0, 1.0, p.y - layer);
    return mix(valueNoise(p.xz + layer * 17.3), valueNoise(p.xz + (layer + 1.0) * 17.3), part);
}
float locks(vec3 p) { return solidNoise(p * vec3(34.0, 11.0, 34.0)) * 0.65 + solidNoise(p * vec3(85.0, 26.0, 85.0)) * 0.35; }
void main() {
    vec3 n = normalize(vNormal), toEye = uEye - vPosition, c = vColor;
    float away = length(toEye);
    toEye /= away;
    if (dot(n, toEye) < 0.0 && vFur == 0.0) n = -n;  // thin or open surfaces, seen from behind
    float fur = clamp(vFur, 0.0, 1.0) * smoothstep(24.0, 7.0, away);
    if (fur > 0.02) {
        float lock = locks(vBody);
        vec3 across = dFdx(vPosition), up = dFdy(vPosition);
        vec3 slope = (dFdx(lock) * cross(up, n) + dFdy(lock) * cross(n, across));
        float area = dot(across, cross(up, n));
        if (abs(area) > 1e-12) n = normalize(n - fur * 0.012 * slope / area);
        c *= mix(1.0, 0.62 + 0.76 * lock, fur);
    }
    vec3 lit = light(c, vPosition, n);
    float outline = pow(1.0 - max(dot(n, toEye), 0.0), 3.0);
    lit += (c * 0.6 + 0.02) * outline * clamp(vFur, 0.0, 1.0) * uSkyHorizon * (0.4 + 0.6 * n.y);
#ifdef HIGH
    // Skin, cloth and wood shine a little, and light enters slightly into what is round.
    if (vFur >= -0.5 && vFur < 0.6) {
        float half_ = max(dot(n, normalize(uSunDirection + toEye)), 0.0), sun = sunlight(vPosition, n);
        lit += uSunColor * sun * (0.05 * pow(half_, 22.0) * (1.0 - vFur)) + c * uSkyHorizon * 0.10 * outline;
    }
#endif
    if (vFur < -0.5) lit += uSunColor * (pow(max(dot(n, normalize(uSunDirection + toEye)), 0.0), 60.0) + 0.05 * outline);
    color = vec4(toDisplay(fog(lit, vPosition)), 1.0);
}
)";

// Soft shadow under a creature that moves. The disc takes the shape of the ground.
inline constexpr const char* kBlobVertex = R"(#version 330 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec4 iPlace;  // position, radius
uniform mat4 uViewProjection;
uniform sampler2D uHeightMap;
uniform float uTerrainSize, uHeightMapSize;
out vec2 vDisc;
void main() {
    vDisc = aPosition;
    vec2 p = iPlace.xz + aPosition * iPlace.w;
    vec2 grid = p / uTerrainSize + 0.5;
    float ground = texture(uHeightMap, (grid * (uHeightMapSize - 1.0) + 0.5) / uHeightMapSize).r;
    gl_Position = uViewProjection * vec4(p.x, ground + 0.08, p.y, 1.0);
}
)";
inline constexpr const char* kBlobFragment = R"(#version 330 core
in vec2 vDisc;
out vec4 color;
#ifdef HIGH
const float kDark = 0.28;  // the real shadows do the rest
#else
const float kDark = 0.45;
#endif
void main() { color = vec4(0.0, 0.0, 0.0, kDark * smoothstep(1.0, 0.2, length(vDisc))); }
)";

// Field of view, laid on the ground. Pulled towards the eye, because the ground is drawn coarser
// in the distance and would cut through it.
inline constexpr const char* kSightVertex = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in float aSeen;
uniform mat4 uViewProjection;
uniform vec3 uEye;
out float vSeen;
void main() {
    vSeen = aSeen;
    vec3 p = aPosition + vec3(0.0, 0.15, 0.0);
    gl_Position = uViewProjection * vec4(mix(p, uEye, 0.01), 1.0);
}
)";
inline constexpr const char* kSightFragment = R"(#version 330 core
in float vSeen;
out vec4 color;
uniform vec3 uSeen, uHidden;
uniform float uOpacity;
void main() { color = vec4(mix(uHidden, uSeen, smoothstep(0.35, 0.65, vSeen)), uOpacity); }
)";

inline constexpr const char* kDepthFragment = R"(#version 330 core
void main() {}
)";

// Text overlay. uRect: left, top (pixels from the top left corner); uSize: width, height.
inline constexpr const char* kHudVertex = R"(#version 330 core
uniform vec3 uRect, uSize, uScreen;
out vec2 vTexture;
void main() {
    vTexture = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    vec2 p = (uRect.xy + vTexture * uSize.xy) / uScreen.xy;
    gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);
}
)";
inline constexpr const char* kHudFragment = R"(#version 330 core
in vec2 vTexture;
out vec4 color;
uniform sampler2D uText;
uniform vec3 uColor;
uniform float uOpacity;
void main() { color = vec4(uColor, texture(uText, vTexture).a * uOpacity); }
)";

// Sea and rivers. aSurface: meters along and across the flow; aFade: opacity;
// aSpeed: meters per second, for the rivers.
inline constexpr const char* kWaterVertex = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec2 aSurface;
layout(location = 2) in float aFade;
layout(location = 3) in float aSpeed;
uniform mat4 uViewProjection;
out vec3 vPosition;
out vec2 vSurface;
out float vFade;
out float vSpeed;
void main() {
    vPosition = aPosition;
    vSpeed = aSpeed;
    vSurface = aSurface;
    vFade = aFade;
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
}
)";
inline constexpr const char* kWaterFragment = R"(
in vec3 vPosition;
in vec2 vSurface;
in float vFade;
in float vSpeed;
out vec4 color;
uniform sampler2D uHeightMap;
uniform float uTerrainSize, uHeightMapSize, uDeepDepth;
uniform vec3 uShallow, uDeep, uBed;
uniform bool uRiver;

#ifdef HIGH
uniform sampler2D uSoftTexture;
#else
uniform float uTime;
#endif

// The water of a river does not have the same speed everywhere: a pattern that only slides would be
// torn. So each one slides for a moment, then fades into the next: two places and the share of the second.
const float kMoment = 1.5;
struct Flow { vec2 first, second; float share; };
Flow flowOf(vec2 p, float speed) {
    float t = uTime / kMoment + valueNoise(vSurface * 0.12) * 2.0;
    float a = fract(t), b = fract(t + 0.5);
    return Flow(p - vec2(speed * kMoment * (a - 0.5), 0.0) + floor(t) * vec2(5.3, 2.7),
                p - vec2(speed * kMoment * (b - 0.5), 0.0) + floor(t + 0.5) * vec2(3.1, 7.9), abs(2.0 * a - 1.0));
}

// Round and lazy when slow, long streaks when fast.
float streaks(vec2 p, float rapid) {
    return mix(valueNoise(p * vec2(0.8, 1.1)), valueNoise(p * vec2(0.9, 3.4)), rapid) * 0.55 +
           mix(valueNoise(p * vec2(1.9, 2.3) + 7.0), valueNoise(p * vec2(2.2, 6.0) + 7.0), rapid) * 0.45;
}

float ripples(vec2 p, float speed, float rapid) {
    if (uRiver) {
        Flow f = flowOf(p, speed);
        return mix(streaks(f.first, rapid), streaks(f.second, rapid), f.share);
    }
    return valueNoise(p * 0.35 + uTime * vec2(0.35, 0.22)) * 0.6 +
           valueNoise(p * 0.8 - uTime * vec2(0.3, 0.45)) * 0.4;
}

#ifdef HIGH
vec2 wavesAt(vec2 p) {
    return (texture(uSoftTexture, p * 0.045 + uTime * vec2(0.006, 0.004)).xy + texture(uSoftTexture, p.yx * 0.11 - uTime * vec2(0.011, 0.007)).xy +
            texture(uSoftTexture, p * 0.31 + uTime * vec2(-0.02, 0.016)).xy) * 2.0 - 3.0;
}
#endif

void main() {
    vec2 grid = vPosition.xz / uTerrainSize + 0.5;
    float ground = texture(uHeightMap, (grid * (uHeightMapSize - 1.0) + 0.5) / uHeightMapSize).r;
    float depth = max(vPosition.y - ground, 0.0);

    // Ripples fade out in the distance, where they would only shimmer.
    float away = distance(uEye, vPosition);
    // The stones of the sides hold the water back.
    float speed = vSpeed * mix(0.45, 1.0, smoothstep(0.0, 0.3, depth)), rapid = smoothstep(1.2, 3.2, speed);
    float strength = (uRiver ? mix(0.10, 0.30, rapid) : 0.3) * exp(-away * 0.008);
    const float e = 0.15;
    float r = ripples(vSurface, speed, rapid);
    vec2 slope = vec2(ripples(vSurface + vec2(e, 0), speed, rapid) - r, ripples(vSurface + vec2(0, e), speed, rapid) - r) / e;
    vec3 n = normalize(vec3(-slope.x * strength, 1.0, -slope.y * strength));

#ifdef HIGH
    // Waves of all sizes that cross each other.
    vec2 waves;
    if (uRiver) {
        Flow f = flowOf(vSurface, speed);
        waves = mix(wavesAt(f.first), wavesAt(f.second), f.share);
    } else {
        waves = wavesAt(vSurface);
    }
    n = normalize(n + vec3(waves.x, 0.0, waves.y) * (uRiver ? mix(0.07, 0.17, rapid) : 0.17) * exp(-away * 0.0016));
#endif

    vec3 view = normalize(uEye - vPosition);
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(n, view), 0.0), 5.0);
    float deep = smoothstep(0.0, uDeepDepth, depth);
    vec3 daylight = light(vec3(1.0), vPosition, vec3(0, 1, 0));
    vec3 body = mix(uShallow, uDeep, deep);
    if (uRiver) {
        // The stones of the bed show through the clear water, moved a little by the ripples. They are painted
        // here: in a bend the surface covers itself, and real transparency would count twice.
        vec2 bed = vPosition.xz + n.xz * depth * 2.0;
        float stones = valueNoise(bed * 3.1) * 0.55 + valueNoise(bed * 7.3 + 3.0) * 0.45;
        body = mix(uBed * (0.45 + 1.1 * stones), body, mix(0.15, 0.72, smoothstep(0.0, uDeepDepth * 0.8, depth)));
    }
    body *= daylight;
    vec3 reflected = reflect(-view, n);
    reflected.y = abs(reflected.y);
    vec3 c = mix(body, skyColor(reflected), min(fresnel, 0.75));

    float wave = uRiver ? r : 0.5 + 0.5 * sin(uTime * 0.9 - depth * 5.0 + r * 5.0);
    // White water where it runs down the slopes, hardly any where it is slow.
    float foam = uRiver ? smoothstep(0.2, 0.0, depth) * smoothstep(0.45, 0.7, r) * mix(0.25, 1.0, rapid) + rapid * smoothstep(0.42, 0.78, r)
                        : smoothstep(0.7, 0.0, depth) * smoothstep(0.35, 0.8, wave);
    c = mix(c, 0.95 * daylight, clamp(foam, 0.0, 1.0) * 0.7);

    float alpha = mix(0.45, 1.0, smoothstep(0.0, uDeepDepth * (uRiver ? 0.25 : 0.6), depth));
    alpha = max(alpha, max(fresnel, foam * 0.8)) * smoothstep(0.0, 0.12, depth) * vFade;
#ifdef HIGH
    c += uSunColor * 5.0 * pow(max(dot(reflected, uSunDirection), 0.0), 420.0) * sunlight(vPosition, vec3(0, 1, 0));
#endif
    color = vec4(toDisplay(fog(c, vPosition)), alpha);
}
)";

}  // namespace shaders
