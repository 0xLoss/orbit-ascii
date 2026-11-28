#pragma once

#include "canvas.hpp"

#include <numbers>
#include <span>

namespace orbit::observatory {

constexpr float pi = std::numbers::pi_v<float>, tau = 2 * pi;
struct V {
    float x{}, y{};
    V operator+(V b) const { return {x + b.x, y + b.y}; }
    V operator-(V b) const { return {x - b.x, y - b.y}; }
    V operator*(float k) const { return {x * k, y * k}; }
};
inline float dot(V a, V b) {
    return a.x * b.x + a.y * b.y;
}
inline float length(V a) {
    return std::sqrt(dot(a, a));
}
inline V between(V a, V b, float t) {
    return a + (b - a) * t;
}
inline float sat(float x) {
    return std::clamp(x, 0.f, 1.f);
}
inline float fract(float x) {
    return x - std::floor(x);
}
inline float window(float a, float b, float c, float d, float x) {
    return smooth(a, b, x) * (1 - smooth(c, d, x));
}
inline float sq(float x) {
    return x * x;
}
inline float peak(float x, float width) {
    return 1 - smooth(0, width, std::abs(x));
}

struct Rotation {
    float c, s;
    explicit Rotation(float angle) : c(std::cos(angle)), s(std::sin(angle)) {}
    V operator()(V p) const { return {c * p.x - s * p.y, s * p.x + c * p.y}; }
    V undo(V p) const { return {c * p.x + s * p.y, -s * p.x + c * p.y}; }
};

float random(std::uint32_t seed);
float noise(float x, float y);
float cloud(float x, float y);
inline Color add(Color a, Color b, float k) {
    return rgb(a.r + b.r * k, a.g + b.g * k, a.b + b.b * k);
}
inline Cell skyColor(Color c) {
    return {U' ', {}, c};
}
inline Cell material(Color color, float texture, float wash = .43f, char32_t mark = 0) {
    const char32_t g = mark ? mark : density(texture);
    return {g, g == U' ' ? Color{} : color, gain(color, wash)};
}
Cell light(Cell base, Color color, float strength, char32_t mark = 0);

class Stage {
  public:
    Stage(Canvas& canvas, float aspect, float seconds, float duration);
    Canvas& film;
    const Size size;
    const float time, progress, unit, dx, dy, halfX, halfY;
    V world(int x, int y) const { return {(x + .5f) * dx - halfX, halfY - (y + .5f) * dy}; }
    int column(float x) const { return int(std::floor((x + halfX) / dx)); }
    int row(float y) const { return int(std::floor((halfY - y) / dy)); }

    template <class F> void field(F shader) {
        for (int y = 0; y < size.h; ++y)
            for (int x = 0; x < size.w; ++x)
                film.put(x, y, shader(world(x, y)));
    }
    template <class F> void region(V center, V extent, F shader) {
        const int l = std::max(0, column(center.x - extent.x)),
                  r = std::min(size.w - 1, column(center.x + extent.x));
        const int t = std::max(0, row(center.y + extent.y)),
                  b = std::min(size.h - 1, row(center.y - extent.y));
        for (int y = t; y <= b; ++y)
            for (int x = l; x <= r; ++x) {
                const auto i = y * size.w + x;
                film.put(x, y, shader(world(x, y) - center, film.cells()[i]));
            }
    }
    void point(V p, Color color, float strength, char32_t mark);
    void line(V a, V b, Color color, float strength, char32_t mark = 0);
    void glow(V center, V radius, Color color, float strength);
    void star(V center, float radius, Color color, float strength);
    void stars(unsigned seed, float drift, float brightness, float floorY = -1000.f);
    void polygon(std::span<const V> vertices, Cell ink);
};

Cell deepSpace(V p, float drift, Color tint);

}
