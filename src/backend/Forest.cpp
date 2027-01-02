#include "backend/Forest.hpp"

#include <limits>

namespace {

struct Contact {
    float distance;  // from the sphere center to the surface, negative inside
    Vec3 normal;
};

Contact blobContact(const TreePart& part, Vec3 p) {
    const Vec3 d = p - part.position;
    return {length(d) - part.scale.x, normalize(d)};
}

// Signed distance to a vertical truncated cone, solved in the (radial, y) half-plane.
Contact coneContact(const TreePart& part, Vec3 p, float topRatio) {
    const float dx = p.x - part.position.x, dz = p.z - part.position.z;
    const float radial = std::hypot(dx, dz);
    const float ux = radial > 1e-5f ? dx / radial : 1, uz = radial > 1e-5f ? dz / radial : 0;
    const float y = p.y - part.position.y;
    const float r0 = part.scale.x, r1 = r0 * topRatio, h = part.scale.y;

    // Closest point on each side of the profile: base, slanted side, top.
    struct Edge { float ax, ay, bx, by; };
    const Edge edges[] = {{0, 0, r0, 0}, {r0, 0, r1, h}, {r1, h, 0, h}};
    float best = std::numeric_limits<float>::max(), nx = 0, ny = 1;
    for (const Edge& e : edges) {
        const float ex = e.bx - e.ax, ey = e.by - e.ay, len2 = ex * ex + ey * ey;
        if (len2 < 1e-10f) continue;
        const float t = std::clamp(((radial - e.ax) * ex + (y - e.ay) * ey) / len2, 0.0f, 1.0f);
        const float qx = radial - e.ax - ex * t, qy = y - e.ay - ey * t;
        const float d = std::hypot(qx, qy);
        if (d < best) {
            best = d;
            if (d > 1e-5f) nx = qx / d, ny = qy / d;
        }
    }
    const bool inside = y > 0 && y < h && radial < mix(r0, r1, y / h);
    if (inside) best = -best, nx = -nx, ny = -ny;
    return {best, {ux * nx, ny, uz * nx}};
}

Contact contact(const TreePart& part, Vec3 p) {
    switch (part.shape) {
        case PartShape::Trunk: return coneContact(part, p, kTrunkTopRatio);
        case PartShape::Cone: return coneContact(part, p, 0);
        case PartShape::Blob: break;
    }
    return blobContact(part, p);
}

// Where a ray enters a shape: 0 if it starts inside, kNever if it does not meet it.
constexpr float kNever = std::numeric_limits<float>::max();

float meetSphere(Vec3 center, float radius, Vec3 origin, Vec3 direction) {
    const Vec3 to = center - origin;
    const float middle = dot(to, direction), c = dot(to, to) - radius * radius;
    if (c <= 0) return 0;
    const float inside = middle * middle - c;
    return middle < 0 || inside < 0 ? kNever : middle - std::sqrt(inside);
}

float meetCone(const TreePart& part, float topRatio, Vec3 origin, Vec3 d) {
    const Vec3 o = origin - part.position;
    const float r0 = part.scale.x, h = part.scale.y, k = r0 * (topRatio - 1) / h;  // radius: r0 + k * y
    const float r = r0 + k * o.y, c = o.x * o.x + o.z * o.z - r * r;
    if (o.y >= 0 && o.y <= h && c <= 0) return 0;
    float nearest = kNever;
    const auto disc = [&](float y, float radius) {
        const float t = (y - o.y) / d.y, x = o.x + t * d.x, z = o.z + t * d.z;
        if (t >= 0 && x * x + z * z <= radius * radius) nearest = std::min(nearest, t);
    };
    if (std::abs(d.y) > 1e-6f) disc(0, r0), disc(h, r0 * topRatio);
    const auto side = [&](float t) {
        const float y = o.y + t * d.y;
        if (t >= 0 && y >= 0 && y <= h) nearest = std::min(nearest, t);
    };
    const float a = d.x * d.x + d.z * d.z - k * k * d.y * d.y, b = o.x * d.x + o.z * d.z - k * d.y * r;
    const float inside = b * b - a * c;
    if (std::abs(a) < 1e-6f) {
        if (std::abs(b) > 1e-6f) side(-c / (2 * b));
    } else if (inside >= 0) {
        const float root = std::sqrt(inside);
        side((-b - root) / a);
        side((-b + root) / a);
    }
    return nearest;
}

float meet(const TreePart& part, Vec3 origin, Vec3 direction) {
    switch (part.shape) {
        case PartShape::Trunk: return meetCone(part, kTrunkTopRatio, origin, direction);
        case PartShape::Cone: return meetCone(part, 0, origin, direction);
        case PartShape::Blob: break;
    }
    return meetSphere(part.position, part.scale.x, origin, direction);
}

Vec3 vary(Vec3 color, float amount, Random& random) {
    const float k = 1 + random.range(-amount, amount);
    const float warmth = 1 + random.range(-amount, amount) * 0.5f;
    return {std::min(1.0f, color.x * k * warmth), std::min(1.0f, color.y * k), std::min(1.0f, color.z * k)};
}

constexpr float kRootDepth = 0.6f;  // trunks start below ground so slopes never show a gap

void growPlainTree(Tree& tree, const Parameters& p, Random& random) {
    const auto& t = p.trees.plain_tree;
    const float height = random.range(t.height_min, t.height_max);
    const float trunk = height * t.trunk_radius_ratio, foliage = height * t.foliage_radius_ratio;
    const float yaw = random.range(0, 2 * kPi);
    const Vec3 color = vary(p.colors.plain_tree_foliage, p.colors.foliage_variation, random);
    tree.parts.push_back({PartShape::Trunk, tree.position - Vec3{0, kRootDepth, 0},
                          {trunk, height * 0.6f + kRootDepth, trunk}, yaw, p.colors.trunk});
    // Overlapping cones, wide at the bottom, up to the tip.
    const float bottom = 0.18f * height, span = height - bottom;
    for (int i = 0; i < t.foliage_layers; ++i) {
        const float k = float(i) / float(t.foliage_layers);
        const float radius = foliage * (1 - 0.75f * k);
        const float base = bottom + span * k * 0.85f;
        const float coneHeight = std::min(height - base, span * 1.5f / float(t.foliage_layers));
        tree.parts.push_back({PartShape::Cone, tree.position + Vec3{0, base, 0},
                              {radius, i + 1 == t.foliage_layers ? height - base : coneHeight, radius},
                              yaw + float(i), color * (0.88f + 0.12f * k)});
    }
}

void growFruitTree(Tree& tree, const Parameters& p, Random& random) {
    const auto& t = p.trees.fruit_tree;
    const float trunk = random.range(t.trunk_height_min, t.trunk_height_max);
    const float crown = random.range(t.crown_radius_min, t.crown_radius_max);
    const float yaw = random.range(0, 2 * kPi);
    const Vec3 color = vary(p.colors.fruit_tree_foliage, p.colors.foliage_variation, random);
    const Vec3 center = tree.position + Vec3{0, trunk + crown * 0.6f, 0};
    tree.parts.push_back({PartShape::Trunk, tree.position - Vec3{0, kRootDepth, 0},
                          {t.trunk_radius, trunk + crown * 0.4f + kRootDepth, t.trunk_radius}, yaw,
                          p.colors.trunk});
    const auto blob = [&](Vec3 offset, float radius) {
        tree.parts.push_back({PartShape::Blob, center + offset * crown,
                              {radius * crown, radius * crown, radius * crown}, random.range(0, 2 * kPi),
                              color * random.range(0.92f, 1.0f)});
    };
    blob({0, 0.15f, 0}, 0.8f);
    for (int i = 0; i < 4; ++i) {
        const float angle = yaw + float(i) * kPi / 2 + random.range(-0.3f, 0.3f);
        blob({std::cos(angle) * 0.5f, random.range(-0.2f, 0.1f), std::sin(angle) * 0.5f},
             random.range(0.48f, 0.6f));
    }

    // Hang the fruits on the outside of the crown, where they can be seen and picked.
    tree.fruitColor = p.fruits.colors[random.next() % p.fruits.colors.size()];
    const int count = random.integer(p.fruits.min_per_tree, p.fruits.max_per_tree);
    float spacing = crown * 0.7f;
    while (int(tree.fruits.size()) < count) {
        const TreePart& part = tree.parts[size_t(random.integer(1, int(tree.parts.size()) - 1))];
        const float angle = random.range(0, 2 * kPi), up = random.range(-0.6f, 0.45f);
        const float side = std::sqrt(1 - up * up);
        const Vec3 position =
            part.position + Vec3{std::cos(angle) * side, up, std::sin(angle) * side} * part.scale.x;
        bool ok = true;
        for (size_t k = 1; k < tree.parts.size(); ++k)
            ok = ok && (&tree.parts[k] == &part || blobContact(tree.parts[k], position).distance > 0);
        for (const Fruit& other : tree.fruits) ok = ok && length(other.position - position) > spacing;
        if (ok) tree.fruits.push_back({position, true, 0});
        else spacing *= 0.99f;  // always ends up fitting them all
    }
}

}  // namespace

