#include "canvas.hpp"

namespace orbit {

void Canvas::clear(Size size) {
    size_ = size;
    cells_.assign(static_cast<std::size_t>(size.w) * size.h, {});
}

void Canvas::put(int x, int y, char32_t glyph, Color color) {
    if (x >= 0 && x < size_.w && y >= 0 && y < size_.h) {
        auto& cell = cells_[y * size_.w + x];
        cell.glyph = glyph;
        cell.color = glyph == U' ' ? Color{} : color;
    }
}

void Canvas::put(int x, int y, Cell cell) {
    if (x >= 0 && x < size_.w && y >= 0 && y < size_.h)
        cells_[y * size_.w + x] = cell;
}

void Canvas::fade(float brightness) {
    for (auto& cell : cells_) {
        cell.background = gain(cell.background, brightness);
        cell.color = gain(cell.color, brightness);
        if (std::max({cell.color.r, cell.color.g, cell.color.b}) < 10) {
            cell.glyph = U' ';
            cell.color = {};
        }
    }
}

void Canvas::text(int x, int y, std::u32string_view value, Color color) {
    for (char32_t c : value)
        put(x++, y, c, color);
}

void Canvas::centered(int y, std::u32string_view value, Color color) {
    text((size_.w - static_cast<int>(value.size())) / 2, y, value, color);
}

void Canvas::rule(int x, int y, int width, Color color) {
    for (int i = 0; i < width; ++i)
        put(x + i, y, U'-', color);
}

void Canvas::scrim(int x, int y, Size area) {
    constexpr int feather = 5;
    const int right = x + area.w, bottom = y + area.h;
    for (int row = std::max(0, y - feather); row < std::min(size_.h, bottom + feather); ++row) {
        for (int col = std::max(0, x - feather); col < std::min(size_.w, right + feather); ++col) {
            auto& cell = cells_[row * size_.w + col];
            const int dx = std::max({x - col, col - right, 0}), dy = std::max({y - row, row - bottom, 0});
            if (!dx && !dy)
                cell = {};
            else {
                const float light = smooth(0, feather, float(std::max(dx, 2 * dy)));
                cell.color = gain(cell.color, light);
                cell.background = gain(cell.background, light);
            }
        }
    }
}

char density(float value) {
    constexpr std::string_view ramp = " .,:;!i+*ox%#@";
    return ramp[static_cast<std::size_t>(std::clamp(value, 0.f, 1.f) * (ramp.size() - 1) + .5f)];
}

}
