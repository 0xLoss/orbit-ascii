#include "scenes.hpp"

#include <array>

namespace orbit::observatory {
namespace {
struct Shard {
    V center;
    float radius, depth, seed;
};
}

void ringside(Stage& s) {
    const float t = s.time, p = s.progress, approach = smooth(.04f, .97f, p);
    const float eclipse = window(.40f, .55f, .67f, .82f, p), sunlight = 1 - .81f * eclipse;
    const V planet{.12f + .74f * approach, .08f + .20f * approach};
    const float rad = .35f + .76f * approach;
    const Rotation tilt(.32f - .16f * approach);
    const float opening = .32f - .23f * smooth(.05f, .71f, p);
    s.field([&](V v) { return deepSpace(v, .009f * t, {48, 67, 111}); });
    s.stars(1301, -.44f * p, .85f);
    s.region(planet, {2.36f * rad, 1.4f * rad}, [&](V d, Cell c) {
        const V uv = tilt.undo(d) * (1 / rad);
        const float r2 = dot(uv, uv), z = std::sqrt(std::max(0.f, 1 - r2));
        const float plane = uv.y / opening, ring = std::hypot(uv.x, plane);
        if (r2 <= 1) {
            const float lat = std::asin(std::clamp(uv.y, -1.f, 1.f));
            const float wind = noise(uv.x * 4 + z * 2 + .07f * t, lat * 11);
            const float belt =
                .5f + .21f * std::sin(22 * lat + wind) + .16f * std::cos(37 * lat) + .10f * wind;
            const float day = .26f + .80f * std::sqrt(std::max(0.f, -.73f * uv.x + .28f * uv.y + .62f * z));
            const float shade = 1 - .46f * peak(uv.y + .23f * z, .09f);
            const Color rock = mix({163, 116, 94}, {255, 227, 169}, belt);
            c = material(gain(rock, day * shade), (.3f + .65f * belt) * day, .59f);
        }
        if (ring > 1.20f && ring < 2.32f && (r2 > 1 || -plane * .95f > z)) {
            const float cassini = .16f + .84f * smooth(.020f, .067f, std::abs(ring - 1.86f));
            const float bands = (.70f + .16f * std::sin(101 * ring) + .10f * std::sin(43 * ring)) * cassini;
            const float shadow = uv.x > .18f && plane > 0
                                     ? .32f + .68f * smooth(.47f, .82f, std::abs(uv.y + .38f * uv.x))
                                     : 1.f;
            c = material(gain(mix({118, 131, 161}, {255, 223, 172}, bands), shadow), bands * shadow, .55f);
        }
        return c;
    });
    const float field = smooth(.12f, .53f, p);
    if (field < .01f)
        return;
    constexpr unsigned belt = 156;
    std::array<Shard, belt + 5> shards{};
    const float travel = .23f * t;
    for (unsigned i = 0; i < belt; ++i) {
        const unsigned k = 4100 + i * 11;
        const float d = .18f + 4.5f * fract(random(k) - travel * .12f);
        const float x = (random(k + 1) - .5f) * 5.8f / d - .28f;
        shards[i] = {{x, -.17f + .14f * x + (random(k + 2) - .5f) * 1.34f / d},
                     field * (.016f + .063f * sq(random(k + 3))) / d,
                     d,
                     random(k + 4)};
    }
    for (unsigned i = 0; i < 5; ++i) {
        const float u = sat((p - .18f - i * .12f) / .27f), z = std::lerp(2.35f, .13f, u);
        const V drift{(i % 2 ? .41f : -.46f) / z, (-.20f + .085f * i) / z};
        shards[belt + i] = {{.10f + drift.x, -.14f + drift.y},
                            smooth(0, .14f, u) * (.13f + .035f * random(542 + i)) / z,
                            z,
                            random(359 + i)};
    }
    std::sort(shards.begin(), shards.end(), [](const Shard& a, const Shard& b) { return a.depth > b.depth; });
    for (const auto& rock : shards) {
        if (rock.radius <= 0)
            continue;
        if (std::abs(rock.center.x) > s.halfX + rock.radius ||
            std::abs(rock.center.y) > s.halfY + rock.radius)
            continue;
        const Color iceColor = mix({126, 179, 218}, {244, 223, 181}, rock.seed);
        if (rock.radius < .8f * s.dx) {
            s.point(rock.center, iceColor, field * (.21f + .58f * sunlight), '.');
            continue;
        }
        const float spin = rock.seed * tau + t * (.15f + .11f * rock.seed);
        s.region(rock.center, {rock.radius, rock.radius}, [&](V d, Cell c) {
            const V v = d * (1 / rock.radius);
            const float a = std::atan2(v.y, v.x);
            const float outline = .80f + .10f * std::sin(3 * a + spin) + .08f * std::cos(5 * a - spin);
            if (dot(v, v) > outline * outline)
                return c;
            const float plane = v.x * std::cos(spin) + v.y * std::sin(spin);
            const float facet =
                std::floor(5 * sat(.50f - .41f * v.x + .21f * v.y + .16f * std::sin(2 * a + spin))) / 4;
            Color cut = mix({38, 74, 119}, mix({107, 210, 223}, iceColor, sat(plane + .55f)), facet);
            cut = gain(cut, .38f + .62f * sunlight);
            cut =
                add(cut, {153, 224, 241}, .36f * sunlight * peak(plane - .21f - .27f * std::abs(v.y), .075f));
            return material(cut, .20f + .72f * facet, .53f);
        });
    }
}
}
