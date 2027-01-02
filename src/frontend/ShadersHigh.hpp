#pragma once

// Shaders of the high quality only. The ones that are lit start with kCommon, with HIGH defined.
namespace shaders {

// Added to kCommon. Textures are those of Textures.hpp.
inline constexpr const char* kHighTools = R"(
uniform sampler2D uRockTexture, uSoftTexture;

// Slope (x, y, z) and height (w) of a texture laid on a surface from its three sides.
vec4 wrapped(sampler2D map, vec3 p, vec3 n) {
    vec3 w = pow(abs(n), vec3(5.0));
    w /= w.x + w.y + w.z;
    vec3 x = texture(map, p.zy).xyz, y = texture(map, p.xz).xyz, z = texture(map, p.xy).xyz;
    vec2 sx = x.xy * 2.0 - 1.0, sy = y.xy * 2.0 - 1.0, sz = z.xy * 2.0 - 1.0;
    return vec4(vec3(0.0, sx.y, sx.x) * w.x + vec3(sy.x, 0.0, sy.y) * w.y + vec3(sz.x, sz.y, 0.0) * w.z,
                x.z * w.x + y.z * w.y + z.z * w.z);
}

// Stone at all sizes: cliffs, blocks, grain. Changes the normal, returns the color; h: height, for what fills the cracks.
vec3 rockSurface(vec3 base, vec3 p, inout vec3 n, float away, out float h) {
    vec4 large = wrapped(uRockTexture, p * vec3(0.021, 0.028, 0.021), n);
    vec4 middle = wrapped(uRockTexture, p.zyx * vec3(0.083, 0.13, 0.083) + 0.37, n.zyx);
    vec4 small = wrapped(uRockTexture, p * 0.41 + 0.71, n);
    vec4 grain = wrapped(uRockTexture, p.yzx * 1.9 + 0.13, n.yzx);  // down to one millimeter
    float close = smoothstep(190.0, 40.0, away), closest = smoothstep(45.0, 8.0, away);
    vec3 slope = large.xyz * 1.0 + middle.zyx * 1.1 + small.xyz * 1.1 * close + grain.zxy * 0.9 * closest;
    n = normalize(n - (slope - n * dot(slope, n)) * 1.15);
    h = large.w * 0.5 + middle.w * 0.35 + small.w * 0.15;
    // Layers of slightly different stone.
    float layer = texture(uSoftTexture, vec2(p.y * 0.022 + large.w * 0.12, p.x * 0.0011 + p.z * 0.0009)).z;
    vec3 c = base * mix(vec3(0.74, 0.72, 0.72), vec3(1.22, 1.13, 1.02), smoothstep(0.25, 0.75, layer));
    return c * (0.10 + 1.60 * h * h + 0.45 * h) * mix(1.0, 0.45 + 1.05 * small.w, close) * mix(1.0, 0.50 + 1.0 * grain.w, closest);
}

// Snow: almost white, soft, blue in the shade, with crystals that shine one by one.
vec3 snowLight(vec3 base, vec3 position, vec3 n, vec3 toEye, float away) {
    vec3 shaded = light(base, position, n);
    float through = max(dot(n, uSunDirection) * 0.5 + 0.5, 0.0);
    shaded += base * vec3(0.03, 0.06, 0.12) * through;
    vec3 grid = floor(position * 55.0);
    vec2 cell = grid.xz + grid.y * vec2(17.0, 59.0);
    float crystal = hash(cell);
    float shine = pow(max(dot(normalize(n + (vec3(hash(cell + 3.1), hash(cell + 7.7), hash(cell + 13.9)) - 0.5) * 1.3), normalize(uSunDirection + toEye)), 0.0), 180.0);
    return shaded + uSunColor * shine * step(0.8, crystal) * 2.5 * smoothstep(30.0, 6.0, away);
}

vec3 meadowColor(vec3 grass, vec3 dry, vec2 p) {
    float broad = valueNoise(p * 0.045), patches = texture(uSoftTexture, p * 0.013).z;
    return mix(grass * vec3(0.66, 0.58, 0.72), dry * vec3(0.76, 0.66, 0.74), smoothstep(0.3, 0.85, broad * 0.6 + patches * 0.45));
}
)";

