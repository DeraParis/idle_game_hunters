#include "frontend/Sculpture.hpp"

#include <array>
#include <limits>

#include "core/Parallel.hpp"

float Sculpture::Part::distance(Vec3 p) const {
    if (!isCone) {
        p = p - a;
        if (tilt != 0) {
            const float c = std::cos(tilt), s = std::sin(tilt);
            p = {p.x, c * p.y - s * p.z, s * p.y + c * p.z};
        }
        const Vec3 unit{p.x / b.x, p.y / b.y, p.z / b.z}, slope{unit.x / b.x, unit.y / b.y, unit.z / b.z};
        const float k = length(unit), g = length(slope);
        return g > 1e-6f ? k * (k - 1) / g : -std::min({b.x, b.y, b.z});
    }
    const Vec3 axis = b - a;
    const float t = std::clamp(dot(p - a, axis) / dot(axis, axis), 0.0f, 1.0f);
    return std::max(length(p - a - axis * t) - mix(ra, rb, t), lowest - p.y);
}

void Sculpture::ellipsoid(Vec3 center, Vec3 radii, Vec3 color, float blend, float tilt, Joint joint, float fur) {
    parts_.push_back({false, center, radii, 0, 0, color, blend, tilt, joint, fur});
}
void Sculpture::cone(Vec3 from, Vec3 to, float fromRadius, float toRadius, Vec3 color, float blend, Joint joint, float fur) {
    parts_.push_back({true, from, to, fromRadius, toRadius, color, blend, 0, joint, fur});
}
void Sculpture::paint(Vec3 center, Vec3 radii, Vec3 color, float softness, float fur) {
    paints_.push_back({false, center, radii, 0, 0, color, softness, 0, {}, fur});
}

float Sculpture::distance(Vec3 p) const {
    float d = std::numeric_limits<float>::max();
    for (const Part& part : parts_) {
        const float other = part.distance(p), h = std::max(part.blend - std::abs(d - other), 0.0f);
        d = std::min(d, other) - (part.blend > 0 ? h * h / (4 * part.blend) : 0);
    }
    return d;
}

WalkerVertex Sculpture::vertex(Vec3 p, float detail) const {
    const float e = detail * 0.5f;
    WalkerVertex v;
    v.position = p;
    v.normal = normalize(Vec3{distance({p.x + e, p.y, p.z}) - distance({p.x - e, p.y, p.z}),
                              distance({p.x, p.y + e, p.z}) - distance({p.x, p.y - e, p.z}),
                              distance({p.x, p.y, p.z + e}) - distance({p.x, p.y, p.z - e})});
    float total = 0, colors = 0, heaviest = 0;
    for (const Part& part : parts_) {
        const float away = std::max(part.distance(p), 0.0f);
        const float weight = std::exp(-away / (0.25f * part.blend + 0.004f));
        const float color = std::exp(-away / (2.5f * part.blend * part.blend + 0.0015f));  // sharper between thin parts
        total += weight;
        colors += color;
        v.color = v.color + part.color * color;
        v.fur += part.fur * color;
        v.swing += part.joint.swing * weight;
        if (part.joint.swing != 0 && weight > heaviest) heaviest = weight, v.jointY = part.joint.y, v.jointZ = part.joint.z;
    }
    if (colors > 0) v.color = v.color * (1 / colors), v.fur /= colors;
    if (total > 0) v.swing /= total;
    for (const Part& paint : paints_) {
        const float part = smoothstep(paint.blend, -paint.blend, paint.distance(p));
        v.color = v.color + (paint.color - v.color) * part;
        v.fur = mix(v.fur, paint.fur, part);
    }
    return v;
}

