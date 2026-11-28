#include "observatory.hpp"
#include "scenes.hpp"

#include <array>

namespace orbit::observatory {
namespace {
constexpr std::array<Scene, 10> reels{{
    {U"Event Horizon", U"A blue star unspools into a ring of fire.", 55, 36, {255, 177, 100}, eventHorizon},
    {U"First Light", U"Dawn reaches the wave tops before the sea.", 45, 26, {255, 208, 138}, firstLight},
    {U"Ringside", U"Cross the ice fields in the shadow of Saturn.", 50, 35, {224, 202, 160}, ringside},
    {U"Storm Eye", U"Through a hurricane wall into sudden stillness.", 42, 30, {147, 190, 244}, stormEye},
    {U"Living Abyss",
     U"Plankton trace the passage of a humpback whale.",
     48,
     24,
     {93, 236, 216},
     livingAbyss},
    {U"Red Sprites", U"Crimson filaments climb above a night storm.", 35, 23, {255, 126, 149}, redSprites},
    {U"Fire Under Ice", U"A fissure opens beneath a glacial valley.", 50, 32, {255, 147, 92}, fireUnderIce},
    {U"Light Echo", U"A supernova reveals the dust between the stars.", 55, 38, {203, 156, 248}, lightEcho},
    {U"Aurora Transit",
     U"Northern lights fold over a fractured mirror of ice.",
     40,
     26,
     {137, 249, 194},
     auroraTransit},
    {U"Tidal Waltz", U"Two passing galaxies leave a bridge of stars.", 60, 44, {178, 193, 255}, tidalWaltz},
}};
}

std::span<const Scene> program() {
    return reels;
}

void Projector::draw(const Scene& scene, Canvas& out, Size size, float aspect, float seconds) {
    if (size.w < 1 || size.h < 1) {
        out.clear({});
        return;
    }
    aspect = std::clamp(aspect, 1.f, 3.f);
    const float scale = std::min({1.f, 240.f / size.w, 100.f / size.h});
    const Size grid{std::max(1, int(std::lround(size.w * scale))),
                    std::max(1, int(std::lround(size.h * scale)))};
    auto& target = grid == size ? out : working_;
    target.clear(grid);
    const float cellAspect = aspect * (float(grid.w) / size.w) * (float(size.h) / grid.h);
    Stage stage(target, cellAspect, std::clamp(seconds, 0.f, float(scene.seconds)), float(scene.seconds));
    scene.draw(stage);
    if (grid != size) {
        out.clear(size);
        for (int y = 0; y < size.h; ++y)
            for (int x = 0; x < size.w; ++x)
                out.put(x, y, target.cells()[(y * grid.h / size.h) * grid.w + x * grid.w / size.w]);
    }
}
}
