#include "scenes.hpp"

#include <array>

namespace orbit::observatory {
namespace {
struct Galaxy {
    V center;
    Rotation tilt;
    float size, pitch, turn;
    Color dust, core;
};
V spiral(const Galaxy& g, float r, float a) {
    return g.center + g.tilt({g.size * r * std::cos(a), g.size * r * std::sin(a) * g.pitch});
}
float arm(float r) {
    return 4.7f * std::log1p(3.1f * r);
}
void disk(Stage& s, const Galaxy& g) {
    const float limit = 1.51f * g.size;
    s.region(g.center, {limit, limit}, [&](V v, Cell c) {
        V d = g.tilt.undo(v) * (1 / g.size);
        d.y /= g.pitch;
        const float r = length(d);
        if (r > 1.5f)
            return c;
        const float a = std::atan2(d.y, d.x), n = cloud(8 * d.x + 16, 8 * d.y + 7);
        const float phase = a - arm(r) - g.turn + .24f * (n - .5f);
        const float crest = std::pow(.5f + .5f * std::cos(2 * phase), 3.f);
        const float mass =
            (.29f + crest * (.34f + .70f * n)) * std::exp(-.89f * r) * (1 - smooth(1, 1.5f, r));
        c = light(c, mix(g.dust, g.core, .48f * std::exp(-2 * r)), mass * 1.32f);
        return light(c, g.core, 1.3f * std::exp(-sq(r / .25f)));
    });
    s.glow(g.center, {.23f * g.size, .18f * g.size}, g.core, .70f);
    s.point(g.center, {255, 249, 227}, 1, '@');
}
struct Sun {
    float r, angle, jitter, shine;
};
const auto suns = [] {
    std::array<Sun, 2100> stars{};
    for (unsigned i = 0; i < stars.size(); ++i) {
        const unsigned k = 31 * i + 149;
        const float r = .035f + 1.33f * std::sqrt(random(k)) * std::sqrt(random(k + 1));
        const float scatter = i % 5 ? .91f * (random(k + 2) + random(k + 3) - 1) : tau * random(k + 2);
        stars[i] = {r, arm(r) + pi * (i % 2) + scatter, random(k + 4) - .5f, random(k + 5)};
    }
    return stars;
}();
V bezier(V a, V b, V c, V d, float u) {
    const float v = 1 - u;
    return a * (v * v * v) + b * (3 * v * v * u) + c * (3 * v * u * u) + d * (u * u * u);
}
}

void tidalWaltz(Stage& s) {
    const float p = s.progress, t = s.time, pass = smooth(.07f, .83f, p), tide = smooth(.34f, .85f, p);
    const float zoom = 1 + .18f * smooth(.08f, .43f, p) - .38f * smooth(.65f, 1, p);
    const float x = std::lerp(-.94f, .92f, pass), y = .13f + .22f * std::sin(pi * pass);
    const Galaxy amber{
        {x * zoom, y * zoom}, Rotation(.30f + .53f * pass), .70f * zoom, .65f, .030f * t, {234, 138, 95},
        {255, 233, 167}};
    const Galaxy blue{{-.95f * x * zoom, -y * zoom},
                      Rotation(-.56f - .43f * pass),
                      .66f * zoom,
                      .72f,
                      -.036f * t,
                      {102, 161, 246},
                      {210, 228, 255}};
    s.field([&](V v) { return deepSpace(v, .005f * t, {41, 45, 89}); });
    s.stars(571, -.22f * p, .69f);
    disk(s, blue);
    disk(s, amber);
    const int count = std::clamp(s.size.w * s.size.h / 3, 100, int(suns.size()));
    for (int side = 0; side < 2; ++side) {
        const auto& g = side ? amber : blue;
        const auto& companion = side ? blue : amber;
        const V separation = companion.center - g.center;
        const float inverseDistance = 1 / (.02f + length(separation));
        for (int i = 0; i < count; ++i) {
            const auto& star = suns[(i + (side ? 37 : 0)) % suns.size()];
            const float a = star.angle + g.turn + .18f * std::sin(.025f * t + star.r);
            V v = spiral(g, star.r, a);
            const V d = v - g.center;
            const float facing = dot(d, separation) * inverseDistance;
            const float drag = tide * smooth(.30f, .95f, star.r) * sat(facing / g.size);
            v = v + separation * (.26f * drag) + V{-d.y, d.x} * (.39f * drag);
            s.point(v, mix(g.dust, g.core, sat(star.shine + .28f * star.jitter)),
                    (.29f + .64f * star.shine) * (1 - .20f * star.r), star.shine > .95f ? '*' : '.');
        }
    }
    if (tide > .01f) {
        const V d = blue.center - amber.center, normal{-d.y, d.x};
        const V b = amber.center + d * .27f + normal * .47f, c = blue.center - d * .22f - normal * .4f;
        for (unsigned i = 0; i < 630; ++i) {
            const float u = fract(random(10 * i + 1) + t * .0035f);
            V v = bezier(amber.center, b, c, blue.center, u);
            v.y += (random(10 * i + 2) + random(10 * i + 3) - 1) * (.018f + .085f * std::sin(pi * u)) * zoom;
            s.point(v, mix({255, 192, 128}, {140, 199, 255}, u), tide * (.24f + .55f * random(10 * i + 4)),
                    '.');
        }
        for (int i = 0; i < 2; ++i) {
            const auto& g = i ? amber : blue;
            const float sign = i ? 1.f : -1.f;
            const V root = spiral(g, .76f, arm(.76f) + g.turn + pi * i);
            for (unsigned j = 0; j < 320; ++j) {
                const float u = random(17 * j + 3) * tide;
                V v = bezier(root, g.center + V{.36f * sign, .69f * sign} * zoom,
                             g.center + V{1.61f * sign, .94f * sign} * zoom,
                             g.center + V{1.48f * sign, -.24f * sign} * zoom, u);
                v.y += (random(17 * j + 4) - .5f) * (.025f + .08f * u);
                s.point(v, g.dust, tide * (1 - .74f * u) * (.25f + .48f * random(17 * j + 5)), '.');
            }
        }
    }
}
}