inline constexpr const char* kTerrainHighFragment = R"(
in vec3 vPosition, vNormal;
in float vRiverDistance;
out vec4 color;
uniform vec3 uSand, uGrass, uDryGrass, uRock, uSnow;
uniform float uSeaLevel, uSandHeight, uSnowHeight, uGrassDistance;
uniform sampler2D uGravelTexture;
void main() {
    vec3 flatNormal = normalize(vNormal), toEye = uEye - vPosition;
    float away = length(toEye), altitude = vPosition.y - uSeaLevel;
    toEye /= away;
    vec4 soft = texture(uSoftTexture, vPosition.xz * 0.031), softSmall = texture(uSoftTexture, vPosition.zx * 0.19 + 0.3);
    float fine = soft.z * 0.6 + softSmall.z * 0.4;

    vec3 rockNormal = flatNormal;
    float rockHeight;
    vec3 rock = rockSurface(uRock, vPosition, rockNormal, away, rockHeight);

    // Gravel that has rolled down gathers in the hollows and on the gentler slopes.
    float loose = smoothstep(0.42, 0.66, texture(uSoftTexture, vPosition.xz * 0.047 + 0.6).z * 0.75 + softSmall.z * 0.35 + (0.5 - rockHeight) * 0.5) * smoothstep(0.45, 0.72, flatNormal.y) * smoothstep(150.0, 50.0, away);
    if (loose > 0.0) {
        vec4 coarse = wrapped(uGravelTexture, vPosition * 0.42, flatNormal), thin = wrapped(uGravelTexture, vPosition.zyx * 1.37 + 0.5, flatNormal.zyx);
        vec3 slope = coarse.xyz * 1.3 + thin.zyx * 0.9 * smoothstep(50.0, 12.0, away);
        float near = smoothstep(28.0, 5.0, away);
        vec4 dust = wrapped(uGravelTexture, vPosition.yzx * 4.7 + 0.2, flatNormal.yzx);
        slope += dust.zxy * 0.8 * near;
        float stones = (coarse.w * 0.7 + thin.w * 0.3) * mix(1.0, 0.62 + 0.85 * dust.w, near), own = valueNoise(vPosition.xz * 9.0 + vPosition.y * 7.0);
        rock = mix(rock, uRock * mix(vec3(0.72, 0.74, 0.78), vec3(1.25, 1.15, 1.02), own) * (0.10 + 1.75 * stones), loose);
        rockNormal = normalize(mix(rockNormal, normalize(flatNormal - slope * 1.1), loose));
        rockHeight = mix(rockHeight, stones, loose * 0.6);
    }

    // Earth and short grass, under the blades.
    vec3 meadow = meadowColor(uGrass, uDryGrass, vPosition.xz);
    float underBlades = smoothstep(uGrassDistance, uGrassDistance * 0.15, away);
    meadow *= mix(0.42 + 0.75 * softSmall.z * (0.6 + 0.8 * soft.z), 0.34 + 0.35 * softSmall.z, underBlades * smoothstep(0.70, 0.82, flatNormal.y));
    vec3 meadowNormal = normalize(flatNormal - vec3(soft.x * 2.0 - 1.0, 0.0, soft.y * 2.0 - 1.0) * 0.35 - vec3(softSmall.x * 2.0 - 1.0, 0.0, softSmall.y * 2.0 - 1.0) * 0.3);

    // Grass climbs between the stones, where it finds some earth.
    float bare = max(smoothstep(0.50, 0.80, altitude / uSnowHeight + (fine - 0.5) * 0.35), smoothstep(0.86, 0.70, flatNormal.y + (fine - 0.5) * 0.16));
    bare = smoothstep(0.38, 0.62, bare + (rockHeight - 0.5) * 1.3 + (softSmall.z - 0.5) * 0.5);
    vec3 c = mix(meadow, rock, bare), n = normalize(mix(meadowNormal, rockNormal, bare));

    vec3 sand = uSand * (0.78 + 0.35 * fine);
    float beach = smoothstep(uSandHeight + 0.7, uSandHeight - 0.5, altitude + (fine - 0.5) * 1.6);
    vec3 sandNormal = normalize(flatNormal - vec3(softSmall.x * 2.0 - 1.0, 0.0, softSmall.y * 2.0 - 1.0) * 0.25);
    float wet = smoothstep(0.55, 0.05, altitude);
    sand *= mix(1.0, 0.55, wet);
    c = mix(c, sand, beach);
    n = normalize(mix(n, sandNormal, beach));
    // River bed and banks: round stones in the sand.
    float bed = smoothstep(1.5, 0.3, vRiverDistance + (fine - 0.5) * 1.5) * smoothstep(-0.5, 1.0, altitude);
    vec4 pebbles = texture(uRockTexture, vPosition.xz * 0.23);
    c = mix(c, mix(uSand, uRock, 0.35 + 0.6 * pebbles.z) * (0.35 + 0.6 * pebbles.z), bed);
    n = normalize(mix(n, normalize(flatNormal - vec3(pebbles.x * 2.0 - 1.0, 0.0, pebbles.y * 2.0 - 1.0) * 0.7), bed));

    // Snow stays on gentle slopes, higher on the sides that the sun warms, and lower in the cracks.
    float sunny = dot(normalize(vec3(flatNormal.x, 0.001, flatNormal.z)), normalize(vec3(uSunDirection.x, 0.0, uSunDirection.z)));
    float height = altitude - uSnowHeight + (soft.z - 0.5) * 14.0 - sunny * 4.0;
    float holds = smoothstep(0.30, 0.62, flatNormal.y + 0.22 * smoothstep(-4.0, 14.0, height));
    float cover = smoothstep(-17.0, 3.0, height) * holds;
    float snow = smoothstep(0.0, 0.11, cover * 1.45 - rockHeight * 0.95 - (softSmall.z - 0.5) * 0.25);
    vec3 lit = light(c, vPosition, n);
    if (wet * beach > 0.0) lit += skyColor(reflect(-toEye, flatNormal)) * wet * beach * (0.04 + 0.5 * pow(1.0 - max(dot(flatNormal, toEye), 0.0), 5.0));
    if (snow > 0.0) {
        float deep = smoothstep(0.3, 1.0, cover);  // it hides the shape of the stone
        vec3 drifts = vec3(soft.x + softSmall.x * 0.5 - 0.75, 0.0, soft.y + softSmall.y * 0.5 - 0.75);
        vec3 snowNormal = normalize(mix(rockNormal, flatNormal, 0.55 + 0.4 * deep) - drifts * 0.32);
        lit = mix(lit, snowLight(uSnow * 0.93, vPosition, snowNormal, toEye, away), snow);
    }
    color = vec4(fog(lit, vPosition), 1.0);
}
)";