Forest::Forest(const Parameters& p, const Terrain& terrain)
    : fruitLife_(p.fruits.life_seconds), fruitRegrow_(p.fruits.regrow_seconds), fruitRadius_(p.fruits.radius),
      random_(uint64_t(p.terrain.seed) * 1000u + 4) {
    Random random(uint64_t(p.terrain.seed) * 1000u + 3);
    half_ = terrain.size() / 2;
    bucketsPerSide_ = int(std::ceil(terrain.size() / kBucketSize));
    buckets_.resize(size_t(bucketsPerSide_) * size_t(bucketsPerSide_));
    growOrchards(p, terrain, random);
    growWoods(p, terrain);

    // Fruits start at any age, otherwise they would all fall together.
    for (Tree& tree : trees_)
        for (size_t f = 0; f < tree.fruits.size(); ++f) {
            tree.fruits[f].changeTime = random.range(0, fruitLife_);
            fruitEvents_.push({tree.fruits[f].changeTime, tree.id, int(f)});
        }
}

bool Forest::isFertile(const TreeParameters& t, float seaLevel, const Terrain& terrain, float x, float z) const {
    const float altitude = terrain.height(x, z) - seaLevel;
    return altitude >= t.min_height_above_sea && altitude <= t.max_height_above_sea && terrain.riverDistance(x, z) >= t.river_clearance &&
           terrain.slopeDegrees(x, z) <= t.max_slope_degrees;
}