void Sculpture::ball(Vec3 center, Vec3 radii, Vec3 color, Joint joint, float fur) {
    const uint32_t kRings = fine_ ? 20 : 8, kSides = fine_ ? 32 : 12;
    const uint32_t first = uint32_t(details_.vertices.size());
    for (uint32_t r = 0; r <= kRings; ++r)
        for (uint32_t s = 0; s < kSides; ++s) {
            const float a = float(r) * kPi / float(kRings), t = float(s) * 2 * kPi / float(kSides);
            const Vec3 n{std::sin(a) * std::cos(t), std::cos(a), std::sin(a) * std::sin(t)};
            details_.vertices.push_back({center + Vec3{n.x * radii.x, n.y * radii.y, n.z * radii.z},
                                         normalize(Vec3{n.x / radii.x, n.y / radii.y, n.z / radii.z}), color, joint.swing, joint.y, joint.z, fur});
        }
    for (uint32_t r = 0; r < kRings; ++r)
        for (uint32_t s = 0; s < kSides; ++s) {
            const uint32_t a = first + r * kSides + s, b = first + r * kSides + (s + 1) % kSides;
            details_.indices.insert(details_.indices.end(), {a, b, a + kSides, b, b + kSides, a + kSides});
        }
}

void Sculpture::tube(const std::vector<Vec3>& points, float fromRadius, float toRadius, Vec3 color, int ridges, Joint joint, float fur) {
    const uint32_t kSides = fine_ ? 24 : 10;
    const int parts = int(points.size()) - 1, steps = std::max(parts * (fine_ ? 12 : 5), ridges * (fine_ ? 10 : 4));
    // A smooth curve through the points.
    const auto at = [&](float t) {
        const float place = std::clamp(t, 0.0f, 1.0f) * float(parts);
        const int i = std::min(int(place), parts - 1);
        const float f = place - float(i);
        const Vec3 b = points[size_t(i)], c = points[size_t(i + 1)];
        const Vec3 a = i > 0 ? points[size_t(i - 1)] : b * 2 - c, d = i + 2 <= parts ? points[size_t(i + 2)] : c * 2 - b;
        return (b * 2 + (c - a) * f + (a * 2 - b * 5 + c * 4 - d) * (f * f) + (b * 3 - a - c * 3 + d) * (f * f * f)) * 0.5f;
    };
    const uint32_t first = uint32_t(details_.vertices.size());
    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        const Vec3 center = at(t), axis = normalize(at(t + 0.01f) - at(t - 0.01f));
        const Vec3 u = normalize(cross(axis, std::abs(axis.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0})), v = cross(axis, u);
        const float ridge = ridges ? 0.5f + 0.5f * std::cos(t * float(ridges) * 2 * kPi) : 0;
        const float radius = i == steps ? 0 : mix(fromRadius, toRadius, t) * (1 - 0.18f * ridge);
        for (uint32_t s = 0; s < kSides; ++s) {
            const float a = float(s) * 2 * kPi / float(kSides);
            const Vec3 n = u * std::cos(a) + v * std::sin(a);
            details_.vertices.push_back({center + n * radius, i == steps ? axis : n, color * (1 - 0.35f * ridge), joint.swing, joint.y, joint.z, fur});
        }
    }
    for (uint32_t i = 0; i < uint32_t(steps); ++i)
        for (uint32_t s = 0; s < kSides; ++s) {
            const uint32_t a = first + i * kSides + s, b = first + i * kSides + (s + 1) % kSides;
            details_.indices.insert(details_.indices.end(), {a, b, a + kSides, b, b + kSides, a + kSides});
        }
}

