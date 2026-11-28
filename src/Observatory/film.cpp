#include "film.hpp"

#include <array>

namespace orbit::observatory {

float random(std::uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    n ^= n >> 16;
    return float(n >> 8) / 16777216.f;
}

float noise(float x, float y) {
    static const auto values = [] {
        std::array<float, 128 * 128> a{};
        for (unsigned i = 0; i < a.size(); ++i)
            a[i] = random(i + 517);
        return a;
    }();
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx) & 127, iy = int(fy) & 127, jx = (ix + 1) & 127, jy = (iy + 1) & 127;
    float u = x - fx, v = y - fy;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    return std::lerp(std::lerp(values[iy * 128 + ix], values[iy * 128 + jx], u),
                     std::lerp(values[jy * 128 + ix], values[jy * 128 + jx], u), v);
}

float cloud(float x, float y) {
    return .56f * noise(x, y) + .29f * noise(1.86f * x + .71f * y + 17, 1.86f * y - .71f * x) +
           .15f * noise(4.4f * x - 3, 4.4f * y + 11);
}

Cell light(Cell base, Color color, float strength, char32_t mark) {
    if (strength <= .012f)
        return base;
    const float t = sat(strength);
    base.background = add(base.background, color, .40f * t);
    if (t > .07f) {
        base.color = mix(base.glyph == ' ' ? base.background : base.color, color, std::sqrt(t));
        base.glyph = mark ? mark : density(.09f + .88f * t);
    }
    return base;
}

namespace {
Cell inkOver(Cell c, Color pigment, float strength, char32_t glyph) {
    const float t = sat(strength);
    const Color halo = gain(pigment, glyph == '.' ? .18f : .31f);
    const Color paper{std::max(c.background.r, halo.r), std::max(c.background.g, halo.g),
                      std::max(c.background.b, halo.b)};
    c.background = mix(c.background, paper, .54f * t);
    c.color = mix(c.glyph == ' ' ? c.background : c.color, pigment, std::sqrt(t));
    c.glyph = glyph;
    return c;
}
}

Stage::Stage(Canvas& canvas, float aspect, float seconds, float duration)
    : film(canvas), size(canvas.size()), time(seconds), progress(sat(seconds / duration)),
      unit(std::min(size.w / 3.15f, size.h * aspect * .5f)), dx(1 / unit), dy(aspect / unit),
      halfX(size.w * dx * .5f), halfY(size.h * dy * .5f) {
}

void Stage::point(V p, Color color, float strength, char32_t mark) {
    if (strength < .025f)
        return;
    const int x = column(p.x), y = row(p.y);
    if (x >= 0 && x < size.w && y >= 0 && y < size.h)
        film.put(x, y, inkOver(film.cells()[y * size.w + x], color, strength, mark));
}

void Stage::line(V a, V b, Color color, float strength, char32_t mark) {
    if (strength < .02f)
        return;
    const V delta = b - a;
    const int steps = std::clamp(int(std::ceil(std::max(std::abs(delta.x) / dx, std::abs(delta.y) / dy))), 1,
                                 2 * (size.w + size.h));
    if (!mark)
        mark = std::abs(delta.x) > 2 * std::abs(delta.y)   ? '-'
               : std::abs(delta.y) > 2 * std::abs(delta.x) ? '|'
               : delta.x * delta.y > 0                     ? '/'
                                                           : '\\';
    int last = -1;
    for (int i = 0; i <= steps; ++i) {
        const V p = between(a, b, float(i) / steps);
        const int x = column(p.x), y = row(p.y);
        if (x < 0 || x >= size.w || y < 0 || y >= size.h)
            continue;
        const int index = y * size.w + x;
        if (index != last)
            film.put(x, y, inkOver(film.cells()[index], color, strength, mark));
        last = index;
    }
}

void Stage::glow(V center, V radius, Color color, float strength) {
    if (strength < .015f || radius.x <= 0 || radius.y <= 0)
        return;
    region(center, radius, [&](V p, Cell c) {
        const float fall = sat(1 - sq(p.x / radius.x) - sq(p.y / radius.y));
        return light(c, color, strength * fall * fall);
    });
}

void Stage::star(V center, float radius, Color color, float strength) {
    if (strength < .02f)
        return;
    glow(center, {radius, radius}, color, strength * .72f);
    line(center - V{1.5f * radius, 0}, center + V{1.5f * radius, 0}, color, strength * .22f, '-');
    point(center, color, strength, '+');
}

void Stage::stars(unsigned seed, float drift, float brightness, float floorY) {
    const int count = std::clamp(size.w * size.h / 19, 18, 1400);
    for (int i = 0; i < count; ++i) {
        const auto k = seed + unsigned(i) * 7;
        const float depth = random(k + 2);
        const V p{(2 * fract(random(k) + drift * (.035f + .08f * depth)) - 1) * halfX,
                  (2 * random(k + 1) - 1) * halfY};
        if (p.y < floorY)
            continue;
        const float shine =
            (.29f + .71f * depth) * brightness * (.93f + .07f * std::sin(.53f * time + k % 61));
        point(p, mix({151, 201, 255}, {255, 213, 166}, random(k + 4)), shine,
              depth > .975f  ? '+'
              : depth > .88f ? '*'
                             : '.');
    }
}

void Stage::polygon(std::span<const V> v, Cell ink) {
    if (v.size() < 3)
        return;
    float ylo = v[0].y, yhi = ylo;
    for (V p : v) {
        ylo = std::min(ylo, p.y);
        yhi = std::max(yhi, p.y);
    }
    for (int y = std::max(0, row(yhi)); y <= std::min(size.h - 1, row(ylo)); ++y) {
        const float scan = world(0, y).y;
        bool drawing = false;
        float start = 0;
        //Convex silhouettes have two crossings per row.
        for (std::size_t j = 0; j < v.size(); ++j) {
            const V a = v[j], b = v[(j + 1) % v.size()];
            if ((a.y > scan) == (b.y > scan))
                continue;
            const float x = std::lerp(a.x, b.x, (scan - a.y) / (b.y - a.y));
            if (drawing) {
                const int l = std::max(0, int(std::ceil((std::min(start, x) + halfX) / dx - .5f)));
                const int r = std::min(size.w - 1, int(std::floor((std::max(start, x) + halfX) / dx - .5f)));
                for (int col = l; col <= r; ++col)
                    film.put(col, y, ink);
            }
            start = x;
            drawing = !drawing;
        }
    }
}

Cell deepSpace(V p, float drift, Color tint) {
    const float dust = cloud(1.35f * p.x + drift, 2.6f * p.y - .31f * p.x + 9);
    const float veil = peak(p.y + .32f * p.x + .19f * std::sin(2 * p.x + drift) + .58f * (dust - .5f), .62f);
    const float mist = veil * dust;
    const Color bg = mix({4, 7, 18}, tint, .12f * dust + .55f * mist);
    return {mist > .46f && noise(31 * p.x, 33 * p.y) > .7f ? U'.' : U' ', gain(tint, .48f), bg};
}
}
