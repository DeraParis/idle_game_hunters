#include "frontend/Graph.hpp"

#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace {

// The first round number of the list that divides 'range' into at most 'parts'.
int roundStep(double range, int parts, std::initializer_list<int> steps, int factor) {
    for (int scale = 1;; scale *= factor)
        for (const int step : steps)
            if (range / (double(step) * scale) <= parts) return step * scale;
}

}  // namespace

Graph::Graph(const GraphParameters& parameters, const HudParameters& style)
    : p_(parameters), style_(style), shown_(parameters.shown_at_start.begin(), parameters.shown_at_start.end()) {}

void Graph::click(float x, float y) {
    for (const Button& b : buttons_) {
        if (x < b.left || x > b.right || y < b.top || y > b.bottom) continue;
        if (!shown_.erase(b.species)) shown_.insert(b.species);
    }
}

// align: 0 starts at x, 0.5 is centered on it, 1 ends there. y is the middle of the text.
void Graph::drawText(const Painter& painter, const std::string& text, float x, float y, float opacity, float align, bool bold) {
    if (usedLabels_ == labels_.size()) labels_.emplace_back();
    Label& label = labels_[usedLabels_++];
    label.text = text;
    painter.prepare(label, textSize_, bold);
    painter.draw(label, x - align * float(label.width), y - float(label.height) / 2, style_.text_color, opacity);
}

void Graph::draw(const Painter& painter, const Census& census, int width, int height, float scale, float mouseX, float mouseY) {
    if (census.series().size() > p_.colors.size())
        throw std::runtime_error("graph.colors: " + std::to_string(census.series().size()) + " colors are needed, one per curve");
    usedLabels_ = 0;
    textSize_ = p_.text_size * scale;
    const float panelHeight = this->height(float(height) / scale) * scale, top = float(height) - panelHeight;
    const float margin = style_.margin * scale, line = textSize_ * 1.5f, right = float(width) - 2 * margin;
    painter.rectangle(0, top, float(width), panelHeight, style_.panel_color);
    painter.rectangle(0, top, float(width), std::max(1.0f, scale), style_.text_color, 0.15f);

    std::vector<Curve> curves;
    for (size_t i = 0; i < census.series().size(); ++i)  // a curve keeps its color whatever is hidden
        if (shown_.count(census.series()[i].species)) curves.push_back({&census.series()[i], p_.colors[i], 0});
    const float lineWidth = std::max(2.0f, std::round(2 * scale));
    for (size_t i = 0; i < curves.size(); ++i)
        curves[i].shift = std::round((float(i) - float(curves.size() - 1) / 2) * lineWidth);

    // Legend on the right, in as many columns as needed.
    const float header = margin + line / 2, content = margin + line + 0.7f * margin, columnWidth = 200 * scale;
    const size_t perColumn = size_t(std::max(1.0f, (panelHeight - content - margin / 2) / line));
    const size_t columns = std::max<size_t>(1, (curves.size() + perColumn - 1) / perColumn);
    const float legend = right - float(columns) * columnWidth;
    const Area area{2 * margin + 30 * scale, top + content, legend - 2 * margin, float(height) - margin - line};

    double time = census.time();
    const bool drawable = area.right - area.left > 50 * scale && area.bottom - area.top > 20 * scale;
    const bool pointed = drawable && mouseX >= area.left && mouseX <= area.right && mouseY >= top + content / 2;
    std::optional<Axes> axes;
    if (drawable) {
        axes = drawPlot(painter, census, curves, area, scale);
        if (pointed) {
            time = std::min(time, axes->time(mouseX));
            painter.rectangle(axes->x(time), area.top, std::max(1.0f, scale), area.bottom - area.top, style_.text_color, 0.6f);
        }
    }
    drawText(painter, "Population", 2 * margin, top + header, 1, 0, true);
    drawButtons(painter, census, 2 * margin + 110 * scale, top + header, scale);
    drawText(painter, pointed ? "At " + clockText(time) : "Now", right, top + header, 0.75f, 1);
    for (size_t i = 0; i < curves.size(); ++i) {
        const float x = legend + float(i / perColumn) * columnWidth, y = top + content + (float(i % perColumn) + 0.5f) * line;
        painter.rectangle(x, y - 1.5f * scale, 16 * scale, 3 * scale, curves[i].color);
        drawText(painter, curves[i].series->name, x + 24 * scale, y, 0.8f, 0);
        drawText(painter, std::to_string(census.at(*curves[i].series, time)), x + columnWidth - (i / perColumn + 1 < columns ? 2 * margin : 0), y, 1, 1, true);
    }
    if (pointed) drawPointed(painter, census, curves, *axes, mouseX, mouseY, scale);
}