void Forest::plant(bool bearsFruit, const Parameters& p, const Terrain& terrain, float x, float z, Random& random) {
    const float y = terrain.height(x, z);
    Tree tree{};
    tree.id = int(trees_.size());
    tree.bearsFruit = bearsFruit;
    tree.position = {x, y, z};
    tree.standing = true;
    (bearsFruit ? growFruitTree : growPlainTree)(tree, p, random);
    tree.top = y;
    for (const TreePart& part : tree.parts) {
        const float offset = std::hypot(part.position.x - x, part.position.z - z);
        tree.boundingRadius = std::max(tree.boundingRadius, offset + part.scale.x);
        tree.top = std::max(tree.top, part.position.y + part.scale.y);
    }
    largestRadius_ = std::max(largestRadius_, tree.boundingRadius);
    buckets_[size_t(bucket(z)) * size_t(bucketsPerSide_) + size_t(bucket(x))].push_back(tree.id);
    trees_.push_back(std::move(tree));
}

// The fruit trees: everywhere, but more of them in some areas.
void Forest::growOrchards(const Parameters& p, const Terrain& terrain, Random& random) {
    const auto& t = p.trees;
    const uint32_t groveSeed = uint32_t(p.terrain.seed) * 1000u + 40;
    // Bounded, so that asking for more trees than the island can hold still terminates.
    for (int attempt = 0, planted = 0; planted < t.fruit_tree_count && attempt < t.fruit_tree_count * 200; ++attempt) {
        const float x = random.range(-half_, half_), z = random.range(-half_, half_);
        if (!isFertile(t, p.terrain.sea_level, terrain, x, z)) continue;
        const float grove = fbm(x / t.grove_noise_scale, z / t.grove_noise_scale, groveSeed, 3);
        if (random.uniform() > mix(1, smoothstep(-0.25f, 0.25f, -grove), t.grove_strength)) continue;
        bool crowded = false;
        visitNear(x, z, t.min_spacing, [&](const Tree& o) {
            crowded = crowded || std::hypot(o.position.x - x, o.position.z - z) < t.min_spacing;
        });
        if (crowded) continue;
        plant(true, p, terrain, x, z, random);
        ++planted;
    }
}

