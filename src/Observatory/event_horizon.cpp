#include "scenes.hpp"

namespace orbit::observatory {

void eventHorizon(Stage& s) {
    const float t = s.time, p = s.progress, pull = smooth(.08f, .77f, p), disk = smooth(.10f, .60f, p);
    const V hole{.48f - .42f * pull, .02f + .07f * pull};
    const float radius = .095f + .285f * pull, tilt = .33f - .19f * smooth(.4f, .94f, p);
    const Rotation axis(.16f - .09f * p);
    s.field([&](V v) {
        const V d = v - hole;
        const float bend = .24f * radius * radius / (dot(d, d) + .012f);
        return deepSpace(v + d * bend, .012f * t, {66, 58, 117});
    });
    for (int i = 0; i < std::clamp(s.size.w * s.size.h / 18, 40, 1600); ++i) {
        const unsigned k = 391 + 11 * i;
        V v{(2 * fract(random(k) + .025f * p) - 1) * s.halfX, (2 * random(k + 1) - 1) * s.halfY};
        const V d = v - hole;
        const float r = std::max(.008f, length(d));
        v = hole + d * ((r + std::sqrt(r * r + 3.8f * radius * radius)) / (2 * r));
        const float hot = random(k + 2);
        s.point(v, mix({135, 184, 253}, {255, 216, 172}, hot), .35f + .60f * hot, hot > .94f ? '*' : '.');
        if (r < 1.7f * radius)
            s.line(v, v + V{-d.y, d.x} * (.16f * radius / r), {171, 207, 255}, .48f);
    }

    const V star = hole + axis({-1.46f + 1.02f * pull, .28f - .18f * pull});
    const float stripped = smooth(.25f, .77f, p), core = .17f * (1 - .98f * stripped);
    const float stream = window(.17f, .44f, .79f, .94f, p);
    if (stream > .005f) {
        for (int lane = 0; lane < 9; ++lane) {
            V prev = star;
            const float a = float(lane) / 8;
            for (int i = 1; i <= 96; ++i) {
                const float u = float(i) / 96, wind = 3.05f + u * (2.1f + 5.6f * stripped);
                const float r = radius * (1.28f + 1.14f * (1 - u));
                V bound = hole + axis({r * std::cos(wind), tilt * r * std::sin(wind)});
                V at = between(star, bound, smooth(0, .6f, u));
                at.y +=
                    (.19f * std::sin(pi * std::min(1.f, u / .65f)) + (a - .5f) * .065f * std::sin(pi * u)) *
                    (1 - u);
                const float bead = .58f + .42f * std::sin(31 * u - 1.5f * t + 3 * a);
                s.line(prev, at, mix({153, 222, 255}, {255, 158, 69}, u), stream * (.23f + .42f * bead));
                prev = at;
            }
        }
    }

    s.region(hole, {radius * 4.6f, radius * 2.0f}, [&](V d, Cell c) {
        const V v = axis.undo(d) * (1 / radius);
        const float r = length(v), diskR = std::hypot(v.x, v.y / tilt);
        auto ribbon = [&](Cell base) {
            if (diskR < 1.12f || diskR > 4.35f || disk == 0)
                return base;
            const float a = std::atan2(v.y / tilt, v.x);
            const float grain = cloud(diskR * 7, .8f * std::sin(a) + t * .12f);
            const float striation =
                .5f + .5f * std::sin(51 * diskR + 3.3f * grain + 2 * std::sin(a - .5f * t));
            const float flow =
                window(1.12f, 1.36f, 2.22f, 4.35f, diskR) * (.45f + .35f * striation + .20f * grain);
            const float temperature = sat(flow * (.98f - .21f * v.x / diskR));
            Color fire = mix({213, 60, 26}, {255, 185, 80}, temperature);
            fire = mix(fire, {255, 245, 201}, smooth(.54f, .97f, temperature));
            return light(base, fire, disk * temperature * 1.5f);
        };
        if (v.y >= 0)
            c = ribbon(c);
        const float u = v.x / 1.52f;
        if (std::abs(u) < 1) {
            const float arch = std::sqrt(1 - u * u), width = .09f + .19f * arch;
            const float arc = peak(v.y - 1.22f * arch, width) + .36f * peak(v.y + .99f * arch, .14f);
            const float threads = .72f + .28f * std::sin(78 * v.y + 12 * arch + .65f * t);
            c = light(c, mix({251, 126, 58}, {255, 226, 158}, arch), disk * arc * threads);
        }
        if (r < 1)
            c = skyColor({2, 3, 8});
        c = light(c, {255, 200, 119}, disk * .78f * peak(r - 1.025f, .085f));
        if (v.y < 0)
            c = ribbon(c);
        return c;
    });
    if (core > .006f) {
        const float rx = core * (1 + .92f * stripped);
        s.glow(star, {rx * 2.15f, core * 2.15f}, {65, 154, 255}, .78f * (1 - stripped));
        s.region(star, {rx, core}, [&](V d, Cell c) {
            const float r2 = sq(d.x / rx) + sq(d.y / core);
            if (r2 > 1)
                return c;
            const float n = cloud(d.x * 48 + t * .35f, d.y * 43);
            return material(mix({83, 181, 255}, {237, 253, 255}, .70f * std::sqrt(1 - r2) + .42f * n),
                            .61f + .37f * n, .67f);
        });
    }
}
}
