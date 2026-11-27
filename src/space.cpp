#include "space.hpp"

#include <array>
#include <numbers>

namespace orbit {
namespace {

constexpr float tau = 2.f * std::numbers::pi_v<float>;
enum class Body { mercury, venus, earth, mars, jupiter, saturn, uranus, neptune, moon };
enum class Shot { menu, opening };
constexpr float dustStart = 5.45f;

std::uint32_t hash(std::uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}
float unit(std::uint32_t n) {
    return float(hash(n) >> 8) * (1.f / 16777216.f);
}
float noise(float x, float y) {
    const float a = std::floor(x), b = std::floor(y);
    const auto seed = static_cast<std::uint32_t>(int(a)) * 4813u + static_cast<std::uint32_t>(int(b)) * 7919u;
    const float u = smooth(0, 1, x - a), v = smooth(0, 1, y - b);
    return std::lerp(std::lerp(unit(seed), unit(seed + 4813), u),
                     std::lerp(unit(seed + 7919), unit(seed + 12732), u), v);
}
float terrain(float x, float y) {
    return .56f * noise(x, y) + .29f * noise(x * 2.1f + 7, y * 2.1f) + .15f * noise(x * 5 - 3, y * 5);
}
float wrap(float x, float m) {
    return x - m * std::floor(x / m);
}

Color wash(Color color, float intensity) {
    const Color c = gain(color, intensity);
    return {std::uint8_t(c.r & 0xfc), std::uint8_t(c.g & 0xfc), std::uint8_t(c.b & 0xfc)};
}

void paintNebula(Canvas& f, Size size) {
    f.clear(size);
    const auto [w, h] = size;
    for (int x = 0; x < w; ++x) {
        const float u = (x + .5f) / w;
        const float spine = .20f + .50f * u + .095f * std::sin(5.6f * u + .4f);
        for (int y = 0; y < h; ++y) {
            const float v = (y + .5f) / h;
            const float folds = terrain(5 * u + 8, 4 * v - 3);
            const float offset = v - spine + .34f * (folds - .5f);
            const float veil = 1 - smooth(.025f, .32f, std::abs(offset));
            const float rifts = terrain(12 * u + folds, 15 * offset + 4);
            const float lane = 1 - smooth(.012f, .058f, std::abs(offset + .11f * (rifts - .45f)));
            const float cloud = veil * (.36f + .64f * rifts) * (1 - .62f * lane);
            const float hue =
                smooth(.18f, .84f, .41f + .37f * std::sin(5 * u - 3 * v) + .70f * (folds - .5f));
            Color gas = mix({65, 191, 222}, {173, 100, 237}, hue);
            gas = gain(mix(gas, {250, 142, 176}, smooth(.54f, .80f, rifts) * hue), .90f);
            const Color night = mix({7, 12, 28}, {23, 34, 69}, folds);
            const Color paper = wash(mix(night, gas, cloud * .69f), 1.f);
            const float grain = unit(std::uint32_t(x) * 3889u + std::uint32_t(y) * 8101u);
            const bool filament = grain < cloud * cloud * .58f;
            f.put(x, y,
                  {filament ? (rifts > .63f ? U':' : U'.') : U' ',
                   filament ? gain(gas, .46f + .48f * cloud) : Color{}, paper});
        }
    }
}

void sky(Canvas& f, float travel, float fade, Shot shot = Shot::menu) {
    const auto [w, h] = f.size();
    const bool opening = shot == Shot::opening;
    const int count = std::clamp(w * h / (opening ? 15 : 20), 18, 3200);
    for (int i = 0; i < count; ++i) {
        const auto seed = static_cast<unsigned>(i) * 13;
        const float z = .18f + .82f * unit(seed + 1);
        const float x = wrap(unit(seed + 2) * w - travel * (.12f + z * z), float(w));
        const float y = wrap(unit(seed + 3) * h + travel * z * .037f, float(h));
        if (opening) {
            const float heat = unit(seed + 4);
            const Color star = heat < .6f ? mix({108, 182, 255}, {224, 246, 255}, heat / .6f)
                                          : mix({255, 233, 196}, {255, 160, 111}, (heat - .6f) / .4f);
            const float shine = (.53f + .47f * z) * (.94f + .06f * std::sin(travel * .14f + i)) * fade;
            if (shine < .035f)
                continue;
            if (z > .99f && w >= 80) {
                f.put(int(x) - 1, int(y), '-', gain(star, shine * .43f));
                f.put(int(x) + 1, int(y), '-', gain(star, shine * .43f));
            }
            f.put(int(x), int(y), z > .96f ? '+' : z > .86f ? '*' : '.', gain(star, shine));
            continue;
        }
        const float haze = std::abs(y / h - .48f - .23f * std::sin(x / w * 3.4f + .4f));
        const Color c = mix({104, 151, 206}, {255, 204, 164}, unit(seed + 4));
        const float light = (.34f + .56f * z) * (.90f + .1f * std::sin(travel * .17f + i)) * fade;
        f.put(int(x), int(y),
              z > .981f  ? '+'
              : z > .91f ? '*'
                         : '.',
              gain(c, light * (haze < .12f ? .89f : .58f)));
    }
}

struct Crater {
    float x, y, z, r;
};
const auto craters = [] {
    std::array<Crater, 62> list{};
    for (unsigned i = 0; i < list.size(); ++i) {
        const float a = unit(i * 5 + 3) * tau, y = unit(i * 5 + 4) * 2 - 1, v = std::sqrt(1 - y * y);
        list[i] = {std::sin(a) * v, y, std::cos(a) * v, .055f + .17f * std::pow(unit(i * 5 + 5), 2.f)};
    }
    return list;
}();

float craterRelief(float x, float y, float z) {
    float relief = 0;
    for (const auto& c : craters) {
        const float dx = x - c.x, dy = y - c.y, dz = z - c.z, d2 = dx * dx + dy * dy + dz * dz;
        if (d2 >= c.r * c.r)
            continue;
        const float r = std::sqrt(d2) / c.r;
        relief += .31f * (1 - smooth(.05f, .24f, std::abs(r - .79f))) - .3f * (1 - smooth(.46f, .77f, r));
        relief -= .13f * dx / c.r * (1 - r);
    }
    return relief;
}

float oval(float lon, float lat, float x, float y, float w, float h) {
    const float u = std::remainder(lon - x, tau) / w, v = (lat - y) / h;
    return 1 - u * u - v * v;
}
Color surface(Body b, float lon, float lat, float x, float y, float z) {
    const float n = terrain(x * 6.4f + z * 3.1f + 12, y * 6.4f - z * 2.7f + 15);
    const float swirls = std::sin(lat * 36 + 3 * n + .8f * std::sin(4 * lon + 8 * lat));
    switch (b) {
    case Body::mercury:
    case Body::moon: {
        const float maria = smooth(.48f, .72f, terrain(x * 2 + 4, z * 2 - y * 1.8f + 3));
        const float rock = .31f + .73f * n - .41f * maria + craterRelief(x, y, z);
        return b == Body::moon ? mix({68, 79, 99}, {241, 236, 223}, rock)
                               : mix({98, 114, 142}, {239, 236, 220}, rock);
    }
    case Body::venus:
        return mix({190, 98, 28}, {255, 218, 131},
                   .42f + .32f * std::sin(lat * 16 + 5 * n + 2 * std::sin(lon * 2)) + .36f * n);
    case Body::earth: {
        const float land =
            std::max({oval(lon, lat, .29f, .08f, .40f, .70f), oval(lon, lat, .97f, .78f, 1.18f, .39f),
                      oval(lon, lat, 1.36f, .35f, .21f, .30f), oval(lon, lat, -1.78f, .80f, .65f, .39f),
                      oval(lon, lat, -1.08f, -.25f, .32f, .63f), oval(lon, lat, 2.34f, -.43f, .35f, .24f)});
        Color c = land + (n - .5f) * 1.7f > 0
                      ? mix({62, 138, 93}, {211, 183, 117}, n + .3f * std::cos(lat * 7))
                      : mix({22, 74, 155}, {57, 160, 212}, n);
        c = mix(c, {237, 247, 251}, smooth(.64f, .79f, n + .1f * swirls));
        return mix(c, {223, 244, 248}, smooth(1.12f, 1.39f, std::abs(lat) + .14f * n));
    }
    case Body::mars: {
        auto c = mix({121, 62, 50}, {248, 151, 93}, smooth(.24f, .75f, n));
        const float canyon = std::abs(lat + .18f + .12f * std::sin(lon * 3) + .1f * n);
        c = gain(c, 1 - .39f * (1 - smooth(.025f, .095f, canyon)) * smooth(-.9f, -.25f, std::cos(lon)));
        return mix(c, {243, 225, 201}, smooth(1.14f, 1.47f, std::abs(lat) + .1f * n));
    }
    case Body::jupiter: {
        const float belts = .47f + .22f * std::sin(lat * 19 + 1.8f * n) + .19f * swirls + .12f * n;
        auto c = mix({143, 84, 63}, {249, 226, 181}, belts);
        const float spot = oval(lon, lat, .38f, -.32f, .38f, .145f);
        return mix(c, mix({195, 109, 76}, {248, 172, 117}, .5f + .5f * std::sin(spot * 13)),
                   smooth(-.14f, .15f, spot));
    }
    case Body::saturn:
        return mix({174, 141, 100}, {247, 225, 174}, .55f + .17f * swirls + .28f * n);
    case Body::uranus:
        return mix({91, 188, 189}, {191, 242, 228}, .47f + .12f * swirls + .30f * n);
    case Body::neptune: {
        auto c = mix({36, 75, 164}, {94, 163, 249}, .4f + .22f * swirls + .38f * n);
        return mix(c, {41, 65, 137}, smooth(-.25f, .25f, oval(lon, lat, .29f, -.25f, .34f, .14f)));
    }
    }
    return {};
}

struct Light {
    float x, y, z;
};
constexpr Light moonlight{-.63f, .32f, .70f};

struct Lighting {
    Light sun;
    float exposure;
    Shot shot = Shot::menu;
};
constexpr Lighting backlight{{-.934f, .168f, -.315f}, 1.12f, Shot::opening};

Color atmosphere(Body b) {
    switch (b) {
    case Body::venus:
        return {255, 187, 86};
    case Body::mars:
        return {255, 166, 124};
    case Body::earth:
    case Body::uranus:
    case Body::neptune:
        return {134, 202, 255};
    case Body::saturn:
    case Body::jupiter:
        return {244, 215, 167};
    default:
        return {199, 213, 233};
    }
}

Color nightTint(Body b) {
    switch (b) {
    case Body::venus:
    case Body::jupiter:
        return {184, 103, 127};
    case Body::mars:
        return {170, 79, 122};
    case Body::earth:
    case Body::uranus:
        return {58, 127, 200};
    default:
        return {110, 119, 191};
    }
}

Cell sunlitSurface(Color rock, Color rim, Color bounce, float incidence, float haze, float y, float z,
                   float exposure) {
    const float day = std::sqrt(smooth(-.12f, .85f, incidence));
    const float albedo = .29f * rock.r + .55f * rock.g + .16f * rock.b;
    const Color sun = rgb(albedo + (rock.r - albedo) * 1.19f, albedo + (rock.g - albedo) * 1.19f,
                          albedo + (rock.b - albedo) * 1.19f);
    const Color dark = gain(mix(rock, bounce, .43f), .30f + .31f * z + .09f * y);
    Color color = mix(dark, gain(sun, exposure), day);
    const float highlight = smooth(.56f, .98f, day) * (.08f + .22f * albedo / 255);
    color = mix(color, mix(rim, {255, 247, 225}, .42f), highlight);
    color = mix(color, rim, .86f * haze);
    const float tone = (.30f + .65f * albedo / 255) * (.27f + .96f * day) + .09f * z + .24f * haze;
    return {static_cast<char32_t>(density(tone)), color, wash(color, .28f + .32f * day + .10f * haze)};
}

bool ring(Canvas& f, int col, int row, float x, float y, float z, Lighting light) {
    const float u = .95f * x + .312f * y, v = (-.312f * x + .95f * y) / .29f;
    const float r2 = u * u + v * v, depth = -.957f * v;
    if (r2 < 1.42f || r2 > 4.24f || (z > 0 && depth < z))
        return false;
    const float r = std::sqrt(r2), towardSun = x * light.sun.x + y * light.sun.y + depth * light.sun.z;
    const float shadow = towardSun < 0 ? .25f + .75f * smooth(.90f, 1.07f, r2 - towardSun * towardSun) : 1.f;
    const float gap = .18f + .82f * smooth(.012f, .046f, std::abs(r - 1.76f));
    const float band = (.71f + .16f * std::sin(r * 84) + .12f * std::sin(r * 35)) * gap * shadow;
    const Color ink = gain(mix({114, 111, 122}, {250, 217, 160}, band), light.exposure);
    f.put(col, row,
          {static_cast<char32_t>(density(.11f + .83f * band)), ink,
           light.shot == Shot::opening ? wash(ink, .16f + .27f * band) : Color{}});
    return true;
}

void dustGrain(Canvas& f, int col, int row, float x, float radius, float aspect, Cell sample, float elapsed) {
    const auto seed = std::uint32_t(col) * 3877u + std::uint32_t(row) * 733u;
    const float age = elapsed - (.21f * (1 - x) + .16f * unit(seed));
    if (age <= 0) {
        f.put(col, row, sample);
        return;
    }
    const float life = .38f + .55f * unit(seed + 1);
    if (age >= life || sample.glyph == ' ')
        return;
    const float dx = age * (.21f + .76f * unit(seed + 2) + .55f * age);
    const float dy = age * (unit(seed + 3) - .63f) + .08f * std::sin(age * 5 + unit(seed + 4) * tau) * age;
    f.put(col + int(dx * radius), row + int(dy * radius / aspect), age < .13f ? ':' : '.',
          gain(sample.color, 1 - smooth(.03f, life, age)));
}

struct Sphere {
    Body body;
    float cx, cy, radius, spin;
};

void sphere(Canvas& f, Sphere s, float aspect, Lighting light, float dust = 0) {
    const auto [w, h] = f.size();
    const bool opening = light.shot == Shot::opening;
    const Light sun = light.sun;
    const bool ringed = s.body == Body::saturn;
    const float outer = ringed ? 2.07f : opening ? 1.08f : 1.045f;
    const int left = std::max(0, int(std::floor(s.cx - s.radius * outer)));
    const int right = std::min(w - 1, int(std::ceil(s.cx + s.radius * outer)));
    const int top = std::max(0, int(std::floor(s.cy - s.radius * outer / aspect)));
    const int bottom = std::min(h - 1, int(std::ceil(s.cy + s.radius * outer / aspect)));
    const float cs = std::cos(s.spin), sn = std::sin(s.spin);
    const Color rim = atmosphere(s.body), bounce = nightTint(s.body);
    for (int row = top; row <= bottom; ++row) {
        const float y = (s.cy - row) * aspect / s.radius;
        for (int col = left; col <= right; ++col) {
            const float x = (col - s.cx) / s.radius, r2 = x * x + y * y;
            const float z = std::sqrt(std::max(0.f, 1 - r2));
            if (ringed && ring(f, col, row, x, y, z, light))
                continue;
            const float limb = std::max(0.f, sun.x * x + sun.y * y);
            if (r2 > 1) {
                if (opening) {
                    const float glow = limb * (1 - smooth(1, 1.16f, r2)) * (1 - smooth(0, .28f, dust));
                    if (glow > .07f) {
                        const Color behind = f.cells()[row * w + col].background;
                        f.put(col, row,
                              {static_cast<char32_t>(density(.12f + .54f * glow)),
                               gain(rim, .56f + .50f * glow), mix(behind, rim, .48f * glow * glow)});
                    }
                } else {
                    const float glow = limb * (1 - smooth(1, 1.09f, r2));
                    if (glow > .12f)
                        f.put(col, row, density(.10f + .40f * glow), gain(rim, glow * light.exposure * .75f));
                }
                continue;
            }
            const float incidence = sun.x * x + sun.y * y + sun.z * z;
            const float direct = std::max(0.f, incidence);
            const float haze = limb * (1 - smooth(.02f, .42f, z));
            if (!opening && direct + haze < .025f) {
                f.put(col, row, Cell{});
                continue;
            }
            const float sx = x * cs + z * sn, sz = z * cs - x * sn;
            const Color rock = surface(s.body, std::atan2(sx, sz), std::asin(y), sx, y, sz);
            const bool ringShadow = ringed && std::abs(y - .328f * x + .30f * z) < .07f && y < .17f;
            Cell sample;
            if (opening) {
                sample = sunlitSurface(rock, rim, bounce, ringShadow ? incidence * .35f : incidence, haze, y,
                                       z, light.exposure);
            } else {
                const float shade = (.09f + .96f * std::sqrt(direct)) * (ringShadow ? .60f : 1.f);
                const float value = (.33f * rock.r + .52f * rock.g + .15f * rock.b) / 255;
                sample = {static_cast<char32_t>(density((.20f + .77f * value) * shade + .27f * haze)),
                          gain(mix(gain(rock, shade), rim, .75f * haze), light.exposure)};
            }
            if (dust > 0)
                dustGrain(f, col, row, x, s.radius, aspect, sample, dust);
            else
                f.put(col, row, sample);
        }
    }
}

void flare(Canvas& f, float horizon, float aspect, float strength) {
    const auto [w, h] = f.size();
    const float spread = std::max(1.f, h * .052f);
    for (int y = std::max(0, int(horizon - 2 * spread)); y <= std::min(h - 1, int(horizon + 2 * spread));
         ++y) {
        const float dy = std::abs(y - horizon);
        const float core = .60f * std::exp(-dy * aspect * 1.8f),
                    bloom = .46f * std::exp(-dy * dy / (spread * spread));
        for (int x = 0; x < w * .43f; ++x) {
            const float u = x / float(w);
            const float light = strength * (1 - smooth(0, .43f, u)) * (bloom * std::exp(-14 * u) + core);
            if (light > .075f) {
                const Color behind = f.cells()[y * w + x].background;
                f.put(x, y,
                      {dy < .55f ? U'-' : U'.', gain({131, 205, 255}, std::sqrt(light)),
                       mix(behind, {83, 161, 244}, light * .50f)});
            }
        }
    }
}

struct Layer {
    Body body;
    float edge, radius;
};
constexpr std::array inner{Layer{Body::mercury, .135f, .17f}, Layer{Body::venus, .244f, .30f},
                           Layer{Body::earth, .426f, .38f}, Layer{Body::mars, .669f, .515f}};
constexpr std::array outer{Layer{Body::neptune, .112f, .17f}, Layer{Body::uranus, .243f, .24f},
                           Layer{Body::saturn, .458f, .215f}, Layer{Body::jupiter, .727f, .49f}};

void alignment(Canvas& f, const std::array<Layer, 4>& group, float offset, float drift, float aspect,
               float t) {
    const auto [w, h] = f.size();
    const float scale = std::min(w / 1.78f, h * aspect);
    for (const auto& layer : group) {
        const float depth = .77f + layer.radius, r = scale * layer.radius * (1 + .017f * t);
        const float cx = (layer.edge + (offset - drift) * depth) * w + r;
        if (cx + 2.1f * r < 0 || cx - 2.1f * r >= w)
            continue;
        sphere(f, {layer.body, cx, (h - 1) * (.50f + .012f * depth), r, .58f + .11f * t}, aspect, backlight);
    }
}

}

void IntroScene::draw(Canvas& f, Size size, float t, float aspect) {
    const auto [w, h] = size;
    if (w < 1 || h < 1 || t >= introDuration) {
        f.clear(size);
        return;
    }
    if (nebula_.size() != size)
        paintNebula(nebula_, size);
    f = nebula_;
    const float pan = smooth(1.50f, 2.85f, t), approach = smooth(3.60f, 5.06f, t);
    const float fade = 1 - smooth(dustStart, introDuration, t);
    if (fade < 1)
        f.fade(fade);
    sky(f, w * (.016f * t + .20f * pan + .18f * approach), fade, Shot::opening);
    if (approach < 1) {
        flare(f, (h - 1) * .50f, aspect, 1 - approach);
        if (pan < 1)
            alignment(f, inner, -1.56f * pan, .011f * t, aspect, t);
        if (pan > 0)
            alignment(f, outer, 1.48f * (1 - pan) - 1.53f * approach, .009f * t, aspect, t);
    }
    if (approach > 0) {
        const float radius = std::min(w * .32f, h * aspect * .375f) * (.34f + .66f * approach);
        const float cx = (w - 1) * (.5f + .79f * (1 - approach));
        const float cy = (h - 1) * (.5f + .06f * (1 - approach));
        sphere(f, {Body::moon, cx, cy, radius, .30f + .31f * approach}, aspect,
               {moonlight, 1.08f, Shot::opening}, std::max(0.f, t - dustStart));
    }
}

void drawMenuBackground(Canvas& f, float t, float aspect) {
    const auto [w, h] = f.size();
    if (w < 1 || h < 1)
        return;
    sky(f, t * .95f, .62f);
    const float r = std::min(w * .15f, h * aspect * .28f);
    const float cx = w * .785f + .12f * r * std::sin(t * .09f);
    const float cy = (h - 1) * .48f + .10f * r * std::sin(t * .12f) / aspect;
    const float phase = .48f + t * .16f;
    Sphere moon{Body::moon, cx + 2.32f * r * std::cos(phase),
                cy + r * (.48f * std::sin(phase) - .72f * std::cos(phase)) / aspect,
                std::max(1.2f, r * .115f), .6f + t * .022f};
    if (std::sin(phase) < 0)
        sphere(f, moon, aspect, {moonlight, .77f});
    sphere(f, {Body::saturn, cx, cy, r, .30f + t * .043f}, aspect, {{-.88f, .20f, .43f}, .76f});
    if (std::sin(phase) >= 0)
        sphere(f, moon, aspect, {moonlight, .77f});
}

}