// Surface nets: one vertex in each small cube that the skin crosses, linked to its neighbours.
WalkerMesh Sculpture::mesh(float detail) const {
    Vec3 low{1e9f, 1e9f, 1e9f}, high = low * -1;
    for (const Part& part : parts_) {
        const float r = std::max(part.ra, part.rb), wide = std::max(part.b.y, part.b.z);
        const Vec3 reach = part.isCone ? Vec3{r, r, r} : Vec3{part.b.x, part.tilt != 0 ? wide : part.b.y, part.tilt != 0 ? wide : part.b.z};
        for (const Vec3 p : {part.a, part.isCone ? part.b : part.a}) {
            low = {std::min(low.x, p.x - reach.x), std::min(low.y, p.y - reach.y), std::min(low.z, p.z - reach.z)};
            high = {std::max(high.x, p.x + reach.x), std::max(high.y, p.y + reach.y), std::max(high.z, p.z + reach.z)};
        }
    }
    const float margin = 2.5f * detail + 0.04f;
    low = low - Vec3{margin, margin, margin};
    high = high + Vec3{margin, margin, margin};
    const int nx = int((high.x - low.x) / detail) + 2, ny = int((high.y - low.y) / detail) + 2, nz = int((high.z - low.z) / detail) + 2;
    const auto index = [&](int x, int y, int z) { return size_t(z) * size_t(ny) * size_t(nx) + size_t(y) * size_t(nx) + size_t(x); };
    const auto corner = [&](int x, int y, int z) { return low + Vec3{float(x), float(y), float(z)} * detail; };
    std::vector<float> field(size_t(nx) * size_t(ny) * size_t(nz));
    // Far from the skin only the side matters: one calculation is enough for a whole block.
    constexpr int kBlock = 6;
    const float near = 1.75f * detail * float(kBlock) + 0.03f;
    parallelRows((nz + kBlock - 1) / kBlock, [&](int block) {
        const int z0 = block * kBlock, z1 = std::min(z0 + kBlock, nz);
        for (int y0 = 0; y0 < ny; y0 += kBlock)
            for (int x0 = 0; x0 < nx; x0 += kBlock) {
                const float middle = distance(corner(x0, y0, z0) + Vec3{1, 1, 1} * (detail * float(kBlock - 1) / 2));
                for (int z = z0; z < z1; ++z)
                    for (int y = y0; y < std::min(y0 + kBlock, ny); ++y)
                        for (int x = x0; x < std::min(x0 + kBlock, nx); ++x) field[index(x, y, z)] = std::abs(middle) > near ? middle : distance(corner(x, y, z));
            }
    });

    WalkerMesh out;
    std::vector<uint32_t> ids(field.size());
    std::vector<Vec3> places;
    for (int z = 0; z + 1 < nz; ++z)
        for (int y = 0; y + 1 < ny; ++y)
            for (int x = 0; x + 1 < nx; ++x) {
                std::array<float, 8> d;
                int inside = 0;
                for (int i = 0; i < 8; ++i) {
                    d[size_t(i)] = field[index(x + (i & 1), y + (i >> 1 & 1), z + (i >> 2))];
                    inside += d[size_t(i)] < 0;
                }
                if (inside == 0 || inside == 8) continue;
                Vec3 sum;
                int crossings = 0;
                for (int i = 0; i < 8; ++i)
                    for (const int axis : {1, 2, 4}) {
                        const int j = i | axis;
                        if (j == i || (d[size_t(i)] < 0) == (d[size_t(j)] < 0)) continue;
                        const float t = d[size_t(i)] / (d[size_t(i)] - d[size_t(j)]);
                        const Vec3 a{float(i & 1), float(i >> 1 & 1), float(i >> 2)}, b{float(j & 1), float(j >> 1 & 1), float(j >> 2)};
                        sum = sum + a + (b - a) * t;
                        ++crossings;
                    }
                ids[index(x, y, z)] = uint32_t(places.size());
                places.push_back(corner(x, y, z) + sum * (detail / float(crossings)));
            }
    out.vertices.resize(places.size());
    parallelRows(int(places.size()), [&](int i) { out.vertices[size_t(i)] = vertex(places[size_t(i)], detail); });

    const auto quad = [&](size_t a, size_t b, size_t c, size_t d) {
        out.indices.insert(out.indices.end(), {ids[a], ids[b], ids[c], ids[a], ids[c], ids[d]});
    };
    for (int z = 1; z + 1 < nz; ++z)
        for (int y = 1; y + 1 < ny; ++y)
            for (int x = 1; x + 1 < nx; ++x) {
                const bool in = field[index(x, y, z)] < 0;
                if (in != (field[index(x + 1, y, z)] < 0)) quad(index(x, y - 1, z - 1), index(x, y, z - 1), index(x, y, z), index(x, y - 1, z));
                if (in != (field[index(x, y + 1, z)] < 0)) quad(index(x - 1, y, z - 1), index(x, y, z - 1), index(x, y, z), index(x - 1, y, z));
                if (in != (field[index(x, y, z + 1)] < 0)) quad(index(x - 1, y - 1, z), index(x, y - 1, z), index(x, y, z), index(x - 1, y, z));
            }
    const uint32_t first = uint32_t(out.vertices.size());
    out.vertices.insert(out.vertices.end(), details_.vertices.begin(), details_.vertices.end());
    for (const uint32_t i : details_.indices) out.indices.push_back(first + i);
    return out;
}
