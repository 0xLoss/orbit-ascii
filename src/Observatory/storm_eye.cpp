#include "scenes.hpp"

#include <array>

namespace orbit::observatory {
namespace {
struct Strike {
    float at;
    V head;
    unsigned seed;
};
constexpr std::array strikes{Strike{4.1f, {-.63f, .72f}, 83}, Strike{12.7f, {.94f, .56f}, 912},
                             Strike{21.2f, {-.91f, .58f}, 155}};
float charge(float age) {
    return window(0, .15f, .25f, 1.15f, age);
}
}

void stormEye(Stage& s) {
    const float t = s.time, p = s.progress, entry = smooth(.36f, .80f, p), gust = 1 - entry;
    const float wind = t - std::max(0.f, t - 31.f) * .96f;
    const V eye{1.20f - 1.16f * entry + .06f * gust * std::sin(wind * .68f), .24f - .06f * entry};
    const float mouth = .04f + .69f * entry;
    auto radius = [&](V d) { return std::hypot(d.x * .84f, d.y); };
    s.field([&](V v) {
        const V d = v - eye;
        const float r = radius(d), a = std::atan2(d.y, d.x);
        const float eddy = cloud(v.x * 2.8f + .054f * wind, v.y * 3.7f - .09f * wind);
        const float wall = mouth + .084f * std::sin(3 * a + .15f * wind) + .24f * (eddy - .5f);
        const float depth = r - wall;
        Cell inside;
        if (depth < .17f && entry > .12f) {
            const float air = sat((v.y + .25f) * 1.4f);
            Color sky = mix({61, 113, 149}, {8, 16, 46}, air);
            inside = skyColor(mix(sky, {176, 205, 207}, .44f * peak(depth + .03f, .14f)));
            if (v.y < -.25f) {
                const float chop = cloud(v.x * 9 + .16f * wind, v.y * 35);
                const float distance = smooth(.25f, .48f, -v.y);
                inside = material(mix(sky, mix({17, 58, 81}, {88, 163, 163}, chop * chop), distance),
                                  chop * .48f * distance, .72f);
            }
            if (depth < -.16f)
                return inside;
        }
        const float roll = .5f + .5f * std::sin(11 * r - 2.8f * a + 7.3f * eddy - .33f * wind);
        const float seam = peak(depth - .05f, .22f);
        const float lift = sat(.17f + .42f * roll + .67f * (eddy - .30f) + .33f * seam);
        Color mist = mix({29, 33, 64}, {106, 139, 165}, lift);
        mist = mix(mist, {208, 227, 221}, smooth(.66f, 1.f, lift) * (.60f + .35f * seam));
        for (const auto& flash : strikes) {
            const V q = v - flash.head;
            mist = add(mist, {131, 147, 245},
                       charge(t - flash.at) * std::exp(-5 * dot(q, q)) * (.28f + .68f * eddy));
        }
        if (v.y < -.47f && entry < .7f) {
            const float sea = smooth(.47f, .85f, -v.y) * (1 - entry);
            const float foam = smooth(.56f, .76f, cloud(v.x * 8 + wind * .23f, v.y * 39 + 3 * eddy));
            mist = mix(mist, mix({18, 66, 83}, {169, 213, 213}, foam), sea);
        }
        Cell c = material(mist, .13f + .67f * lift, .52f);
        if (entry > .12f && depth < .17f) {
            const float wisps = smooth(-.16f, .17f, depth + .095f * (eddy - .5f));
            c.background = mix(inside.background, c.background, wisps);
            c.color = mix(inside.background, c.color, wisps);
            if (wisps < .25f)
                c.glyph = inside.glyph;
        }
        return c;
    });
    if (entry > .12f)
        for (int i = 0; i < 135; ++i) {
            const V d{(random(i * 3 + 1) - .5f) * 1.9f, (random(i * 3 + 2) - .5f) * 1.5f};
            if (radius(d) < mouth - .14f && eye.y + d.y > -.20f)
                s.point(eye + d, {210, 225, 255}, (.3f + .6f * random(i + 31)) * entry, '.');
        }
    for (const auto& flash : strikes) {
        const float glow = charge(t - flash.at);
        if (glow <= .02f)
            continue;
        V last = flash.head;
        for (int i = 1; i <= 12; ++i) {
            const float u = i / 12.f;
            const V v = flash.head + V{-.19f * u + .11f * (random(flash.seed + i) - .5f), -.68f * u};
            s.line(last, v, {221, 229, 255}, glow);
            if (i == 4 || i == 7)
                s.line(v, v + V{.16f, -.11f}, {169, 192, 255}, glow * .76f);
            last = v;
        }
    }
    if (gust > .02f)
        for (int i = 0; i < std::clamp(s.size.w * s.size.h / 26, 24, 500); ++i) {
            const unsigned k = i * 9 + 321;
            const float z = .3f + .7f * random(k);
            V v{(2 * fract(random(k + 1) - .16f * t * z) - 1) * s.halfX,
                (2 * fract(random(k + 2) - .41f * t * z) - 1) * s.halfY};
            s.line(v, v + V{-.055f * z, -.15f * z}, {143, 201, 231}, gust * .75f * z, '/');
        }
}
}