// The plain trees spread like in nature (a model of seed dispersal): a few first trees drop seeds
// around them, those that find free ground become trees and drop seeds in turn. The woods grow from
// their edges, the oldest ones are the largest, and open ground remains between them. Old fires
// have left clearings inside.
void Forest::growWoods(const Parameters& p, const Terrain& terrain) {
    const auto& t = p.trees;
    const uint32_t seed = uint32_t(p.terrain.seed) * 1000u;
    Random random(uint64_t(p.terrain.seed) * 1000u + 5);  // its own numbers: the fruit trees do not depend on it

    struct Fire { float x, z, radius; };
    std::vector<Fire> fires;
    for (int i = 0; i < t.clearings; ++i) {
        const float u = random.uniform();  // mostly small ones
        fires.push_back({random.range(-half_, half_) * 0.75f, random.range(-half_, half_) * 0.75f, mix(t.clearing_radius_min, t.clearing_radius_max, u * u)});
    }
    const auto isBurnt = [&](float x, float z) {
        const float edge = 1 + 0.45f * fbm(x / 14, z / 14, seed + 51, 3);  // never a perfect circle
        return std::any_of(fires.begin(), fires.end(), [&](const Fire& f) { return std::hypot(x - f.x, z - f.z) < f.radius * edge; });
    };
    const auto isFree = [&](float x, float z) {
        const float density = 0.5f + fbm(x / 60, z / 60, seed + 50, 3);
        const float spacing = t.min_spacing * (1 + t.spacing_variation * std::clamp(density, 0.0f, 1.0f) * random.uniform());
        bool free = true;
        visitNear(x, z, std::max(spacing, t.fruit_tree_clearing), [&](const Tree& o) {
            const float needed = o.bearsFruit ? std::max(t.min_spacing, t.fruit_tree_clearing) : spacing;
            free = free && std::hypot(o.position.x - x, o.position.z - z) >= needed;
        });
        return free;
    };

    // On a small island, fewer trees: there must be open ground between the woods.
    constexpr float kStep = 5;
    int room = 0;
    for (float z = -half_; z < half_; z += kStep)
        for (float x = -half_; x < half_; x += kStep) {
            if (!isFertile(t, p.terrain.sea_level, terrain, x, z)) continue;
            bool free = true;
            visitNear(x, z, t.fruit_tree_clearing, [&](const Tree& o) { free = free && std::hypot(o.position.x - x, o.position.z - z) >= t.fruit_tree_clearing; });
            room += free;
        }
    const int wanted = t.room_per_plain_tree > 0 ? int(std::min(float(t.plain_tree_count), float(room) * kStep * kStep / t.room_per_plain_tree)) : t.plain_tree_count;

    const size_t first = trees_.size();
    int planted = 0;
    for (int attempt = 0; planted < wanted && attempt < wanted * 400; ++attempt) {
        float x = random.range(-half_, half_), z = random.range(-half_, half_);
        if (planted >= t.first_trees && random.uniform() >= t.far_seed_chance) {
            const Vec3 parent = trees_[first + size_t(random.next() % uint64_t(planted))].position;
            // Most seeds fall near the tree, some roll or fly farther.
            const float angle = random.range(0, 2 * kPi), distance = -t.seed_distance * std::log(1 - random.uniform());
            x = parent.x + std::cos(angle) * distance, z = parent.z + std::sin(angle) * distance;
            if (std::max(std::abs(x), std::abs(z)) >= half_) continue;
        }
        if (!isFertile(t, p.terrain.sea_level, terrain, x, z) || isBurnt(x, z) || !isFree(x, z)) continue;
        plant(false, p, terrain, x, z, random);
        ++planted;
    }
}

void Forest::update(double dt) {
    time_ += dt;
    while (!fruitEvents_.empty() && fruitEvents_.top().time <= time_) {
        FruitEvent event = fruitEvents_.top();
        fruitEvents_.pop();
        const Tree& tree = trees_[size_t(event.tree)];
        if (!tree.standing) continue;
        Fruit& fruit = trees_[size_t(event.tree)].fruits[size_t(event.fruit)];
        if (fruit.changeTime != event.time) continue;  // taken in the meantime
        fruit.ripe = !fruit.ripe;
        event.time += fruit.ripe ? fruitLife_ : fruitRegrow_;
        fruit.changeTime = event.time;
        fruitEvents_.push(event);
    }
}

float Forest::distanceTo(const Tree& tree, Vec3 origin, Vec3 direction, float maxDistance) const {
    // Most rays do not even meet a sphere around the tree.
    const float halfHeight = (tree.top - tree.position.y) / 2;
    const Vec3 to = tree.position + Vec3{0, halfHeight, 0} - origin;
    const float radius = std::hypot(tree.boundingRadius + fruitRadius_, halfHeight);
    const float middle = dot(to, direction), off2 = dot(to, to) - middle * middle;
    if (off2 > radius * radius) return maxDistance;
    if (middle < -radius || middle - radius > maxDistance) return maxDistance;
    float distance = maxDistance;
    for (const TreePart& part : tree.parts) distance = std::min(distance, meet(part, origin, direction));
    for (const Fruit& fruit : tree.fruits)
        if (fruit.ripe) distance = std::min(distance, meetSphere(fruit.position, fruitRadius_, origin, direction));
    return distance;
}

int Forest::pick(Vec3 origin, Vec3 direction, float maxDistance) const {
    int best = -1;
    for (const Tree& tree : trees_) {
        if (!tree.standing) continue;
        const float d = distanceTo(tree, origin, direction, maxDistance);
        if (d < maxDistance) best = tree.id, maxDistance = d;
    }
    return best;
}

