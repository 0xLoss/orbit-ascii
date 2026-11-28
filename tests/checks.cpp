#include "export.hpp"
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

void exportCheck(const fs::path& ffmpeg, bool native) {
    Temp temp;
    const auto clip = temp.dir / fs::path(u8"Кадр & test.mp4");
    Process generate(ffmpeg,
                     {"-v", "error", "-f", "lavfi", "-i",
                      "color=red:s=192x108:r=24:d=0.5,drawbox=x=0:y=ih/2:w=iw:h=ih/2:color=blue:t=fill,"
                      "drawbox=x=iw/3:y=0:w=iw/5:h=ih:color=white:t=fill",
                      "-c:v", "libx264", "-pix_fmt", "yuv420p", clip});
    require(generate.wait() == 0, "Could not create H.264 fixture");
    const auto engine = native ? fs::path{} : ffmpeg;
    const auto output = temp.dir / fs::path(u8"Фильм & render.mp4");
    int fullInk = 0;
    for (auto mode : {Mode::full, Mode::edges}) {
        require(exportVideo(engine, clip, output, mode, mode == Mode::edges), "Unexpected cancellation");
        Decoder check(ffmpeg, output, {1280, 720});
        Picture p;
        int frames = 0;
        while (!check.finished()) {
            if (!check.take(p)) {
                std::this_thread::sleep_for(2ms);
                continue;
            }
            if (frames++ != 0)
                continue;
            require(p.size == Size{1280, 720}, "Export changed the display aspect ratio");
            int ink = 0, redTop = 0, blueBottom = 0;
            for (int y = 0; y < p.size.h; ++y)
                for (int x = 0; x < p.size.w; ++x) {
                    const auto c = p.pixels[y * p.size.w + x];
                    ink += std::max({c.r, c.g, c.b}) > 50;
                    redTop += y < p.size.h / 3 && c.r > c.b + 45;
                    blueBottom += y > 2 * p.size.h / 3 && c.b > c.r + 45;
                }
            if (mode == Mode::full) {
                fullInk = ink;
                require(redTop > 10000 && blueBottom > 10000 && ink < p.size.w * p.size.h / 2,
                        "Colors, orientation or glyph spacing lost");
            } else
                require(ink > 300 && ink < fullInk / 3, "Edges export did not isolate boundaries");
        }
        require(!check.failed() && frames == 15, "Export lost frames or changed duration");
    }
    std::ofstream(output, std::ios::binary | std::ios::trunc) << "keep";
    require(!exportVideo(engine, clip, output, Mode::full, true, [](auto n) { return n < 1; }),
            "Cancel was ignored");
    std::string retained;
    std::ifstream(output) >> retained;
    require(retained == "keep", "Cancellation replaced the destination");
    bool rejected = false;
    try {
        exportVideo(engine, clip, clip, Mode::full, true);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    require(rejected, "Export allowed replacing its source");
    for (const auto& file : fs::directory_iterator(temp.dir))
        require(file.path() == clip || file.path() == output, "Export left a partial file");
}

}

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "visuals")
            visuals();
        else if (argc == 3 && std::string_view(argv[1]) == "decoder")
            decoderCheck(argv[2]);
        else if (argc == 3 &&
                 (std::string_view(argv[1]) == "export" || std::string_view(argv[1]) == "native"))
            exportCheck(argv[2], std::string_view(argv[1]) == "native");
        else
            return 2;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
