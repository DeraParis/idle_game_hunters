#include "backend/Census.hpp"

void Census::update(double dt, const std::vector<Species*>& species) {
    time_ += dt;
    if (time_ >= nextCount_) {  // often enough for the player to see the current numbers
        nextCount_ = time_ + 0.25;
        count(species);
    }
    while (double(samples_) * interval_ <= time_) {
        for (Series& s : series_) s.counts.push_back(s.now);
        ++samples_;
    }
    size_t old = 0;  // the count just before the window is kept: it is the number at its start
    while (double(forgotten_ + old + 1) * interval_ <= start()) ++old;
    if (old == 0) return;
    for (Series& s : series_) s.counts.erase(s.counts.begin(), s.counts.begin() + std::ptrdiff_t(old));
    forgotten_ += old;
}

void Census::count(const std::vector<Species*>& species) {
    size_t i = 0;
    for (const Species* one : species)
        for (const Population& p : one->population()) {
            if (i == series_.size()) series_.push_back({one->name(), p.name, {}, 0});
            series_[i++].now = int(p.count);
        }
}

int Census::at(const Series& series, double time) const {
    const size_t i = size_t(std::max(0.0, (time - firstTime()) / interval_));
    return i < series.counts.size() && time < time_ ? series.counts[i] : series.now;
}
