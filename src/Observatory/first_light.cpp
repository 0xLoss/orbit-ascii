#include "scenes.hpp"

namespace orbit::observatory {

void firstLight(Stage& s) {
    const float p = s.progress, t = s.time, dawn = smooth(.08f, .89f, p);
    const float horizon = .06f + .012f * std::sin(t * .45f);
    const V sun{-.54f + .29f * p, horizon - .19f + .63f * dawn};
    const float swell = window(.62f, .80f, .84f, .98f, p);
    const Color sunlight = mix({223, 111, 73}, {255, 224, 146}, dawn);
    s.field([&](V v) {
        const float y = v.y - horizon, x = v.x;
        const float cloudlet = cloud(x * 2.3f + t * .024f, v.y * 7.8f);
        Cell cell;
        if (y >= 0) {
            const Color zenith = mix({12, 18, 50}, {59, 127, 186}, dawn);
            const Color low = mix({88, 63, 103}, {255, 172, 113}, dawn);
            Color sky = mix(low, zenith, smooth(0, 1.02f, y));
            const float r = length(v - sun);
            sky = mix(sky, sunlight, (.23f + .55f * dawn) * std::exp(-3.7f * r));
            cell = skyColor(sky);
            if (r < .145f)
                cell = material(mix({255, 180, 89}, {255, 249, 191}, 1 - r / .145f), .72f, .90f);
            const float bank =
                smooth(.38f, .78f, cloudlet) * (.78f * peak(y - .22f - .055f * std::sin(x * 2), .21f) +
                                                .52f * peak(y - .66f + .09f * x, .15f));
            if (bank > .09f) {
                const Color vapor = mix({65, 52, 101}, {232, 141, 119}, dawn * (.40f + .60f * cloudlet));
                cell.background = mix(cell.background, vapor, .79f * bank);
                if (bank > .32f) {
                    cell.glyph = '~';
                    cell.color = mix(vapor, sunlight, .29f * bank);
                }
            }
        } else {
            const float depth = -y, perspective = 1 / (depth + .15f);
            const float worldX = x * perspective, worldZ = 2.35f * perspective;
            const float n = cloud(worldX * 1.35f + .12f * t, worldZ * .80f);
            const float wave = std::sin(worldZ * 2.6f - t * 1.12f + 7.4f * n + .72f * worldX) +
                               .51f * std::sin(worldZ * 4.7f + .74f * t - 2.4f * worldX);
            const float tips = smooth(.38f, 1.12f, wave);
            const float path =
                std::exp(-sq((x - sun.x - .27f * depth * (n - .5f)) / (.12f + .56f * std::sqrt(depth))));
            const float glint = (.14f + .86f * tips) * path * (.23f + .77f * smooth(.02f, .55f, p));
            Color water = mix({18, 38, 78}, {39, 148, 154}, dawn * (.32f + .62f * n));
            water = mix(water, {175, 118, 136}, dawn * (.18f + .24f * tips) * (.48f + .52f * path));
            water = mix(water, {124, 119, 160}, .38f * std::exp(-4 * depth));
            cell =
                material(mix(water, sunlight, glint), .14f + .33f * tips + .49f * glint, .52f + .26f * glint,
                         glint > .68f  ? '='
                         : tips > .69f ? '~'
                                       : 0);
            if (glint > .30f)
                cell = light(cell, {255, 231, 158}, glint * .64f, '-');
        }
        const float crest = -1.45f +
                            swell * (1.06f + 1.13f * std::exp(-sq((x + .36f - .52f * (p - .80f)) / .85f))) +
                            .028f * std::sin(7 * x - .91f * t);
        if (swell > .04f && v.y < crest) {
            const float below = crest - v.y;
            const float veins = cloud(4.7f * x + 3 * below - .11f * t, below * 6 + .08f * t);
            const float caustic = peak(fract(3.1f * x + 3 * below + 2.8f * veins) - .5f, .16f);
            const float transmission = std::exp(-2.8f * below) * (.57f + .28f * veins + .18f * caustic);
            Color glass = mix({13, 59, 84}, {50, 234, 164}, transmission);
            const float curl =
                peak(below - .055f * std::sin(9 * x + 4 * veins), .115f) * (.45f + .55f * veins);
            glass = mix(glass, {214, 254, 211}, curl);
            cell = material(glass, .14f + .55f * veins + .32f * curl, .58f, curl > .71f ? '~' : 0);
        }
        return cell;
    });
    if (p < .34f)
        s.stars(719, .04f * p, .65f * (1 - smooth(0, .34f, p)), horizon + .27f);
}
}
