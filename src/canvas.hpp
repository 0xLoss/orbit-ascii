#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace orbit {

struct Size {
    int w{}, h{};
    bool operator==(const Size&) const = default;
};

struct Color {
    std::uint8_t r{}, g{}, b{};
    bool operator==(const Color&) const = default;
};

inline Color rgb(float r, float g, float b) {
    auto channel = [](float n) { return static_cast<std::uint8_t>(std::clamp(n, 0.f, 255.f)); };
    return {channel(r), channel(g), channel(b)};
}
inline Color mix(Color a, Color b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return rgb(std::lerp(float(a.r), float(b.r), t), std::lerp(float(a.g), float(b.g), t),
               std::lerp(float(a.b), float(b.b), t));
}
inline Color gain(Color c, float f) {
    return rgb(c.r * f, c.g * f, c.b * f);
}
inline float smooth(float lo, float hi, float x) {
    const float t = std::clamp((x - lo) / (hi - lo), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

constexpr Color frost{216, 234, 239}, ice{115, 215, 221}, muted{127, 150, 170}, gold{249, 190, 115};

struct Cell {
    char32_t glyph{U' '};
    Color color{};
    Color background{};
    bool operator==(const Cell&) const = default;
};

class Canvas {
  public:
    void clear(Size size);
    Size size() const { return size_; }
    const std::vector<Cell>& cells() const { return cells_; }
    void put(int x, int y, char32_t glyph, Color color);
    void put(int x, int y, Cell cell);
    void fade(float brightness);
    void text(int x, int y, std::u32string_view value, Color color);
    void centered(int y, std::u32string_view value, Color color);
    void rule(int x, int y, int width, Color color);
    void scrim(int x, int y, Size area);

  private:
    Size size_{};
    std::vector<Cell> cells_;
};

char density(float value);

}