void Graph::drawButtons(const Painter& painter, const Census& census, float x, float middle, float scale) {
    size_t count = 0;
    for (const Census::Series& s : census.series()) {
        if (count > 0 && buttons_[count - 1].species == s.species) continue;
        if (count == buttons_.size()) buttons_.push_back({s.species, {}});
        Button& b = buttons_[count++];
        const bool on = shown_.count(s.species) > 0;
        const float box = std::round(textSize_ * 0.75f), pad = 8 * scale, half = std::round(textSize_ * 0.8f);
        b.label.text = s.species;
        painter.prepare(b.label, textSize_);
        b.left = std::round(x);
        b.right = b.left + 3 * pad + box + float(b.label.width);
        b.top = std::round(middle) - half;
        b.bottom = b.top + 2 * half;
        painter.rectangle(b.left, b.top, b.right - b.left, b.bottom - b.top, style_.text_color, on ? 0.2f : 0.07f);
        const float left = b.left + pad, top = std::round(middle - box / 2), edge = std::max(1.0f, std::round(1.5f * scale));
        painter.rectangle(left, top, box, box, style_.text_color, 0.7f);
        painter.rectangle(left + edge, top + edge, box - 2 * edge, box - 2 * edge, style_.panel_color);
        if (on) painter.rectangle(left + edge + 1, top + edge + 1, box - 2 * edge - 2, box - 2 * edge - 2, style_.text_color);
        painter.draw(b.label, left + box + pad, middle - float(b.label.height) / 2, style_.text_color, on ? 1 : 0.6f);
        x = b.right + pad;
    }
}

Graph::Axes Graph::drawPlot(const Painter& painter, const Census& census, const std::vector<Curve>& curves, const Area& a, float scale) {
    const double start = census.start(), range = std::max(60.0, census.time() - start);
    int highest = 4;
    for (const Curve& c : curves) {
        highest = std::max(highest, c.series->now);
        for (const int count : c.series->counts) highest = std::max(highest, count);
    }
    const int lines = std::max(1, std::min(5, int((a.bottom - a.top) / (textSize_ * 1.4f))));
    const int step = roundStep(highest, lines, {1, 2, 5}, 10), top = (highest + step - 1) / step * step;
    const float thick = std::max(2.0f, std::round(2 * scale));
    const Axes axes{a, start, range, top, thick};

    const float hairline = std::max(1.0f, std::round(scale));
    for (int count = 0; count <= top; count += step) {
        painter.rectangle(a.left, axes.y(count), a.right - a.left, hairline, style_.text_color, count == 0 ? 0.35f : 0.1f);
        drawText(painter, std::to_string(count), a.left - 8 * scale, axes.y(count), 0.6f, 1);
    }
    const int ticks = std::max(1, int((a.right - a.left) / (90 * scale)));
    const int every = range <= 60 * ticks ? roundStep(range, ticks, {5, 10, 15, 30, 60}, 60)
                                          : 60 * roundStep(range / 60, ticks, {1, 2, 5, 10, 15, 30, 60, 120, 240}, 240);
    for (int time = int(std::ceil(start / every)) * every; time <= start + range; time += every)
        drawText(painter, clockText(time), axes.x(time), a.bottom + textSize_ * 1.1f, 0.6f, 0.5f);

    if (curves.empty()) drawText(painter, "Choose at least one species above", (a.left + a.right) / 2, (a.top + a.bottom) / 2, 0.6f, 0.5f);
    for (const Curve& c : curves) {
        // Steps: there is no half creature. One rectangle for as long as the number stays.
        const auto& counts = c.series->counts;
        const auto level = [&](int count) { return axes.y(count) + c.shift - thick / 2; };
        double from = start;
        int current = counts.empty() ? c.series->now : counts[0];
        const auto stepTo = [&](double time, int count) {
            const float x0 = axes.x(from), x1 = axes.x(time), y0 = level(current), y1 = level(count);
            painter.rectangle(x0, y0, x1 - x0 + thick, thick, c.color);
            if (count != current) painter.rectangle(x1, std::min(y0, y1), thick, std::abs(y1 - y0) + thick, c.color);
            from = time;
            current = count;
        };
        for (size_t i = 1; i < counts.size(); ++i)
            if (counts[i] != current) stepTo(std::max(start, census.firstTime() + double(i) * census.interval()), counts[i]);
        if (c.series->now != current) stepTo(census.time(), c.series->now);
        stepTo(census.time(), current);
    }
    return axes;
}

