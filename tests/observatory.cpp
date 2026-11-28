#include "Observatory/screening.hpp"
#include "terminal.hpp"

#include <array>
#include <set>
#include <stdexcept>
#include <string>

using namespace orbit;
using namespace orbit::observatory;

namespace {
void require(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}

void navigation() {
    const auto catalog = program();
    Screening show;
    constexpr std::array lengths{55, 45, 50, 42, 48, 35, 50, 55, 40, 60};
    require(catalog.size() == lengths.size(), "Incomplete Observatory program");
    show.input(Key::up);
    require(show.selection() == 9, "First selection did not wrap backwards");
    show.input(Key::right);
    require(show.selection() == 0, "Last selection did not wrap forwards");
    for (std::size_t i = 0; i < catalog.size(); ++i) {
        show.input('0' + int((i + 1) % 10));
        require(show.selection() == i && show.scene().seconds == lengths[i], "Wrong shortcut or runtime");
        const float before = show.seconds();
        show.advance(.2);
        require(!show.playing() && show.seconds() > before, "Preview did not animate");
        show.input(Key::enter);
        require(show.playing() && show.seconds() == 0, "Film started at preview time");
        show.advance(3.25);
        show.input(' ');
        show.advance(11);
        require(show.paused() && show.seconds() == 3.25f, "Paused film advanced");
        show.input(Key::right);
        require(show.paused() && show.seconds() == 8.25f, "Paused seek lost position");
        show.input('r');
        require(!show.paused() && show.seconds() == 0, "Restart left a stale clock");
        show.input(Key::left);
        require(show.seconds() == 0, "Seek passed the start");
        show.advance(lengths[i] - .125);
        require(show.playing(), "Film ended early");
        show.advance(.125);
        require(!show.playing() && show.selection() == i, "Film did not return to its gallery slot");
    }
    show.input(Key::enter);
    show.input(' ');
    require(show.input(Key::escape) == Route::stay && !show.paused(),
            "Escape from a paused film left the gallery");
    require(show.input(Key::escape) == Route::home && show.input(Key::quit) == Route::quit,
            "Exit routing failed");
}

void frames() {
    Projector projector;
    Canvas frame;
    std::set<std::uint64_t> signatures;
    for (const Scene& scene : program()) {
        const Size size{96, 31};
        projector.draw(scene, frame, size, 2.f, scene.previewAt);
        auto poster = frame.cells();
        std::uint64_t hash = 1469598103934665603ull;
        int ink = 0;
        for (auto c : poster) {
            require(c.glyph >= 32 && c.glyph <= 126, "Film includes non-ASCII glyphs");
            ink += c.glyph != ' ';
            hash = (hash ^ c.glyph) * 1099511628211ull;
        }
        require(ink > 50 && signatures.insert(hash).second, "Empty or repeated scene preview");
        std::vector<Cell> previous;
        for (float phase : {.08f, .50f, .94f}) {
            projector.draw(scene, frame, size, 2.f, phase * scene.seconds);
            if (!previous.empty()) {
                int changed = 0;
                for (std::size_t j = 0; j < previous.size(); ++j)
                    changed += previous[j] != frame.cells()[j];
                require(changed > 60, "Unchanged frame between distinct story beats");
            }
            previous = frame.cells();
        }
        projector.draw(scene, frame, {1, 1}, 3.f, 0);
        projector.draw(scene, frame, {47, 17}, 1.4f, scene.previewAt);
        projector.draw(scene, frame, {277, 113}, 2.2f, scene.previewAt);
        require(frame.cells().size() == 277 * 113 && frame.size() == Size{277, 113},
                "Large console was cropped");
        projector.draw(scene, frame, size, 2.f, scene.previewAt);
        require(frame.cells() == poster, "Seek or resize changed the deterministic shot");
    }
    projector.draw(program().front(), frame, {0, 0}, 2.f, 0);
    require(frame.cells().empty(), "Minimized view retained a frame");
}

void storyBeats() {
    Projector projector;
    Canvas frame;
    constexpr Size size{120, 38};
    auto shot = [&](int film, float seconds) { projector.draw(program()[film], frame, size, 2.f, seconds); };
    auto sum = [&](float x0, float y0, float x1, float y1, auto sample) {
        double result = 0;
        int n = 0;
        for (int y = int(y0 * size.h); y < int(y1 * size.h); ++y)
            for (int x = int(x0 * size.w); x < int(x1 * size.w); ++x) {
                result += sample(frame.cells()[y * size.w + x]);
                ++n;
            }
        return result / n;
    };
    auto brightness = [](Cell c) {
        return .25 * c.background.r + .55 * c.background.g + .20 * c.background.b;
    };
    shot(0, 51);
    require(sum(.50f, .40f, .54f, .46f, brightness) < 10 && sum(.31f, .43f, .39f, .55f, brightness) > 22,
            "Horizon lost its shadow or its luminous disk");
    shot(1, 2);
    const auto night = sum(0, 0, 1, .5f, brightness);
    shot(1, 26);
    require(sum(0, 0, 1, .5f, brightness) > night * 1.45, "Sunrise did not illuminate the sky");
    auto emerald = [](Cell c) {
        return c.background.g > c.background.r + 39 && c.background.g > c.background.b + 10;
    };
    const auto sea = sum(0, .26f, 1, .58f, emerald);
    shot(1, 36);
    require(sum(0, .26f, 1, .58f, emerald) > sea + .07, "Breaker never crosses the low sun");
    auto red = [](Cell c) {
        return c.glyph != ' ' && c.color.r > 135 && c.color.r > c.color.g + 45 && c.color.r > c.color.b + 22;
    };
    shot(5, 1);
    const auto quiet = sum(0, 0, 1, .52f, red);
    shot(5, 23);
    require(sum(0, 0, 1, .52f, red) > quiet + .012, "Electrical discharge stayed below the clouds");
    shot(6, 3);
    const auto cold = sum(0, 0, 1, .72f, red);
    shot(6, 32);
    require(sum(0, 0, 1, .72f, red) > cold + .02, "Fissure never erupted");
    auto cracks = [](Cell c) { return c.glyph == U'/'; };
    shot(8, 1);
    const auto mirror = sum(0, .64f, 1, 1, cracks);
    shot(8, 38);
    require(sum(0, .64f, 1, 1, cracks) > mirror + .012, "Ice reflections did not fracture");
    auto warmth = [](Cell c) { return std::max(0, int(c.background.r) - int(c.background.b)); };
    shot(9, 2);
    require(sum(0, 0, .5f, 1, warmth) > sum(.5f, 0, 1, 1, warmth), "Warm galaxy missing before encounter");
    shot(9, 58);
    require(sum(0, 0, .5f, 1, warmth) < sum(.5f, 0, 1, 1, warmth), "Galactic cores did not pass");
}
}

void checkObservatory() {
    navigation();
    frames();
    storyBeats();
}