// The wind that runs over the whole island: the grass, the leaves and the fruits follow the same gusts.
inline constexpr const char* kWind = R"(
const vec2 kBlow = vec2(0.86, 0.51);
float gustAt(vec2 place) { return texture(uSoftTexture, place * 0.011 - kBlow * uTime * 0.055).z * 2.6 - 0.95; }
)";

// Bark, needles, leaves and oranges.
inline constexpr const char* kPlantVertex = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 iPosition;
layout(location = 3) in vec3 iScale;
layout(location = 4) in float iYaw;
layout(location = 5) in vec3 iColor;
layout(location = 6) in vec2 aLife;  // shade, sway
layout(location = 7) in vec2 aLeaf;  // see PlantVertex
uniform mat4 uViewProjection;
uniform float uWind;
uniform int uKind;  // 0 bark, 1 needles, 2 leaves, 3 oranges
centroid out vec3 vPosition, vNormal, vColor;
centroid out float vShade, vSway;
centroid out vec2 vLeaf;
vec3 turn(vec3 v) {
    float c = cos(iYaw), s = sin(iYaw);
    return vec3(c * v.x + s * v.z, v.y, c * v.z - s * v.x);
}
void main() {
    vPosition = iPosition + turn(aPosition * iScale);
    if (aLife.y > 0.0 && uWind > 0.0) {
        // Each leaf trembles alone, an orange moves in one piece.
        vec3 place = uKind == 3 ? iPosition : vPosition;
        float wave = gustAt(place.xz), phase = dot(place, vec3(5.1, 3.3, 4.3));
        vec2 lean = kBlow * (wave * 0.16 + sin(uTime * 1.7 + iPosition.x) * 0.03);
        float flutter = (uKind == 3 ? 0.012 : 0.030) * (0.6 + 0.9 * max(wave, 0.0));
        vec3 tremble = vec3(sin(uTime * 4.1 + phase), 0.8 * sin(uTime * 5.3 + phase * 1.3), cos(uTime * 3.7 + phase * 0.8)) * flutter;
        vPosition += (vec3(lean.x, -0.25 * abs(wave) * 0.16, lean.y) + tremble) * aLife.y * uWind;
    }
    vNormal = turn(aNormal / iScale);
    vShade = aLife.x;
    vSway = aLife.y;
    vLeaf = aLeaf;
    vColor = pow(iColor, vec3(2.2));  // to linear
    gl_Position = uViewProjection * vec4(vPosition, 1.0);
}
)";
inline constexpr const char* kPlantFragment = R"(
centroid in vec3 vPosition, vNormal, vColor;
centroid in float vShade, vSway;
centroid in vec2 vLeaf;
out vec4 color;
uniform int uKind;
uniform sampler2D uGravelTexture;
void main() {
    vec3 n = normalize(vNormal), toEye = normalize(uEye - vPosition), c = vColor;
    float shine = 24.0, gloss = 0.05;
    if (uKind == 3 && vLeaf == vec2(0.0)) {
        // Skin of an orange: small pores, a little wax, and light that enters under the skin.
        vec4 pores = wrapped(uGravelTexture, n * 1.1 + vColor.g * 9.0, n);
        vec3 bumpy = normalize(n + pores.xyz * 0.75);
        float side = valueNoise(n.xz * 2.5 + n.y * 2.0 + vColor.g * 50.0);
        c *= mix(vec3(0.95, 0.90, 0.8), vec3(1.10, 1.28, 1.2), side) * (1.12 - 0.26 * pores.w);
        c = mix(c, vec3(0.30, 0.32, 0.03), 0.55 * smoothstep(0.90, 0.995, n.y));
        vec3 skin = light(c, vPosition, bumpy);
        float sun = sunlight(vPosition, n);
        skin += c * uSunColor * 0.16 * sun * (dot(n, uSunDirection) * 0.5 + 0.5);
        skin += uSunColor * 0.30 * sun * pow(max(dot(bumpy, normalize(uSunDirection + toEye)), 0.0), 38.0);
        skin += uSkyHorizon * 0.10 * pow(1.0 - max(dot(n, toEye), 0.0), 4.0);
        color = vec4(fog(skin, vPosition), 1.0);
        return;
    }
    if (uKind == 3) c = vec3(0.07, 0.15, 0.025);
    if (uKind >= 2 && vLeaf != vec2(0.0)) {
        // Rib and veins, paler than the leaf, with the skin slightly raised between them.
        float side = abs(vLeaf.x), vein = abs(fract(vLeaf.y * 7.0 - side * 1.6) - 0.5), close = smoothstep(16.0, 3.0, distance(uEye, vPosition));
        float rib = smoothstep(0.10, 0.02, side);
        c *= mix(1.0, 0.86 + 0.30 * vein, close);
        c = mix(c, c * vec3(1.7, 1.45, 1.5) + 0.01, max(rib, 0.45 * smoothstep(0.07, 0.01, vein)) * close);
        shine = 40.0;
        gloss = 0.16;
    }
    if (uKind == 0) {
        vec4 rough = wrapped(uRockTexture, vPosition * vec3(0.55, 0.10, 0.55), n);
        n = normalize(n - rough.xyz * 0.9);
        color = vec4(fog(light(c * (0.25 + 1.1 * rough.w) * vShade, vPosition, n), vPosition), 1.0);
        return;
    }
    // Every leaf has its own green, and the young ones at the end are lighter.
    float own = valueNoise(vPosition.xz * 5.0 + vPosition.y * 3.0);
    c *= mix(vec3(0.72, 0.66, 0.72), vec3(1.22, 0.98, 0.95), own) * vShade;
    vec3 lit = light(c, vPosition, n);
    // The sun shines through the leaves when it is behind them.
    float through = pow(max(dot(-toEye, uSunDirection), 0.0), 3.0) * 0.9 + 0.12;
    float sun = sunlight(vPosition, n);
    lit += c * vec3(1.0, 1.15, 0.35) * uSunColor * through * vShade * sun * min(vSway * 2.0, 1.0);
    lit += uSunColor * gloss * pow(max(dot(n, normalize(uSunDirection + toEye)), 0.0), shine) * sun * vShade;
    color = vec4(fog(lit, vPosition), 1.0);
}
)";

