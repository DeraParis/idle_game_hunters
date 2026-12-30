#include "frontend/Hud.hpp"

void Hud::setButtons(const std::vector<std::string>& texts) {
    buttons_.resize(texts.size());
    for (size_t i = 0; i < texts.size(); ++i) buttons_[i].label.text = texts[i];
}

int Hud::buttonAt(float x, float y) const {
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const Button& b = buttons_[i];
        if (x >= b.left && x < b.right && y >= b.top && y < b.bottom) return int(i);
    }
    return -1;
}

bool Hud::countFrame(float seconds) {
    ++frames_;
    elapsed_ += seconds;
    if (elapsed_ < p_.fps_update_seconds) return false;
    fps_ = int(float(frames_) / elapsed_ + 0.5f);
    frames_ = 0;
    elapsed_ = 0;
    return true;
}

void Hud::setPanel(const std::optional<Panel>& panel) {
    panel_ = panel;
    if (!panel) return;
    title_.text = panel->title;
    subtitle_.text = panel->subtitle;
    if (rows_.size() < panel->rows.size()) rows_.resize(panel->rows.size());
    for (size_t i = 0; i < panel->rows.size(); ++i) {
        rows_[i].first.text = panel->rows[i].first;
        rows_[i].second.text = panel->rows[i].second;
    }
}

void Hud::draw(const Painter& painter, int width, int height, float pixelScale) {
    const float margin = p_.margin * pixelScale;
    const float textSize = p_.text_size * pixelScale, titleSize = p_.title_size * pixelScale;
    const auto drawLabel = [&](const Label& label, float x, float y, float opacity = 1) {
        painter.draw(label, x, y, p_.text_color, opacity);
    };

    float cornerTop = std::round(margin);
    float left = std::round(margin);
    for (Button& b : buttons_) {
        painter.prepare(b.label, textSize, true);
        b.left = left;
        b.top = std::round(margin);
        b.right = b.left + float(b.label.width) + 2 * margin;
        b.bottom = b.top + float(b.label.height) + margin;
        painter.rectangle(b.left, b.top, b.right - b.left, b.bottom - b.top, p_.panel_color, p_.button_opacity);
        drawLabel(b.label, b.left + margin, b.top + margin / 2);
        left = b.right + std::round(margin / 2);
        cornerTop = b.bottom + std::round(margin / 2);
    }
    painter.prepare(corner_, textSize, true);
    if (corner_.width > 0) {
        // A dark copy underneath keeps it readable over snow and sky.
        const float shadow = std::max(1.0f, std::round(pixelScale));
        painter.draw(corner_, std::round(margin) + shadow, cornerTop + shadow, {0, 0, 0}, 0.75f);
        drawLabel(corner_, margin, cornerTop);
    }
    if (panel_) {
        const float panelWidth = p_.panel_width * pixelScale, left = float(width) - panelWidth;
        painter.rectangle(left, 0, panelWidth, float(height), p_.panel_color, p_.panel_opacity);
        const float x = left + 2 * margin, right = float(width) - 2 * margin;
        float y = 2 * margin;
        painter.prepare(title_, titleSize, true);
        drawLabel(title_, x, y);
        y += float(title_.height) + 0.3f * margin;
        painter.prepare(subtitle_, textSize);
        drawLabel(subtitle_, x, y, 0.85f);
        y += float(subtitle_.height) + margin;
        if (!panel_->slots.empty()) {
            const float step = std::min((right - x) / float(panel_->slots.size()), 40 * pixelScale), size = step * 0.75f;
            for (size_t i = 0; i < panel_->slots.size(); ++i) {
                const float at = x + step * float(i), inset = size * 0.08f;
                painter.rectangle(at, y, size, size, p_.text_color, 0.35f);  // frame
                painter.rectangle(at + inset, y + inset, size - 2 * inset, size - 2 * inset,
                          panel_->slots[i] ? panel_->slotColor : p_.panel_color, 1);
            }
            y += size + 1.5f * margin;
        }
        for (size_t i = 0; i < panel_->rows.size(); ++i) {
            auto& [name, value] = rows_[i];
            painter.prepare(name, textSize);
            painter.prepare(value, textSize, true);
            drawLabel(name, x, y, 0.75f);
            drawLabel(value, right - float(value.width), y);
            y += float(name.height) + 0.6f * margin;
        }
    }
}
