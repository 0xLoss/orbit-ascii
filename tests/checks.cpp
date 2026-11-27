#include "space.hpp"
#include "video.hpp"

#include <array>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace orbit;
using namespace std::chrono_literals;

namespace {

void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

void visuals() {
    Canvas canvas;
    canvas.clear({40, 23});
    Picture picture{{48, 48}, std::vector<Color>(48 * 48, {255, 136, 48})};
    VideoRenderer renderer;
    renderer.draw(canvas, picture, 2.f, Mode::full, 1);
    const auto ink = [&] {
        return std::count_if(canvas.cells().begin(), canvas.cells().end(),
                             [](Cell c) { return c.glyph != ' '; });
    };
    require(ink() == 40 * 20, "Square-pixel image lost its shape or touched the footer");
    canvas.clear(canvas.size());
    renderer.draw(canvas, picture, 2.f, Mode::edges);
    require(ink() == 0, "Flat color produced false edges");
    for (int y = 0; y < 48; ++y)
        for (int x = 24; x < 48; ++x)
            picture.pixels[y * 48 + x] = {0, 0, 0};
    renderer.draw(canvas, picture, 2.f, Mode::edges);
    require(ink() >= 20 && ink() <= 60, "A vertical edge was lost or filled in");
    for (Cell c : canvas.cells())
        require(c.glyph == ' ' || c.glyph == '|', "Wrong edge orientation");

    IntroScene opening;
    auto film = [&](float t) { opening.draw(canvas, {120, 40}, t); };
    film(.7f);
    auto lightAt = [&](int x, int y) {
        float sum = 0;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const auto& c = canvas.cells()[(y + dy) * 120 + x + dx];
                auto luma = [](Color rgb) { return .21f * rgb.r + .72f * rgb.g + .07f * rgb.b; };
                sum += .75f * luma(c.background) + .25f * luma(c.color);
            }
        return sum / 9;
    };
    for (auto [rim, shadow] : std::array<std::pair<int, int>, 4>{{{18, 26}, {32, 46}, {54, 72}, {84, 112}}}) {
        const float night = lightAt(shadow, 20);
        require(night > 12 && lightAt(rim, 20) > 1.65f * night,
                "Planet lost its fill light or bright crescent");
    }
    require(lightAt(7, 10) > 20, "Nebula disappeared into black");
    const std::u32string_view marks = U" .,:;!i+*ox%#@-";
    for (float t : {0.f, 1.f, 2.3f, 3.2f, 5.2f, 6.4f}) {
        film(t);
        for (Cell c : canvas.cells())
            require(marks.find(c.glyph) != marks.npos, "Title over the opening shot");
    }
    film(5.25f);
    require(canvas.cells()[20 * 120 + 60].glyph != ' ', "Moon missed the centre");
    const auto full = ink();
    film(6.50f);
    require(ink() < full * .65 && ink() > 100, "Dust did not disperse gradually");
    film(introDuration);
    require(std::all_of(canvas.cells().begin(), canvas.cells().end(), [](Cell c) { return c == Cell{}; }),
            "Dust or sky tint remained after fade-out");

    drawMenuBackground(canvas, 0, 2.f);
    const auto still = canvas.cells();
    canvas.clear(canvas.size());
    drawMenuBackground(canvas, 3.f, 2.f);
    int moved = 0;
    for (std::size_t i = 0; i < still.size(); ++i)
        moved += still[i].glyph != canvas.cells()[i].glyph;
    require(moved > 80, "Idle scene did not move");
}

struct Temp {
    fs::path dir =
        fs::temp_directory_path() /
        ("orbit-check-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp() { fs::create_directories(dir); }
    ~Temp() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

void decoderCheck(const fs::path& ffmpeg) {
    Temp temp;
    const auto clip = temp.dir / fs::path(u8"Тест [1] & sample.mkv");
    Process generate(ffmpeg, {"-hide_banner", "-loglevel", "error", "-f", "lavfi", "-i",
                              "testsrc2=s=48x48:r=5:d=0.8", "-vf", "setsar=2", "-c:v", "ffv1", clip});
    require(generate.wait() == 0, "Could not create test video");
    Decoder decoder(ffmpeg, clip, {120, 100});
    Picture frame;
    int frames = 0;
    while (!decoder.finished()) {
        if (!decoder.take(frame)) {
            std::this_thread::sleep_for(2ms);
            continue;
        }
        require(frame.size == Size{120, 60}, "Anamorphic aspect ratio was not preserved");
        require(std::any_of(frame.pixels.begin(), frame.pixels.end(),
                            [](Color c) { return c.r > 130 && c.b < 60; }),
                "RGB frame lost its colors");
        ++frames;
    }
    require(!decoder.failed() && frames == 24, "Playback duration changed during frame-rate conversion");
    {
        Decoder paused(ffmpeg, clip, {640, 360});
        std::this_thread::sleep_for(150ms);
    }
    const auto bad = temp.dir / "broken.mp4";
    std::ofstream(bad) << "not a video";
    Decoder corrupt(ffmpeg, bad, {96, 72});
    while (!corrupt.finished())
        std::this_thread::sleep_for(2ms);
    require(corrupt.failed(), "Corrupt media was treated as a clean end of stream");
}

}

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "visuals")
            visuals();
        else if (argc == 3 && std::string_view(argv[1]) == "decoder")
            decoderCheck(argv[2]);
        else
            return 2;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