// Blades of grass, and a few flowers. Calculated from the map of the heights.
inline constexpr const char* kGrassVertex = R"(
layout(location = 0) in vec4 aBlade;  // place in the tile, rank, chance
layout(location = 1) in vec2 aPart;   // up, side
layout(location = 2) in vec2 iTile;
uniform mat4 uViewProjection;
uniform sampler2D uHeightMap, uMeadow;
uniform float uTerrainSize, uHeightMapSize, uTile, uGrassDistance, uGrassHeight, uWind;
uniform vec3 uGrass, uDryGrass;
uniform vec4 uBodies[24];  // creatures: place, size
uniform int uBodyCount;
centroid out vec3 vPosition, vColor;
void main() {
    // Each tile is turned another way.
    vec2 place = aBlade.xy, kind = vec2(hash(iTile * 0.37), hash(iTile * 0.71 + 5.0));
    if (kind.x > 0.5) place = place.yx;
    if (kind.y > 0.5) place.x = 1.0 - place.x;
    vec2 root = iTile + place * uTile;
    vec2 map = ((root / uTerrainSize + 0.5) * (uHeightMapSize - 1.0) + 0.5) / uHeightMapSize;
    vec3 ground = vec3(root.x, textureLod(uHeightMap, map, 0.0).r, root.y);
    float away = distance(uEye, ground);

    float kept = 1.0 / (1.0 + away * away / 400.0) * smoothstep(uGrassDistance, uGrassDistance * 0.75, away);
    float size = smoothstep(0.0, 0.25, 1.0 - aBlade.z / max(kept, 0.0001));
    float meadow = textureLod(uMeadow, map, 0.0).r;  // fewer blades at the edges, and smaller ones
    size *= smoothstep(0.0, 0.3, meadow - aBlade.w * 0.75) * (0.5 + 0.5 * meadow);
    if (size < 0.03) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); return; }  // outside of the view

    float own = hash(root * 13.7), turn = own * 6.2832, patches = valueNoise(root * 0.21), tuft = valueNoise(root * 1.9);
    bool flower = aBlade.w < 0.022 * smoothstep(0.5, 0.75, valueNoise(root * 0.06 + 9.0));
    // Every length: many short blades, some long ones, and a few stalks that stand out.
    float chance = hash(root * 7.3 + 2.0), length_ = 0.14 + 1.75 * pow(chance, 2.4) + 0.9 * smoothstep(0.95, 1.0, chance);
    float height = uGrassHeight * (length_ * (0.45 + 0.55 * patches + 0.95 * tuft) + 0.10) * size * (flower ? 0.6 + 0.5 / length_ : 1.0);
    float up = aPart.x, wide = 0.008 + 0.006 * own + 0.004 * min(length_, 1.2);
    wide *= min(1.0 / sqrt(max(kept, 0.02)), 5.0);  // the remaining ones cover as much ground

    // Waves of wind that run over the meadow.
    float wave = gustAt(root);
    float flutter = sin(uTime * (3.0 + 2.0 * own) + turn * 3.0 + root.x) * (0.14 + 0.16 * max(wave, 0.0));
    vec2 lean = vec2(cos(turn), sin(turn)) * (0.20 + 0.30 * aBlade.w) + kBlow * (wave * 0.85 + flutter) * uWind;
    for (int i = 0; i < uBodyCount; ++i) {
        vec2 from = root - uBodies[i].xz;
        float press = smoothstep(uBodies[i].w, uBodies[i].w * 0.45, length(from)) * step(abs(ground.y - uBodies[i].y), 1.5);
        height *= 1.0 - 0.72 * press;
        lean += normalize(from + 0.001) * press * 1.2;
    }
    float bend = min(length(lean), 1.3);
    vec3 tip = vec3(lean.x, 0.0, lean.y) * height * 0.75;
    vec3 along = tip * up * up + vec3(0.0, height * up * (1.0 - 0.22 * bend * up), 0.0);
    // Turned partly to the eye, or it would vanish when seen from its edge.
    vec3 toEye = normalize(uEye - ground), facing = normalize(cross(vec3(0, 1, 0), toEye) + 0.7 * vec3(cos(turn), 0.0, sin(turn)));
    float shape = flower ? (up > 0.7 ? 1.9 : 0.35) : 1.0 - up * up * 0.75;
    vPosition = ground + along + facing * aPart.y * wide * shape;

    vec3 c = meadowColor(uGrass, uDryGrass, root) * mix(0.80, 1.28, own);
    c = mix(c, uDryGrass * vec3(1.15, 0.95, 0.6), step(0.90, own) * 0.6);
    c *= mix(0.30, 1.22, up) * (0.92 + 0.22 * wave);
    if (flower && up > 0.7) {
        float which = hash(floor(root * 0.12) + 3.0);
        c = which < 0.35 ? vec3(0.95, 0.93, 0.86) : which < 0.65 ? vec3(0.95, 0.68, 0.05) : which < 0.85 ? vec3(0.45, 0.22, 0.75) : vec3(0.85, 0.10, 0.10);
    }
    // Lit as a whole from above: one blade has no visible side.
    vec3 n = normalize(vec3(lean.x * 0.35, 1.0, lean.y * 0.35));
    float sun = sunlight(ground + vec3(0.0, 0.1, 0.0), vec3(0, 1, 0));
    float through = pow(max(dot(-toEye, uSunDirection), 0.0), 2.0);
    vec3 ambient = vec3(0.78, 0.86, 0.95) * uAmbient;
    vec3 shine = uSunColor * 0.05 * up * pow(max(dot(normalize(vec3(lean.x, 0.9, lean.y)), normalize(uSunDirection + toEye)), 0.0), 12.0);
    vColor = c * (ambient + uSunColor * uSunIntensity * sun * (max(dot(n, uSunDirection), 0.0) + up * (0.15 + through))) + shine * sun;
    gl_Position = uViewProjection * vec4(vPosition, 1.0);
}
)";
inline constexpr const char* kGrassFragment = R"(
centroid in vec3 vPosition, vColor;
out vec4 color;
void main() { color = vec4(fog(vColor, vPosition), 1.0); }
)";

