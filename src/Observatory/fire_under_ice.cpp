#include "scenes.hpp"

namespace orbit::observatory {
namespace {
float summit(float x, float phase) {
    return .16f + .20f * std::abs(std::sin(2.6f * x + phase)) +
           .11f * std::abs(std::sin(6.4f * x + .45f * phase)) + .05f * noise(14 * x, phase);
}
float seam(float depth) {
    return .47f - 1.28f * depth + .14f * std::sin(12 * depth + .4f) + .055f * std::sin(26 * depth);
}
}

void fireUnderIce(Stage& s) {
    const float p = s.progress, t = s.time, ignition = smooth(.04f, .30f, p);
    const float eruption = smooth(.36f, .55f, p) * (1 - .26f * smooth(.81f, 1, p));
    const float melt = smooth(.48f, .86f, p), steam = smooth(.67f, .98f, p);
    const float pan = .16f * p;
    s.field([&](V v) {
        const float x = v.x + pan, y = v.y;
        const float peakY = summit(x, 1.6f), front = summit(x + .3f, 4) * .66f - .075f;
        const float grain = cloud(9 * x, 10 * y + 2);
        Cell c = skyColor(mix({142, 110, 148}, {28, 39, 83}, smooth(.08f, 1.2f, y)));
        if (y < peakY) {
            const float slope = summit(x + .014f, 1.6f) - summit(x - .014f, 1.6f);
            const float snow = smooth(-.19f, .12f, y - peakY + .13f + 11 * slope + .10f * grain);
            c = material(mix({53, 64, 99}, {204, 219, 231}, snow), .22f + .48f * snow, .60f);
        }
        if (y < front) {
            const float ribs = cloud(10 * x - 4 * y, 4 * y);
            c = material(mix({42, 49, 79}, {159, 185, 202}, smooth(.30f, .77f, ribs)), .18f + .45f * ribs,
                         .55f);
        }
        const float depth = sat((-.115f - y) / (s.halfY + .05f));
        if (y < -.115f) {
            const float snow = smooth(.39f, .83f, grain + .10f * std::sin(12 * x + 7 * y));
            c = material(mix({32, 33, 52}, {145, 171, 184}, snow), .16f + .41f * snow, .53f);
            const float d = std::abs(x - seam(depth));
            const float width = .009f + .027f * depth + melt * (.035f + .084f * depth);
            const float alive = smooth(.96f - depth, 1.09f - depth, ignition + .12f);
            const float river = alive * (1 - smooth(width * .54f, width + .5f * s.dx, d));
            const float crust = noise(47 * x + 1.2f * t, 51 * depth - .53f * t);
            const Color lava = mix({235, 64, 21}, {255, 230, 105}, .24f + .74f * crust);
            c = light(c, lava, .30f * alive * std::exp(-d / (width * 2 + .015f)));
            if (river > .1f)
                c = material(gain(lava, .63f + .37f * river), .50f + .47f * crust, .73f);
            const float branchY = -.37f - .13f * std::sin(2.5f * x) - .16f * x;
            if (x > -.14f && x < .88f)
                c = light(c, lava,
                          melt * peak(y - branchY, .021f + .027f * melt) *
                              smooth(x + .90f, x + 1.15f, 2 * melt),
                          '~');
        }
        const float face = .79f + .16f * y + .11f * std::sin(4 * y) + .045f * noise(5 * y, 19);
        const float shelf = .26f + .17f * noise(5 * x, 21) + .09f * std::sin(2.4f * x);
        if (x > face && y < shelf) {
            const float striae = cloud(x * 17 + 3 * y, 6 * y + 3);
            Color glacier = mix({47, 103, 159}, {185, 228, 231}, striae);
            const float fault = peak(fract(x * 4.7f + .36f * std::sin(5 * y) + .36f * grain) - .52f, .035f);
            glacier = gain(glacier, 1 - .62f * fault);
            if (y > shelf - .065f)
                glacier = mix(glacier, {227, 239, 237}, .76f);
            c = material(mix(glacier, {255, 151, 83},
                             melt * .67f * std::exp(-2.8f * (x - face)) * smooth(.17f, .64f, -y)),
                         .33f + .49f * striae, .57f);
        }
        const float vent = -.24f + .073f * std::sin(3 * x);
        if (eruption > 0 && x > -1.57f && x < .65f && y >= vent) {
            const float jets = sat(.49f + .34f * std::sin(14 * x + .8f * std::sin(t * .75f)) +
                                   .25f * std::sin(21 * x - t * .74f + 3 * grain));
            const float spray = cloud(12 * x, 7 * y - t * .99f);
            const float height =
                eruption * (.20f + .61f * jets + .43f * spray) * window(-1.57f, -1.27f, .24f, .65f, x);
            const float rise = (y - vent) / std::max(.006f, height);
            const float heat = (1 - smooth(.48f, 1.06f, rise)) * (.46f + .54f * spray);
            if (heat > .035f) {
                Color fire = mix({235, 62, 19}, {255, 230, 119}, sat(heat * 1.26f));
                c = light(c, fire, eruption * (heat * 1.65f) * (1 - .52f * steam), rise > .56f ? '\'' : '|');
            }
        }
        return c;
    });
    for (unsigned i = 0; i < 150 && eruption > .02f; ++i) {
        const unsigned k = 130 + i * 11;
        const float age = fract(random(k) + t * (.34f + .18f * random(k + 1)));
        const float x = -1.43f + 1.83f * random(k + 2) + (random(k + 3) - .5f) * age * .62f;
        const float y = -.22f + eruption * 4 * age * (1 - age) * (.18f + .85f * random(k + 4));
        s.point({x - pan, y}, mix({254, 220, 110}, {216, 67, 30}, age), eruption * (.40f + .52f * (1 - age)),
                '.');
    }
    if (steam > .01f)
        s.region({0, 0}, {s.halfX, s.halfY}, [&](V v, Cell c) {
            const float rise = v.y + .57f;
            if (rise < -.04f)
                return c;
            const float n = cloud(3.7f * v.x + .13f * t, 4 * rise - .28f * t);
            const float center = .69f - (.27f + 1.26f * steam) * rise + .16f * std::sin(6 * rise - .3f * t);
            const float body = 1 - smooth(.05f, .19f + steam * (.56f + .58f * std::max(0.f, rise)),
                                          std::abs(v.x - center) + .36f * (n - .5f));
            const float drift =
                smooth(.02f, .87f, steam) * peak(rise - .54f + .15f * v.x + .26f * (n - .5f), .91f);
            const float veil = steam * (1 - (1 - body) * (1 - drift)) * smooth(.04f, .66f, n) *
                               (1 - smooth(.33f + steam * .65f, 1.85f, rise));
            if (veil < .05f)
                return c;
            Color vapor = mix({142, 145, 170}, {247, 234, 218}, n);
            if (c.color.r > c.color.b + 70)
                vapor = mix(vapor, {248, 169, 132}, .23f);
            c.background = mix(c.background, gain(vapor, .78f), veil);
            c.color = mix(c.color, vapor, veil);
            if (veil > .44f)
                c.glyph = density(.23f + .58f * n);
            return c;
        });
}
}
