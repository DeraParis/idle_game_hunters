#pragma once
#include <algorithm>
#include <functional>
#include <queue>
#include <vector>

#include "backend/Terrain.hpp"
#include "core/Parameters.hpp"

enum class PartShape { Trunk, Cone, Blob };

constexpr float kTrunkTopRatio = 0.7f;  // trunk radius at the top, relative to the base

// A piece of a tree. The same data drives both the drawing and the collider.
// Trunk and Cone: position is the center of the base, scale = {radius, height, radius}.
// Blob: position is the center, scale = {radius, radius, radius}.
struct TreePart {
    PartShape shape;
    Vec3 position;
    Vec3 scale;
    float yaw;
    Vec3 color;
};

constexpr int kConeSides = 9;

// Foliage blobs are dented spheres: distance from the center to the surface, for a
// radius of 1, in a direction given in the space of the blob. Never above 1.
inline float blobSurface(Vec3 direction) {
    const float n = noise(direction.x * 2.7f + direction.y * 1.3f + 5, direction.z * 2.7f - direction.y * 1.9f, 99);
    return 1 - 0.16f * std::clamp(0.5f + n, 0.0f, 1.0f);
}

// A place on a tree where fruits grow, one after the other.
struct Fruit {
    Vec3 position;
    bool ripe = true;       // false while the next one is growing
    double changeTime = 0;  // when it falls or when the next one is ready, on the forest's clock
};

struct Tree {
    int id;
    bool bearsFruit;
    Vec3 position;  // on the ground
    bool standing = true;
    std::vector<TreePart> parts;
    std::vector<Fruit> fruits;  // as many as the tree can bear; the number never changes
    int ripeFruits() const {
        return int(std::count_if(fruits.begin(), fruits.end(), [](const Fruit& f) { return f.ripe; }));
    }
    Vec3 fruitColor;
    float boundingRadius = 0;  // horizontal
    float top = 0;             // world height of the highest point
};

class Forest {
public:
    Forest(const Parameters& parameters, const Terrain& terrain);

    const std::vector<Tree>& trees() const { return trees_; }  // a tree's id is its index

    // For the next fruits; those that are on the trees keep their time.
    void setFruitTimes(double life, double regrow) { fruitLife_ = life, fruitRegrow_ = regrow; }
    // Lets fruits fall and grow.
    void update(double dt);
    // Seconds until the fruit falls, or until the next one is ready.
    double timeLeft(const Fruit& fruit) const { return std::max(0.0, fruit.changeTime - time_); }

    // The tree met first by a ray within maxDistance, or -1. 'direction' has length 1.
    int pick(Vec3 origin, Vec3 direction, float maxDistance) const;

    // True if a tree stands between two points, other than the tree 'except' (-1 for none).
    bool hides(Vec3 from, Vec3 to, int except) const;
    float largestRadius() const { return largestRadius_; }   // of a tree, horizontally

    // Removes a ripe fruit, chosen at random. Returns false if there is none.
    bool takeFruit(int id);

    // Fells a tree: it stops being drawn and stops colliding.
    // Returns false if it does not exist or was already cut.
    bool cut(int id);

    // Changes whenever the set of standing trees changes.
    int revision() const { return revision_; }

    // Moves the sphere out of the deepest contact with a tree. Returns false if none.
    bool pushOut(Vec3& center, float radius) const;

    // Calls visit(tree) for every tree planted within 'reach' of a point (and some beyond).
    template <class Visit>
    void visitNear(float x, float z, float reach, const Visit& visit) const {
        for (int j = bucket(z - reach); j <= bucket(z + reach); ++j)
            for (int i = bucket(x - reach); i <= bucket(x + reach); ++i)
                for (const int id : buckets_[size_t(j) * size_t(bucketsPerSide_) + size_t(i)])
                    visit(trees_[size_t(id)]);
    }

    // Where a ray meets the tree, or maxDistance. 'direction' has length 1.
    float distanceTo(const Tree& tree, Vec3 origin, Vec3 direction, float maxDistance) const;

private:
    bool isFertile(const TreeParameters& t, float seaLevel, const Terrain& terrain, float x, float z) const;
    void plant(bool bearsFruit, const Parameters& p, const Terrain& terrain, float x, float z, Random& random);
    void growOrchards(const Parameters& p, const Terrain& terrain, Random& random);
    void growWoods(const Parameters& p, const Terrain& terrain);
    int bucket(float v) const {
        return std::clamp(int(std::floor((v + half_) / kBucketSize)), 0, bucketsPerSide_ - 1);
    }

    static constexpr float kBucketSize = 12;
    struct FruitEvent {
        double time;
        int tree, fruit;
        bool operator>(const FruitEvent& o) const { return time > o.time; }
    };

    std::vector<Tree> trees_;
    // The next change of every fruit, soonest first: only those due need any work.
    std::priority_queue<FruitEvent, std::vector<FruitEvent>, std::greater<>> fruitEvents_;
    double time_ = 0;
    float fruitLife_, fruitRegrow_, fruitRadius_;
    Random random_;  // for what happens after the planting
    std::vector<std::vector<int>> buckets_;  // square grid of tree ids
    int bucketsPerSide_ = 0;
    float half_ = 0;
    float largestRadius_ = 0;
    int revision_ = 0;
};

// Points on the surface of a tree where a bird can sit.
std::vector<Vec3> perches(const Tree& tree);