inline constexpr const char* kStoneFragment = R"(
in vec3 vPosition, vNormal, vColor;
out vec4 color;
uniform float uSeaLevel, uSnowHeight;
uniform vec3 uSnow, uGrass;
void main() {
    vec3 n = normalize(vNormal), toEye = uEye - vPosition, flatNormal = n;
    float away = length(toEye), h, altitude = vPosition.y - uSeaLevel;
    toEye /= away;
    vec3 c = rockSurface(vColor, vPosition * 2.3, n, away * 0.5, h) * 1.12;
    float soft = texture(uSoftTexture, vPosition.xz * 0.031).z, patches = texture(uSoftTexture, vPosition.xz * 0.37 + vPosition.y * 0.2).z;
    float moss = smoothstep(0.50, 0.62, patches) * smoothstep(0.1, 0.7, flatNormal.y) * smoothstep(0.75, 0.4, altitude / uSnowHeight);
    c = mix(c, uGrass * vec3(0.34, 0.40, 0.22), moss * 0.75);
    vec3 lit = light(c, vPosition, n);
    float snow = smoothstep(-14.0, 3.0, altitude - uSnowHeight + (soft - 0.5) * 16.0) * smoothstep(0.35, 0.65, flatNormal.y + (h - 0.5) * 0.3);
    if (snow > 0.0) lit = mix(lit, snowLight(uSnow * 0.93, vPosition, flatNormal, toEye, away), smoothstep(0.2, 0.5, snow));
    color = vec4(fog(lit, vPosition), 1.0);
}
)";

