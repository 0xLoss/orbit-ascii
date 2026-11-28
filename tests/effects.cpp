#include "renderer.hpp"

#include <stdexcept>

using namespace orbit;

namespace {
void check(bool ok, const char* error) {
    if (!ok)
        throw std::runtime_error(error);
}

void glyphMatch() {
    Picture p{{10, 7}, std::vector<Color>(70)};
    for (int y = 0; y < 7; ++y) {
        const int slope = int(std::lround(4.f * y / 6));
        p.pixels[y * 10 + slope] = {250, 240, 210};
        p.pixels[y * 10 + 9 - slope] = {250, 240, 210};
    }
    VideoRenderer renderer;
    Canvas f;
    f.clear({2, 1});
    RenderStyle style;
    renderer.draw(f, p, 1.4f, style, 0);
    check(f.cells()[0].glyph == '\\' && f.cells()[1].glyph == '/',
          "Equal-brightness strokes lost their different slopes");
    style.effects.glyphMatch = false;
    renderer.draw(f, p, 1.4f, style, 0);
    check(f.cells()[0].glyph == f.cells()[1].glyph, "Density-only toggle still matched shape");
    style.effects.glyphMatch = true;
    for (auto& c : p.pixels)
        c = c.r ? Color{} : Color{250, 240, 210};
    renderer.draw(f, p, 1.4f, style, 1);
    check(f.cells()[0].glyph == '\\' && f.cells()[1].glyph == '/', "Dark-on-light slopes changed direction");
}

void afterimage() {
    const Size size{20, 10};
    Picture p{size, std::vector<Color>(200)};
    Canvas f;
    f.clear(size);
    VideoRenderer renderer;
    RenderStyle style;
    style.effects.afterimage = true;
    constexpr Color red{250, 66, 32}, blue{40, 120, 200};
    p.pixels[43] = red;
    p.pixels[88] = blue;
    renderer.draw(f, p, 1, style, 0);
    const auto fixed = f.cells()[88];
    std::swap(p.pixels[43], p.pixels[44]);
    renderer.draw(f, p, 1, style, 1);
    const auto trace = f.cells()[43];
    check(trace.glyph != ' ' && trace.color.r > trace.color.b * 2, "Vacated location has no colored trail");
    check(f.cells()[88] == fixed, "Still object picked up motion");
    renderer.draw(f, p, 1, style, 1);
    check(f.cells()[43] == trace, "A paused repaint aged the trail");
    style.effects.freezeOrbit = false;
    renderer.draw(f, p, 1, style, 1);
    check(f.cells()[43] == trace, "Toggling the camera cleared independent trails");
    renderer.draw(f, p, 1, style, 4);
    check(f.cells()[43].color.r < trace.color.r, "Skipped video frames did not age the trail");
    for (int i = 5; i < 19; ++i)
        renderer.draw(f, p, 1, style, i);
    check(f.cells()[43].glyph == ' ', "Trail never decayed");
    p.pixels[88] = {};
    renderer.draw(f, p, 1, style, 19);
    check(f.cells()[88].glyph == ' ', "A light switching off left a motion trail");
    std::swap(p.pixels[44], p.pixels[45]);
    renderer.draw(f, p, 1, style, 20);
    style.effects.afterimage = false;
    renderer.draw(f, p, 1, style, 20);
    check(f.cells()[44].glyph == ' ', "Disabling trails left stale ink");
    style.effects.afterimage = true;
    renderer.draw(f, p, 1, style, 21);
    std::swap(p.pixels[45], p.pixels[46]);
    renderer.draw(f, p, 1, style, 22);
    std::fill(p.pixels.begin(), p.pixels.end(), blue);
    renderer.draw(f, p, 1, style, 23);
    for (const auto c : f.cells())
        check(c == f.cells()[0], "Cut to a new scene retained old trails");
}

void freezeOrbit() {
    Picture p{{80, 30}, std::vector<Color>(2400, {30, 40, 60})};
    for (int y = 8; y < 23; ++y)
        for (int x = 31; x < 48; ++x)
            p.pixels[y * 80 + x] = {252, 100, 45};
    for (int y = 2; y < 6; ++y)
        for (int x = 11; x < 18; ++x)
            p.pixels[y * 80 + x] = {32, 66, 85};
    VideoRenderer renderer;
    RenderStyle style;
    Canvas f;
    f.clear(p.size);
    renderer.draw(f, p, 1, style, 0);
    const auto level = f.cells();
    auto center = [&](bool front) {
        int sum = 0, n = 0;
        for (int y = 0; y < 30; ++y)
            for (int x = 0; x < 80; ++x) {
                const auto c = f.cells()[y * 80 + x].color;
                if (front ? c.r > 200 : c.b == 85) {
                    sum += x;
                    ++n;
                }
            }
        check(n > 0, "Orbit lost a layer");
        return float(sum) / n;
    };
    const float fg = center(true), bg = center(false);
    f.clear(p.size);
    renderer.draw(f, p, 1, style, 0, 0, {24, 0});
    check((center(true) - fg) - (center(false) - bg) > 3, "Freeze Orbit moved the scene as one flat layer");
    f.clear(p.size);
    renderer.draw(f, p, 1, style, 0);
    check(f.cells() == level, "Centering changed the frozen frame");
    style.effects.freezeOrbit = false;
    f.clear(p.size);
    renderer.draw(f, p, 1, style, 0, 0, {24, 12});
    check(f.cells() == level, "Orbit toggle did not disable rotation");
    f.clear({51, 24});
    style.effects.freezeOrbit = true;
    renderer.draw(f, p, 2, style, 0, 2, {-12, 9});
    for (int i = 22 * 51; i < 24 * 51; ++i)
        check(f.cells()[i] == Cell{}, "Orbit crossed into player controls");
}
}

void checkEffects() {
    glyphMatch();
    afterimage();
    freezeOrbit();
}
