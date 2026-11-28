#include "scenes.hpp"

namespace orbit::observatory {
namespace {
float mountains(float x) {
    return .06f + .19f * std::abs(std::sin(2.4f * x + .8f)) + .11f * std::abs(std::sin(6.7f * x)) +
           .055f * noise(14 * x, 3);
}
struct Floe {
    float edge, offset;
};
Floe fracture(V v) {
    const int x = int(std::floor(v.x)), y = int(std::floor(v.y));
    float a = 20, b = 20, offset = 0;
    for (int j = y - 1; j <= y + 1; ++j)
        for (int i = x - 1; i <= x + 1; ++i) {
            const unsigned k = std::uint32_t(i) * 1783u + std::uint32_t(j) * 7949u;
            const V p{i + .16f + .68f * random(k), j + .16f + .68f * random(k + 1)};
            const float d = dot(v - p, v - p);
            if (d < a) {
                b = a;
                a = d;
                offset = random(k + 2) - .5f;
            } else
                b = std::min(b, d);
        }
    return {std::sqrt(b) - std::sqrt(a), offset};
}
}

void auroraTransit(Stage& s) {
    const float t = s.time, p = s.progress, tilt = smooth(.24f, .89f, p), horizon = -.08f + .28f * tilt;
    const float crown = smooth(.42f, .93f, p);
    s.field([&](V v) {
        const bool reflection = v.y < horizon;
        const float depth = std::abs(v.y - horizon);
        Floe floe{1, 0};
        float x = v.x + .09f * p, y = depth;
        if (reflection) {
            const float n = noise(9 * x, 12 * depth);
            floe = fracture({2.9f * x / (.55f + depth) + tilt * .37f * n, 3.4f * depth + .21f * n});
            x += tilt * (.21f * floe.offset + .016f * std::sin(41 * depth - t * .34f));
            y = depth * (1 + .10f * tilt * floe.offset);
        }
        Color night = mix({25, 52, 80}, {7, 13, 36}, smooth(0, 1.24f, y));
        Cell c = skyColor(night);
        for (int band = 0; band < 2; ++band) {
            const float drift = .13f * t + band * 2.3f;
            const float foldX = x * (1 + .25f * y) + .21f * y * std::sin(2 * x + drift * .4f);
            const float hem = .36f + .16f * band + .14f * std::sin(2.9f * foldX + drift) +
                              .08f * std::sin(6.1f * foldX - drift * .51f);
            const float up = y - hem;
            if (up < -.09f || up > .91f)
                continue;
            const float threads = .45f + .55f * noise(32 * foldX + drift, band + drift * .09f);
            const float folds = .50f + .50f * sq(std::cos(3.6f * foldX + drift * .75f));
            const float fall =
                std::exp(-3.3f * std::max(0.f, up)) * (1 - smooth(.24f + .35f * threads, .87f, up));
            const float strength = smooth(-.09f, .023f, up) * fall * threads * folds * (1 - .22f * band);
            Color glow = mix(band ? Color{74, 237, 198} : Color{75, 255, 138}, {211, 107, 251},
                             smooth(.045f, .32f, up));
            c = light(c, glow, strength * 1.58f, up > .12f ? '|' : 0);
        }
        if (crown > .01f) {
            const V d{x - .10f, y - .96f};
            const float r = length(d), a = std::atan2(d.y, d.x);
            const float shafts = sq(.5f + .5f * std::sin(21 * a + .38f * t + 2 * std::sin(8 * a))) *
                                 (.45f + .55f * noise(11 * a, .08f * t));
            c = light(c, mix({98, 248, 176}, {202, 131, 255}, sat(r)),
                      crown * shafts * .85f * window(.028f, .16f, .50f, .91f, r));
        }
        const float ridge = mountains(x);
        if (y < ridge) {
            const float facet = mountains(x + .013f) - mountains(x - .013f);
            const float snow =
                smooth(-.14f, .16f, y - ridge + .085f + 6.5f * facet + .08f * noise(18 * x, 14 * y));
            c = material(mix({23, 37, 59}, {161, 193, 200}, snow), .13f + .51f * snow, .54f);
        }
        if (reflection) {
            c.background = mix(gain(c.background, .76f), {19, 52, 78}, .16f + .17f * tilt);
            c.color = gain(c.color, .76f);
            const float crack = tilt * (1 - smooth(.013f, .075f, floe.edge)) * smooth(.035f, .29f, depth);
            c = light(c, {143, 223, 231}, crack * (.43f + .49f * noise(26 * x, 11 * depth)),
                      crack > .5f ? '/' : '.');
        }
        return c;
    });
    for (unsigned i = 0; i < 180; ++i) {
        const V d{(2 * random(401 + 3 * i) - 1) * s.halfX, random(402 + 3 * i) * s.halfY};
        if (d.y < mountains(d.x + .09f * p) + .02f)
            continue;
        const float shine = .27f + .51f * random(403 + 3 * i);
        s.point({d.x, horizon + d.y}, {210, 225, 244}, shine, '.');
        s.point({d.x, horizon - d.y}, {158, 201, 224}, shine * (.69f - .37f * tilt), '.');
    }
}
}