// Hairs: the body is drawn again in thin layers, each a little farther from the skin, with a hole
// between the hairs.
inline constexpr const char* kFurFragment = R"(
in vec3 vPosition, vNormal, vColor, vBody;
in float vFur, vLayer;
out vec4 color;
uniform float uFurDensity, uFurDistance;
void main() {
    float away = distance(uEye, vPosition);
    if (vFur < 0.6) discard;
    vec3 p = vBody * uFurDensity, cell = floor(p), middle = fract(p) - 0.5;
    float own = hash(cell.xz + cell.y * 17.13), width = 1.0 - vLayer / (0.35 + 0.65 * own);
    // Tufts that hold together, longer and shorter.
    float tuft = valueNoise(vBody.xz * 22.0 + vBody.y * 13.0);
    width -= (1.0 - tuft) * vLayer * 0.7;
    if (width <= 0.0 || length(middle) > 0.25 + 0.62 * width || vLayer > smoothstep(uFurDistance, uFurDistance * 0.5, away)) discard;
    vec3 n = normalize(vNormal), toEye = normalize(uEye - vPosition);
    vec3 c = vColor * mix(0.42, 1.25, vLayer) * mix(0.78, 1.22, own) * mix(0.82, 1.12, tuft);
    vec3 lit = light(c, vPosition, n);
    float outline = pow(1.0 - max(dot(n, toEye), 0.0), 3.0), sun = max(dot(n, uSunDirection) * 0.5 + 0.5, 0.0);
    lit += (vColor + 0.03) * outline * vLayer * (uSkyHorizon * 0.35 + uSunColor * 0.4 * sun);
    color = vec4(fog(lit, vPosition), 1.0);
}
)";