bool Forest::hides(Vec3 from, Vec3 to, int except) const {
    const Vec3 way = to - from;
    const float distance = length(way);
    if (distance < 0.01f) return false;
    const Vec3 direction = way * (1 / distance);
    const Vec2 start = flat(from), ground = flat(way);
    const float across2 = std::max(dot(ground, ground), 1e-6f);
    const int j1 = bucket(std::max(from.z, to.z) + largestRadius_), i1 = bucket(std::max(from.x, to.x) + largestRadius_);
    for (int j = bucket(std::min(from.z, to.z) - largestRadius_); j <= j1; ++j)
        for (int i = bucket(std::min(from.x, to.x) - largestRadius_); i <= i1; ++i)
            for (const int id : buckets_[size_t(j) * size_t(bucketsPerSide_) + size_t(i)]) {
                const Tree& tree = trees_[size_t(id)];
                if (id == except || !tree.standing) continue;
                const Vec2 offset = flat(tree.position) - start;
                const float along = std::clamp(dot(offset, ground) / across2, 0.0f, 1.0f);
                if (length(offset - ground * along) > tree.boundingRadius) continue;
                if (distanceTo(tree, from, direction, distance) < distance) return true;
            }
    return false;
}

bool Forest::takeFruit(int id) {
    if (id < 0 || id >= int(trees_.size()) || !trees_[size_t(id)].standing) return false;
    Tree& tree = trees_[size_t(id)];
    int skip = tree.ripeFruits();
    if (skip == 0) return false;
    skip = random_.integer(0, skip - 1);
    for (size_t f = 0; f < tree.fruits.size(); ++f) {
        Fruit& fruit = tree.fruits[f];
        if (!fruit.ripe || skip-- > 0) continue;
        fruit.ripe = false;
        fruit.changeTime = time_ + fruitRegrow_;
        fruitEvents_.push({fruit.changeTime, id, int(f)});  // the fall that was planned is ignored
        return true;
    }
    return false;
}

bool Forest::cut(int id) {
    if (id < 0 || id >= int(trees_.size()) || !trees_[size_t(id)].standing) return false;
    trees_[size_t(id)].standing = false;
    ++revision_;
    return true;
}

bool Forest::pushOut(Vec3& center, float radius) const {
    Contact deepest{radius, {}};
    visitNear(center.x, center.z, largestRadius_ + radius, [&](const Tree& tree) {
        if (!tree.standing || center.y > tree.top + radius) return;
        const float dx = center.x - tree.position.x, dz = center.z - tree.position.z;
        const float reach = tree.boundingRadius + radius;
        if (dx * dx + dz * dz > reach * reach) return;
        for (const TreePart& part : tree.parts) {
            const Contact c = contact(part, center);
            if (c.distance < deepest.distance) deepest = c;
        }
    });
    if (deepest.distance >= radius) return false;
    center += deepest.normal * (radius - deepest.distance);
    return true;
}

std::vector<Vec3> perches(const Tree& tree) {
    std::vector<Vec3> points;
    for (size_t k = 0; k < tree.parts.size(); ++k) {
        const TreePart& part = tree.parts[k];
        if (part.shape == PartShape::Cone) {
            // Near the rim of each layer, on two opposite ridges, and on the tip of the tree.
            for (const int side : {0, kConeSides / 2}) {
                const float angle = 2 * kPi * float(side) / float(kConeSides) - part.yaw;
                const float r = part.scale.x * 0.8f;
                points.push_back(part.position + Vec3{std::cos(angle) * r, part.scale.y * 0.2f, std::sin(angle) * r});
            }
            if (k + 1 == tree.parts.size()) points.push_back(part.position + Vec3{0, part.scale.y, 0});
        } else if (part.shape == PartShape::Blob) {
            const float c = std::cos(part.yaw), s = std::sin(part.yaw);
            for (int i = 0; i < 5; ++i) {  // the top and four places around it
                const float angle = float(i) * kPi / 2;
                const Vec3 d = i == 4 ? Vec3{0, 1, 0} : normalize({std::cos(angle), 1.1f, std::sin(angle)});
                const Vec3 turned{c * d.x + s * d.z, d.y, c * d.z - s * d.x};
                const Vec3 point = part.position + turned * (blobSurface(d) * part.scale.x);
                bool hidden = false;
                for (size_t o = 0; o < tree.parts.size(); ++o)
                    hidden = hidden || (o != k && contact(tree.parts[o], point).distance < 0);
                for (const Vec3 other : points) hidden = hidden || length(other - point) < 0.7f;
                if (!hidden) points.push_back(point);
            }
        }
    }
    return points;
}
