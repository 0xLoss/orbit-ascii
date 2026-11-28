#include "scenes.hpp"

#include <array>

namespace orbit::observatory {
namespace {
struct Burst {
    float at, x, height;
    int cluster;
    unsigned seed;
};
constexpr std::array fronts{Burst{3.8f, -.92f, 0, 0, 28}, Burst{9.2f, .62f, .37f, 2, 191},
                            Burst{15.3f, -.55f, .54f, 3, 877}, Burst{21.2f, .20f, .82f, 5, 187},
                            Burst{27.7f, -.24f, .68f, 4, 558}};
float limb(float x) {
    return -.11f - .075f * x * x;
}

void filament(Stage& s, V base, float height, float lean, float age, unsigned seed) {
    const float growth = smooth(.12f, .90f, age), fade = 1 - smooth(1.05f, 3.8f, age);
    if (growth <= 0 || fade <= 0)
        return;
    const V crown = base + V{lean, height};
    s.glow(crown, {.22f * height, .135f * height}, {255, 62, 87}, fade * growth * .65f);
    for (unsigned j = 0; j < 5; ++j) {
        const float fan = float(j) / 4 - .5f, reach = .79f + .22f * random(seed + 47 * j);
        V prev = base + V{.24f * height * fan, .08f * random(seed + j)};
        for (unsigned k = 1; k <= 12; ++k) {
            const float u = k / 12.f;
            if (u > growth)
                break;
            const float jitter = (random(seed + 13 * j + k) - .5f) * .046f * height;
            V v = base + V{lean * u + height * fan * (.24f + .43f * smooth(.35f, 1, u)) + jitter +
                               .030f * std::sin(5 * u + j),
                           height * u * reach};
            const Color red = mix({135, 98, 231}, {255, 64, 79}, smooth(.12f, .72f, u));
            s.line(prev, v, red, fade * (.25f + .62f * u));
            if ((j + k) % 5 == 0 && k > 3) {
                const V fork = v + V{fan * .23f * height, .083f * height};
                s.line(v, fork, red, fade * .65f);
                s.line(fork, fork + V{fan * .17f * height, .069f * height}, red, fade * .53f);
            }
            prev = v;
        }
    }
}
}

void redSprites(Stage& s) {
    const float t = s.time, p = s.progress, travel = .35f * p;
    s.field([&](V v) {
        const float x = v.x + travel, horizon = limb(x), alt = v.y - horizon;
        if (alt > 0) {
            const float air = std::exp(-alt / .065f);
            return skyColor(add(mix({16, 16, 44}, {4, 8, 24}, smooth(.04f, .82f, alt)), {47, 132, 201}, air));
        }
        const float n = cloud(3.6f * x + .024f * t, 7.3f * alt - .018f * t);
        const float anvils = smooth(.33f, .67f, n);
        Color c = mix({18, 23, 48}, {82, 90, 133}, anvils * (.67f + .28f * n));
        c = add(c, {68, 134, 216}, .52f * std::exp(46 * alt));
        for (const auto& b : fronts) {
            const float age = t - b.at;
            const float pulse = window(0, .13f, .23f, 1.85f, age);
            if (pulse > 0) {
                const float glow = std::exp(-sq((x - b.x) / .37f) - sq((alt + .16f) / .24f));
                c = add(c, {255, 179, 136}, pulse * glow * (.36f + .74f * anvils));
            }
        }
        return material(c, .12f + .56f * anvils, .55f);
    });
    s.stars(609, .09f * p, .76f, -.075f);
    for (const auto& b : fronts) {
        const float age = t - b.at;
        if (age < 0 || age > 5.2f)
            continue;
        const float x = b.x - travel;
        const V foot{x, limb(b.x) - .20f};
        if (age < 1.05f) {
            V prev = foot;
            for (int i = 1; i <= 9; ++i) {
                V v = foot + V{.31f * i / 9, .085f * (random(b.seed + i) - .45f)};
                s.line(prev, v, {218, 205, 255}, window(0, .10f, .18f, .99f, age));
                prev = v;
            }
        }
        for (int j = 0; j < b.cluster; ++j) {
            const float f = float(j) - (b.cluster - 1) * .5f;
            filament(s, {x + f * .225f, limb(b.x) + .065f}, b.height * (.72f + .32f * random(b.seed + j)),
                     .073f * f, age - .12f * j, b.seed + 83 * j);
        }
        if (b.cluster)
            s.glow({x, limb(b.x) + b.height + .085f}, {.18f + .044f * b.cluster, .043f}, {254, 92, 109},
                   .64f * window(.78f, 1.13f, 1.90f, 4.7f, age));
    }
}
}