void Graph::drawPointed(const Painter& painter, const Census& census, const std::vector<Curve>& curves, const Axes& axes, float mouseX, float mouseY, float scale) {
    // The part of each curve just around the pointer, with its steps up and down.
    const double time = std::min(census.time(), axes.time(mouseX));
    const float reach = p_.point_distance * scale;
    std::vector<std::pair<float, const Curve*>> near;
    for (const Curve& c : curves) {
        float low = 1e9f, high = -1e9f;
        for (float x = mouseX - reach; x <= mouseX + reach; ++x) {
            const double t = axes.time(x);
            if (t < axes.start || t > census.time()) continue;
            const float y = axes.y(census.at(*c.series, t)) + c.shift;
            low = std::min(low, y);
            high = std::max(high, y);
        }
        const float away = std::max({low - mouseY, mouseY - high, 0.0f});
        if (away <= reach) near.push_back({away, &c});
    }
    if (near.empty()) return;
    std::stable_sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    const float x = axes.x(time);
    for (const auto& [away, c] : near) {
        const float half = std::round(4 * scale), edge = std::max(1.0f, std::round(1.5f * scale)), y = axes.y(census.at(*c->series, time)) + c->shift;
        painter.rectangle(x - half - edge, y - half - edge, 2 * (half + edge), 2 * (half + edge), style_.text_color);
        painter.rectangle(x - half, y - half, 2 * half, 2 * half, c->color);
    }

    // One line per curve, under the time. The box stays in the window, above the pointer.
    const float pad = 10 * scale, line = textSize_ * 1.45f, swatch = 24 * scale;
    float width = 0;
    std::vector<std::pair<Label*, Label*>> rows;
    const size_t first = usedLabels_;
    usedLabels_ += 1 + 2 * near.size();
    if (labels_.size() < usedLabels_) labels_.resize(usedLabels_);
    Label& title = labels_[first];
    title.text = "Time " + clockText(time);
    painter.prepare(title, textSize_, true);
    width = float(title.width);
    for (size_t i = 0; i < near.size(); ++i) {
        Label &name = labels_[first + 1 + 2 * i], &number = labels_[first + 2 + 2 * i];
        name.text = near[i].second->series->name;
        number.text = std::to_string(census.at(*near[i].second->series, time));
        painter.prepare(name, textSize_);
        painter.prepare(number, textSize_, true);
        width = std::max(width, swatch + float(name.width) + 2 * pad + float(number.width));
        rows.push_back({&name, &number});
    }
    const float boxWidth = std::round(width + 2 * pad), boxHeight = std::round(line * float(near.size() + 1) + pad), border = std::max(1.0f, std::round(scale));
    float left = std::round(mouseX + 16 * scale);
    if (left + boxWidth > axes.area.right) left = std::round(mouseX - 16 * scale - boxWidth);
    const float top = std::round(std::max(0.0f, mouseY - 12 * scale - boxHeight));
    painter.rectangle(left - border, top - border, boxWidth + 2 * border, boxHeight + 2 * border, style_.text_color, 0.35f);
    painter.rectangle(left, top, boxWidth, boxHeight, style_.panel_color);
    const auto put = [&](const Label& label, float x, float middle, float opacity) {
        painter.draw(label, x, middle - float(label.height) / 2, style_.text_color, opacity);
    };
    float middle = top + pad / 2 + line / 2;
    put(title, left + pad, middle, 1);
    for (size_t i = 0; i < rows.size(); ++i) {
        middle += line;
        painter.rectangle(left + pad, middle - 1.5f * scale, 16 * scale, 3 * scale, near[i].second->color);
        put(*rows[i].first, left + pad + swatch, middle, 0.85f);
        put(*rows[i].second, left + boxWidth - pad - float(rows[i].second->width), middle, 1);
    }
}
