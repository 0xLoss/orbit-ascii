#include "scenes.hpp"

#include <array>

namespace orbit::observatory {
namespace {
struct Rib {
    float x, back, belly;
};
constexpr std::array ribs{Rib{-1.26f, .025f, -.018f}, Rib{-1.04f, .055f, -.047f}, Rib{-.76f, .12f, -.10f},
                          Rib{-.48f, .20f, -.19f},    Rib{-.12f, .277f, -.261f},  Rib{.24f, .307f, -.292f},
                          Rib{.56f, .292f, -.265f},   Rib{.82f, .231f, -.185f},   Rib{.98f, .145f, -.084f},
                          Rib{1.052f, .064f, .003f},  Rib{1.065f, .044f, .039f}};
}

void livingAbyss(Stage& s) {
    const float p = s.progress, t = s.time, reveal = smooth(.20f, .58f, p),
                kick = window(.55f, .63f, .69f, .77f, p);
    s.field([&](V v) {
        const float depth = sat(.56f + .38f * v.y);
        const float fan =
            v.x / std::max(.65f, 2.0f + .42f * v.y) + .16f * v.y + .026f * std::sin(.33f * t + 2 * v.y);
        const float ray = sq(.5f + .5f * std::sin(24 * fan + .22f * t)) * noise(8 * fan, .055f * t + 21);
        return skyColor(mix({3, 13, 29}, {21, 108, 137}, depth * (.31f + .56f * ray)));
    });
    for (int i = 0; i < std::clamp(s.size.w * s.size.h / 12, 45, 1600); ++i) {
        const unsigned k = 281 + 7 * i;
        const float d = random(k);
        const V v{(fract(random(k + 1) - t * (.001f + .004f * d)) * 2 - 1) * s.halfX,
                  (fract(random(k + 2) + .002f * t + .013f * std::sin(.24f * t + i)) * 2 - 1) * s.halfY};
        const float glint = .25f + .66f * sq(.5f + .5f * std::sin(t * (.28f + d) + k));
        s.point(v, mix({55, 189, 213}, {143, 252, 192}, d), glint, d > .93f ? '*' : '.');
    }

    const float size = .96f + .15f * std::sin(pi * p);
    const V center{-3.0f + 6.3f * smooth(.03f, .96f, p), .07f + .09f * std::sin(.16f * t)};
    auto sway = [&](float x) {
        return (1 - smooth(-1.25f, -.22f, x)) * (.085f + .18f * kick) * std::sin(.64f * t + 2.7f * x);
    };
    auto place = [&](V v) {
        v.y += sway(v.x);
        return center + v * size;
    };
    auto fin = [&](std::array<V, 5> points, Color color) {
        for (auto& v : points)
            v = place(v);
        s.polygon(points, material(color, .36f, .67f));
        for (std::size_t j = 1; j < points.size(); ++j)
            s.line(points[j - 1], points[j], {86, 229, 220}, reveal * .33f);
    };
    const float flap = .13f * std::sin(.50f * t) + .20f * kick;
    fin({V{-1.15f, .015f}, {-1.36f, .19f}, {-1.68f, .28f + flap}, {-1.52f, .087f}, {-1.29f, -.055f}},
        {17, 63, 80});
    fin({V{-1.15f, 0}, {-1.34f, -.06f}, {-1.61f, -.22f - flap}, {-1.39f, -.21f}, {-1.21f, -.085f}},
        {19, 67, 86});
    fin({V{-.64f, .14f}, {-.61f, .29f}, {-.55f, .32f}, {-.39f, .22f}, {-.30f, .17f}}, {19, 55, 78});
    s.region(center, {1.30f * size, .52f * size}, [&](V rel, Cell c) {
        const float x = rel.x / size, y = rel.y / size - sway(x);
        if (x < ribs.front().x || x >= ribs.back().x)
            return c;
        auto next =
            std::upper_bound(ribs.begin(), ribs.end(), x, [](float value, Rib r) { return value < r.x; });
        const auto a = next[-1], b = *next;
        const float u = (x - a.x) / (b.x - a.x);
        const float back = std::lerp(a.back, b.back, u), belly = std::lerp(a.belly, b.belly, u);
        if (y > back || y < belly)
            return c;
        const float height = (y - belly) / (back - belly), skin = cloud(x * 7 + .4f, y * 14 + 3);
        const float ventral = (1 - smooth(.13f, .73f, height)) * smooth(-.47f, .59f, x);
        Color hide = mix({16, 42, 64}, {61, 130, 142}, .35f * skin + ventral * .62f);
        const float pleats = sq(.5f + .5f * std::sin(126 * (y + .11f * sq(x - .19f))));
        hide = mix(hide, {149, 211, 204}, ventral * pleats * .71f);
        const float rim = std::exp(-30 * (back - y)) * (.39f + .61f * skin);
        hide = add(hide, {44, 161, 161}, rim * reveal);
        return material(gain(hide, .23f + .89f * reveal), .12f + .39f * ventral + .32f * rim, .61f);
    });
    const V eye = place({.60f, .057f});
    s.line(place({.63f, -.017f}), place({.87f, .001f}), {20, 39, 58}, reveal * .8f, '-');
    s.line(place({.87f, .001f}), place({1.045f, .047f}), {30, 57, 70}, reveal * .8f, '-');
    s.point(eye, {173, 236, 225}, reveal * .9f, 'o');
    fin({V{.31f, -.09f},
         {.14f, -.22f},
         {-.59f, -.56f + .055f * std::sin(.34f * t)},
         {-.42f, -.31f},
         {.18f, -.065f}},
        mix({16, 45, 64}, {69, 155, 159}, reveal));
    for (unsigned i = 0; i < 87; ++i) {
        const float u = random(472 + i * 9), release = fract(random(473 + i * 9) + .48f * t);
        const V v =
            place({.22f - .79f * u - .16f * release,
                   -.13f - .39f * u + .055f * u * std::sin(.34f * t) + .051f * std::sin(6 * u) * release});
        s.point(v, mix({81, 221, 209}, {209, 250, 224}, u), reveal * (1 - release) * (.27f + .69f * u), '.');
    }
    const float wake = smooth(.58f, .82f, p) * (1 - .34f * smooth(.91f, 1, p));
    if (wake > .01f)
        for (int arm = 0; arm < 2; ++arm) {
            const V corePos{-.48f + arm * .90f + .26f * (p - .68f), -.04f - arm * .27f};
            for (unsigned i = 0; i < 330; ++i) {
                const unsigned k = 811 + 19 * i + arm * 1000;
                const float u = random(k),
                            angle = (arm ? -1.f : 1.f) * (10.4f * u + .48f * (t - 31) / (1 + u)) +
                                    .48f * (random(k + 1) - .5f);
                const float r =
                    .035f + (.33f + .18f * wake) * u + (.065f + .095f * u) * (random(k + 2) - .5f);
                const V at = corePos + V{1.36f * r * std::cos(angle) + .12f * u * std::sin(2 * angle),
                                         .70f * r * std::sin(angle)};
                s.point(at, mix({50, 209, 222}, {177, 255, 195}, random(k + 3)),
                        wake * (.19f + .67f * random(k + 4)), u > .64f ? '.' : ':');
            }
        }
}
}
