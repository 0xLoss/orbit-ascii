#include "scenes.hpp"

namespace orbit::observatory {
namespace {
float illumination(float delay, float front) {
    const float age = front - delay;
    if (age < -.16f)
        return 0;
    return .82f * std::exp(-sq(age / .105f)) +
           .52f * smooth(-.04f, .13f, age) * std::exp(-.75f * std::max(0.f, age));
}
}

void lightEcho(Stage& s) {
    const float p = s.progress, t = s.time, front = 2.36f * (p - .16f);
    constexpr V source{-.38f, .10f};
    const float flash = window(.138f, .151f, .165f, .217f, p);
    s.field([&](V v) {
        const V q = v - source;
        const float r2 = dot(q, q);
        Cell c = deepSpace(v, 0, {47, 39, 87});
        const float warp = cloud(2.8f * v.x + 5, 2.7f * v.y + 12);
        const float grain = cloud(8 * v.x + 2 * warp, 7 * v.y - 3 * warp);
        const float crease = 1 - std::abs(2 * grain - 1);
        const float ripples = .5f + .5f * std::sin(18 * v.y + 8 * v.x + 12 * warp);
        const float bubble = std::hypot((v.x - .05f) / 1.41f, (v.y - .01f) / .85f);
        const float shell = peak(bubble - 1 + .27f * (warp - .5f), .235f);
        const float copper = smooth(.25f, .74f, warp + .18f * ripples) * (.35f + .65f * sq(crease));
        const float pleats = smooth(.27f, .75f, grain) * (.23f + .77f * ripples);
        auto sheet = [&](float z, float dust, Color cold, Color hot) {
            //Light travels from the star to the dust, then toward the viewer.
            const float delay = std::sqrt(r2 + z * z) - z;
            const float energy = dust * illumination(delay, front) * smooth(.14f, .22f, p);
            if (energy > .025f)
                c = light(c, mix(cold, hot, smooth(.23f, .88f, energy)), energy * 1.23f);
        };
        sheet(.84f + .59f * (warp - .5f), copper, {202, 109, 66}, {255, 212, 148});
        sheet(.06f + .4f * (grain - .5f), pleats, {131, 85, 193}, {236, 163, 230});
        sheet(-.39f + .19f * (warp - .5f), shell * (.52f + .60f * grain), {66, 163, 192}, {179, 244, 232});
        return c;
    });
    s.stars(9331, 0, .83f);
    s.glow(source, {.20f + 1.04f * flash, .15f + .82f * flash}, {98, 165, 255}, .18f + flash);
    s.star(source, .056f + .31f * flash, {255, 240, 214}, .55f + .45f * flash);
    if (flash > .01f) {
        s.line(source - V{.27f, .31f} * flash, source + V{.27f, .31f} * flash, {199, 224, 255}, flash * .66f,
               '/');
        s.line(source - V{-.18f, .28f} * flash, source + V{-.18f, .28f} * flash, {221, 229, 255},
               flash * .52f, '\\');
    }
    const float knots = smooth(.27f, .70f, p);
    for (unsigned i = 0; i < 125; ++i) {
        const unsigned k = 3920 + 11 * i;
        const float a = random(k) * tau, r = 1 + .13f * (random(k + 1) - .5f);
        const V v{.05f + 1.41f * r * std::cos(a), .01f + .85f * r * std::sin(a)};
        const float delay = std::sqrt(dot(v - source, v - source) + .16f) + .40f;
        const float intensity = illumination(delay, front) * knots * (.25f + .45f * random(k + 2));
        s.point(v, {196, 240, 239}, intensity * (.96f + .04f * std::sin(t + i)), '.');
    }
}
}
