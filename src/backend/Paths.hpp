#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <vector>

#include "backend/Terrain.hpp"

// Where one can walk, and the grid of links between neighbouring places, computed once.
class Paths {
public:
    static constexpr float kSpacing = 3;  // meters between two places of the grid

    Paths(const Terrain& terrain, float seaLevel, float maxSlopeDegrees);

    bool isWalkable(Vec2 p) const;  // neither the sea nor a cliff
    bool isOpen(Vec2 p) const {  // nearly the same, much faster: from the grid
        const int x = int((p.x + half_) / kSpacing), z = int((p.z + half_) / kSpacing);
        return x >= 0 && z >= 0 && x < size_ && z < size_ && links_[size_t(z * size_ + x)] != 0;
    }
    bool isLineWalkable(Vec2 from, Vec2 to) const;
    // The largest set of places that are connected on foot.
    const std::vector<Vec2>& mainLand() const { return mainLand_; }

private:
    friend class PathSearch;

    Vec2 center(int cell) const {
        return {(float(cell % size_) + 0.5f) * kSpacing - half_, (float(cell / size_) + 0.5f) * kSpacing - half_};
    }
    bool isLineDry(Vec2 from, Vec2 to) const;  // the sea is never crossed, cliffs may be
    int next(int cell, int direction) const;
    // region: 0 for any. onFoot: only within a few steps that can really be walked; otherwise over dry land only.
    std::optional<int> nearestCell(Vec2 point, int region, bool onFoot) const;
    void findRegions();

    const Terrain& terrain_;
    float seaLevel_, half_, maxRise_;
    int size_;
    std::vector<uint8_t> links_;  // one bit for each direction
    std::vector<int> regions_;    // connected places have the same number, 0 for none
    int mainRegion_ = 0;
    std::vector<Vec2> mainLand_;
};

// Searches for ways on foot. Keeps its working memory: each user needs its own.
class PathSearch {
public:
    explicit PathSearch(const Paths& paths);

    // Points to walk through, in a straight line from one to the next; empty if there is no way.
    // The places to avoid are crossed only if the way around is much longer.
    // Only the allowed places are used, if there is such a condition.
    std::deque<Vec2> find(Vec2 from, Vec2 to, const std::function<bool(Vec2)>& avoid = nullptr,
                          const std::function<bool(Vec2)>& allowed = nullptr);
    // The place with the highest value / (distance on foot + 'effort'), going only through the
    // allowed places. No value is above 'highest': this tells when to stop.
    std::optional<Vec2> findBest(Vec2 from, float effort, float highest, const std::function<bool(Vec2)>& allowed,
                                 const std::function<float(Vec2)>& value);

    // Distance between two checks of the allowed places along a way.
    void checkEvery(float meters) { checkStep_ = meters; }

private:
    std::deque<Vec2> straighten(Vec2 from, Vec2 to, int goal, const std::function<bool(Vec2)>& allowed) const;

    const Paths& paths_;
    // A cell is up to date when its stamp is the number of the search.
    std::vector<float> costs_;
    std::vector<int> previous_, stamps_;
    int search_ = 0;
    float checkStep_ = Paths::kSpacing;
};