inline constexpr const char* kScreenVertex = R"(#version 330 core
out vec2 vPlace;
void main() {
    vPlace = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(vPlace * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Less light of the sky in the corners and between close things. Writes the distance too, for the blur.
inline constexpr const char* kCornerFragment = R"(#version 330 core
in vec2 vPlace;
out vec4 color;
uniform sampler2D uDepth;
uniform vec3 uLens, uView;  // near and far planes; half size of the view at 1 m
float distanceAt(vec2 p) {
    float z = texture(uDepth, p).r * 2.0 - 1.0;
    return 2.0 * uLens.x * uLens.y / (uLens.y + uLens.x - z * (uLens.y - uLens.x));
}
vec3 positionAt(vec2 p) {
    float d = distanceAt(p);
    return vec3((p * 2.0 - 1.0) * uView.xy * d, -d);
}
void main() {
    vec3 p = positionAt(vPlace);
    if (-p.z > 400.0) { color = vec4(1.0, 400.0, 0.0, 1.0); return; }
    vec2 texel = 1.0 / vec2(textureSize(uDepth, 0));
    vec3 right = positionAt(vPlace + vec2(texel.x, 0)) - p, left = p - positionAt(vPlace - vec2(texel.x, 0));
    vec3 up = positionAt(vPlace + vec2(0, texel.y)) - p, down = p - positionAt(vPlace - vec2(0, texel.y));
    vec3 n = normalize(cross(abs(right.z) < abs(left.z) ? right : left, abs(up.z) < abs(down.z) ? up : down));
    float radius = mix(0.6, 3.0, smoothstep(5.0, 120.0, -p.z));
    vec2 reach = radius / (-p.z * uView.xy) * 0.5;
    reach *= min(1.0, 0.12 / max(reach.x, reach.y));
    float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832, hidden = 0.0;
    const int kSamples = 16;
    for (int i = 0; i < kSamples; ++i) {
        float a = turn + float(i) * 2.39996, r = sqrt((float(i) + 0.5) / float(kSamples));
        vec3 to = positionAt(vPlace + vec2(cos(a), sin(a)) * r * reach) - p;
        float d = length(to);
        hidden += max(dot(n, to / max(d, 0.0001)) - 0.12, 0.0) * smoothstep(radius * 1.6, radius * 0.3, d);
    }
    color = vec4(max(1.0 - 2.1 * hidden / float(kSamples), 0.0), -p.z, 0.0, 1.0);
}
)";
inline constexpr const char* kCornerBlurFragment = R"(#version 330 core
in vec2 vPlace;
out vec4 color;
uniform sampler2D uImage;
void main() {
    vec2 texel = 1.0 / vec2(textureSize(uImage, 0)), middle = texture(uImage, vPlace).xy;
    float sum = 0.0, total = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            vec2 s = texture(uImage, vPlace + vec2(x, y) * texel).xy;
            float w = exp(-abs(s.y - middle.y) / (0.03 * middle.y + 0.05));
            sum += s.x * w;
            total += w;
        }
    color = vec4(sum / total, middle.y, 0.0, 1.0);
}
)";

