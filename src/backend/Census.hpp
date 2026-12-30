#pragma once
#include <string>
#include <vector>

#include "creatures/Creatures.hpp"

// Number of creatures of each kind during the last minutes of the game. What is older than the
// window is forgotten, so it never takes more memory.
class Census {
public:
    struct Series {
        std::string species, name;  // "Gorillas", "Male gorillas"
        std::vector<int> counts;    // one per interval(), the first one at firstTime()
        int now = 0;
    };

    // Both in seconds.
    Census(double interval, double window) : interval_(interval), window_(window) {}

    void update(double dt, const std::vector<Species*>& species);

    // In the order of the species. Every species keeps the same series during the whole game.
    const std::vector<Series>& series() const { return series_; }
    double interval() const { return interval_; }
    double window() const { return window_; }
    double time() const { return time_; }  // seconds since the start of the game
    double start() const { return std::max(0.0, time_ - window_); }  // of the window
    double firstTime() const { return double(forgotten_) * interval_; }  // at the latest at start()
    int at(const Series& series, double time) const;

private:
    void count(const std::vector<Species*>& species);

    double interval_, window_, time_ = 0, nextCount_ = 0;
    size_t samples_ = 0, forgotten_ = 0;  // since the start of the game
    std::vector<Series> series_;
};