inline constexpr const char* kSmallerFragment = R"(#version 330 core
in vec2 vPlace;
out vec4 color;
uniform sampler2D uImage;
uniform bool uFirst;
void main() {
    vec2 t = 1.0 / vec2(textureSize(uImage, 0));
    vec3 sum = texture(uImage, vPlace).rgb * 4.0;
    for (int i = 0; i < 4; ++i) sum += texture(uImage, vPlace + vec2(i & 1, i >> 1) * 2.0 * t - t).rgb;
    sum /= 8.0;
    if (uFirst) sum = min(sum, vec3(12.0));  // one very bright point must not flash
    color = vec4(sum, 1.0);
}
)";
inline constexpr const char* kLargerFragment = R"(#version 330 core
in vec2 vPlace;
out vec4 color;
uniform sampler2D uImage;
void main() {
    vec2 t = 1.0 / vec2(textureSize(uImage, 0));
    vec3 sum = texture(uImage, vPlace).rgb * 4.0;
    for (int i = 0; i < 4; ++i) {
        vec2 corner = vec2(i & 1, i >> 1) * 2.0 - 1.0;
        sum += texture(uImage, vPlace + corner * t).rgb;
        sum += texture(uImage, vPlace + (i < 2 ? vec2(corner.x, 0.0) : vec2(0.0, float(i - 2) * 2.0 - 1.0)) * t).rgb * 2.0;
    }
    color = vec4(sum / 16.0, 1.0);
}
)";

// From light to screen: very bright colors become softly white, like on a photo.
inline constexpr const char* kFinalFragment = R"(#version 330 core
in vec2 vPlace;
out vec4 color;
uniform sampler2D uScene, uGlow, uCorners;
uniform float uExposure, uBloom, uCornerStrength;
vec3 film(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
    vec3 c = texture(uScene, vPlace).rgb * mix(1.0, texture(uCorners, vPlace).r, uCornerStrength);
    c = c + texture(uGlow, vPlace).rgb * uBloom;
    c = film(c * uExposure * 0.78);
    float grey = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = max(mix(vec3(grey), c, 1.08), 0.0);
    vec2 edge = vPlace - 0.5;
    c *= 1.0 - 0.35 * dot(edge, edge);
    c = pow(c, vec3(1.0 / 2.2));
    // Hides the steps between two close colors in the sky.
    c += (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
    color = vec4(c, 1.0);
}
)";

}  // namespace shaders
