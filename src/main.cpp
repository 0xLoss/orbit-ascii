#include "Observatory/observatory.hpp"
#include "export.hpp"
#include "menu.hpp"
#include "platform.hpp"
#include "space.hpp"
#include "terminal.hpp"
#include "video.hpp"

#include <chrono>
#include <fstream>
#include <iostream>

namespace orbit {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using Text = std::u32string_view;

struct Settings {
    fs::path dir = settingsDirectory();
    bool has(const char* name) const {
        std::error_code ec;
        return !dir.empty() && fs::is_regular_file(dir / name, ec);
    }
    void set(const char* name, bool value) const {
        if (dir.empty())
            return;
        std::error_code ec;
        if (!value) {
            fs::remove(dir / name, ec);
            return;
        }
        fs::create_directories(dir, ec);
        if (!ec)
            std::ofstream(dir / name).put('\n');
    }
};

class App {
  public:
    int run(bool replay, const fs::path& initial) {
        if (replay || !settings_.has(introSeenMarker)) {
            if (!intro())
                return 0;
            settings_.set(introSeenMarker, true);
        }
        if (!initial.empty() && !play(initial))
            return 0;
        Page page = Page::home;
        int choice = 0;
        const auto menuStart = Clock::now();
        auto nextFrame = menuStart;
        bool dirty = true;
        for (;;) {
            const auto now = Clock::now();
            if (dirty || now >= nextFrame) {
                const auto view = term_.view();
                frame_.clear(view.size);
                drawMenuBackground(frame_, std::chrono::duration<float>(now - menuStart).count(),
                                   view.aspect);
                menuFrame(frame_, page, mode_, choice, notice_);
                term_.present(frame_);
                dirty = false;
                nextFrame = now + 83ms;
            }
            const int key = term_.key(), count = page == Page::home ? homeItemCount : 2;
            if (key == Key::none) {
                std::this_thread::sleep_until(std::min(nextFrame, Clock::now() + 16ms));
                continue;
            }
            if (key == Key::quit)
                return 0;
            dirty = true;
            notice_ = {};
            if (page == Page::home && (key == 's' || key == 'S')) {
                if (!editEffects())
                    return 0;
                continue;
            }
            if (page == Page::home && (key == 'e' || key == 'E')) {
                const auto pick = pickVideo();
                auto path = pick.result == Pick::unavailable ? term_.readPath() : pick.path;
                if (!path.empty() && !exportFile(path))
                    return 0;
                continue;
            }
            if (page == Page::home && (key == 'r' || key == 'R')) {
                if (!intro())
                    return 0;
                continue;
            }
            if (key == Key::up || key == Key::down) {
                choice = (choice + (key == Key::up ? count - 1 : 1)) % count;
                continue;
            }
            if (key == Key::escape && page == Page::modes) {
                page = Page::home;
                choice = 0;
                continue;
            }
            const bool manual = page == Page::home && (key == 'p' || key == 'P');
            if (manual)
                choice = 1;
            else if (key >= '1' && key < '1' + count)
                choice = key - '1';
            else if (key != Key::enter)
                continue;
            if (page == Page::modes) {
                selectMode(choice ? Mode::edges : Mode::full);
                page = Page::home;
                choice = 0;
                continue;
            }
            switch (choice) {
            case 0:
                page = Page::modes;
                choice = int(mode_);
                break;
            case 1: {
                auto pick = manual ? Selection{Pick::unavailable} : pickVideo();
                if (pick.result == Pick::unavailable)
                    pick.path = term_.readPath();
                if (!pick.path.empty() && !play(pick.path))
                    return 0;
                break;
            }
            case 2:
                if (!observatory::browse(term_))
                    return 0;
                break;
            case 3:
                if (!openLink(ORBIT_GITHUB_URL))
                    notice_ = U"Could not open your browser.";
                break;
            case 4:
                return 0;
            }
        }
    }

  private:
    bool intro() {
        IntroScene scene;
        const auto start = Clock::now();
        for (;;) {
            const auto now = Clock::now();
            const float t = std::chrono::duration<float>(now - start).count();
            const int key = term_.key();
            if (key == Key::quit)
                return false;
            if (t >= introDuration || key == Key::escape || key == ' ')
                return true;
            const auto view = term_.view();
            scene.draw(frame_, view.size, t, view.aspect);
            term_.present(frame_);
            std::this_thread::sleep_until(now + 40ms);
        }
    }

    void selectMode(Mode mode) {
        mode_ = mode;
        settings_.set("contour.mode", mode_ == Mode::edges);
    }

    bool editEffects() {
        int choice = 0;
        const auto start = Clock::now();
        auto next = start;
        for (;;) {
            const auto now = Clock::now();
            if (now >= next) {
                const auto view = term_.view();
                frame_.clear(view.size);
                drawMenuBackground(frame_, std::chrono::duration<float>(now - start).count(), view.aspect);
                effectsMenu(frame_, effects_, choice);
                term_.present(frame_);
                next = now + 83ms;
            }
            const int k = term_.key();
            if (k == Key::quit)
                return false;
            if (k == Key::escape || k == 's' || k == 'S')
                return true;
            if (k == Key::none) {
                std::this_thread::sleep_until(std::min(next, Clock::now() + 16ms));
                continue;
            }
            if (k == Key::up || k == Key::down)
                choice = (choice + (k == Key::up ? 2 : 1)) % 3;
            else {
                if (k >= '1' && k <= '3')
                    choice = k - '1';
                else if (k != Key::enter && k != ' ')
                    continue;
                switch (choice) {
                case 0:
                    effects_.glyphMatch = !effects_.glyphMatch;
                    settings_.set("glyph-match.off", !effects_.glyphMatch);
                    break;
                case 1:
                    effects_.freezeOrbit = !effects_.freezeOrbit;
                    settings_.set("freeze-orbit.off", !effects_.freezeOrbit);
                    break;
                case 2:
                    effects_.afterimage = !effects_.afterimage;
                    settings_.set("afterimage.on", effects_.afterimage);
                    break;
                }
            }
            next = now;
        }
    }

    bool exportFile(const fs::path& source, const AsciiFrame* frozen = nullptr, OrbitPose pose = {},
                    float aspect = 2.f) {
        notice_.clear();
        bool running = true;
        try {
            auto suggested = fs::absolute(source);
            suggested.replace_extension();
            suggested += frozen ? "-orbit.mp4" : "-ascii.mp4";
            auto pick = saveVideo(suggested);
            if (pick.result == Pick::cancelled)
                return true;
            bool replace = pick.result == Pick::selected;
            if (!replace)
                pick.path = term_.readPath(true);
            if (pick.path.empty())
                return true;
            if (!pick.path.has_extension()) {
                pick.path += ".mp4";
                replace = false;
            }
            replace = replace && fs::exists(pick.path);
            auto nextUpdate = Clock::now();
            const ExportProgress progress = [&](std::uint64_t frames) {
                const int key = term_.key();
                if (key == Key::quit)
                    running = false;
                if (!running || key == Key::escape)
                    return false;
                if (Clock::now() >= nextUpdate) {
                    nextUpdate = Clock::now() + 120ms;
                    const auto view = term_.view();
                    frame_.clear(view.size);
                    const int y = view.size.h / 2;
                    frame_.centered(y - 2, frozen ? U"Exporting orbit shot" : U"Exporting ASCII video", ice);
                    const auto s = std::to_string(frames);
                    frame_.centered(y, std::u32string(s.begin(), s.end()) + U" frames rendered", frost);
                    frame_.centered(y + 2, U"MP4 / 30 fps     Esc: Cancel", muted);
                    term_.present(frame_);
                }
                return true;
            };
            const auto program = ffmpegProgram();
            const bool saved =
                frozen ? exportOrbit(program, source, pick.path, *frozen, aspect, pose, replace, progress)
                       : exportVideo(program, source, pick.path, {mode_, effects_}, replace, progress);
            notice_ = saved ? U"MP4 saved." : U"Export cancelled.";
        } catch (const std::system_error&) {
            notice_ = U"Could not open the file or write to the chosen folder.";
        } catch (const std::runtime_error& e) {
            const std::string text = e.what();
            notice_.assign(text.begin(), text.end());
        }
        return running;
    }

    bool play(const fs::path& path) {
        std::error_code ec;
        if (!fs::is_regular_file(path, ec)) {
            notice_ = U"File not found. Check the path.";
            return true;
        }
        try {
            const auto view = term_.view();
            Decoder decoder(ffmpegProgram(), path, {view.size.w * 5, int(view.size.h * view.aspect * 5)});
            VideoRenderer renderer;
            Picture picture;
            constexpr auto tick = std::chrono::nanoseconds(1'000'000'000 / videoRate);
            auto deadline = Clock::now();
            bool paused = false, dirty = true;
            OrbitPose pose{}, camera{};
            auto cameraTick = deadline;
            std::uint64_t frameIndex = 0;
            Size previous{};
            for (;;) {
                const int k = term_.key();
                if (k == Key::quit)
                    return false;
                if (k == Key::escape || k == 'q' || k == 'Q')
                    return true;
                if (k == 's' || k == 'S') {
                    if (!editEffects())
                        return false;
                    if (!effects_.freezeOrbit)
                        camera = pose = {};
                    deadline = Clock::now() + tick;
                    dirty = true;
                    continue;
                }
                const bool orbitShot = paused && effects_.freezeOrbit && (k == 'o' || k == 'O');
                if (k == 'e' || k == 'E' || orbitShot) {
                    const auto exportView = term_.view();
                    if (orbitShot) {
                        frame_.clear(exportView.size);
                        renderer.draw(frame_, picture, exportView.aspect, {mode_, effects_}, frameIndex, 1);
                    }
                    if (!exportFile(path, orbitShot ? &renderer.flat() : nullptr, pose, exportView.aspect))
                        return false;
                    if (!notice_.empty())
                        return true;
                    deadline = Clock::now() + tick;
                    dirty = true;
                    continue;
                }
                if (k == ' ' && !picture.pixels.empty()) {
                    paused = !paused;
                    camera = pose = {};
                    deadline = Clock::now() + tick;
                    dirty = true;
                }
                if (paused && effects_.freezeOrbit) {
                    switch (k) {
                    case Key::left:
                        pose.turn(-3, 0);
                        dirty = true;
                        break;
                    case Key::right:
                        pose.turn(3, 0);
                        dirty = true;
                        break;
                    case Key::up:
                        pose.turn(0, -3);
                        dirty = true;
                        break;
                    case Key::down:
                        pose.turn(0, 3);
                        dirty = true;
                        break;
                    case '0':
                        camera = pose = {};
                        dirty = true;
                        break;
                    default:
                        break;
                    }
                }
                if (k == 'm' || k == 'M') {
                    selectMode(mode_ == Mode::edges ? Mode::full : Mode::edges);
                    dirty = true;
                }
                const auto now = Clock::now();
                if (now - cameraTick >= tick) {
                    if (paused && effects_.freezeOrbit &&
                        camera.easeTo(pose, std::chrono::duration<float>(now - cameraTick).count()))
                        dirty = true;
                    cameraTick = now;
                }
                if (!paused && now >= deadline) {
                    const bool first = picture.pixels.empty();
                    if (decoder.take(picture)) {
                        ++frameIndex;
                        if (first)
                            deadline = now;
                        deadline += tick;
                        dirty = true;
                        while (deadline <= now && decoder.take(picture)) {
                            ++frameIndex;
                            deadline += tick;
                        }
                        if (deadline <= now)
                            deadline = now + tick;
                    } else if (decoder.finished()) {
                        if (decoder.failed() || first)
                            notice_ = U"Could not read the video track.";
                        return true;
                    }
                }
                const auto current = term_.view();
                if (dirty || current.size != previous) {
                    frame_.clear(current.size);
                    if (picture.pixels.empty())
                        frame_.centered(current.size.h / 2, U"Opening video...", ice);
                    else
                        renderer.draw(frame_, picture, current.aspect, {mode_, effects_}, frameIndex, 1,
                                      camera);
                    const Text status = pose.tilted()         ? U"ORBIT"
                                        : paused              ? U"PAUSED"
                                        : mode_ == Mode::full ? U"COLOR"
                                                              : U"EDGES";
                    frame_.text(1, current.size.h - 1, status, ice);
                    const Text controls =
                        paused && effects_.freezeOrbit
                            ? U"Arrows: Turn  0: Center  O: Save orbit  Space: Resume"
                        : paused ? U"Space: Resume   M: Mode   S: Effects   E: Export   Esc: Back"
                                 : U"Space: Pause   M: Mode   S: Effects   E: Export   Esc: Back";
                    if (current.size.w >= int(controls.size()) + 10)
                        frame_.text(current.size.w - int(controls.size()) - 1, current.size.h - 1, controls,
                                    muted);
                    else if (current.size.w >= 32)
                        frame_.text(9, current.size.h - 1,
                                    paused && effects_.freezeOrbit ? U"Arrows: Turn  O: Save"
                                                                   : U"S: Effects  E: Export",
                                    muted);
                    term_.present(frame_);
                    previous = current.size;
                    dirty = false;
                }
                std::this_thread::sleep_for(5ms);
            }
        } catch (const std::system_error&) {
            notice_ = U"FFmpeg not found. Put it next to ORBIT or on your PATH.";
            return true;
        }
    }

    Terminal term_;
    Canvas frame_;
    Settings settings_;
    Mode mode_ = settings_.has("contour.mode") ? Mode::edges : Mode::full;
    Effects effects_{!settings_.has("glyph-match.off"), !settings_.has("freeze-orbit.off"),
                     settings_.has("afterimage.on")};
    std::u32string notice_;
};

int launch(const std::vector<fs::path>& args) {
    if (args.size() == 1 && (args.front() == "--version" || args.front() == "-V")) {
        std::cout << "ORBIT " ORBIT_VERSION "\n";
        return 0;
    }
    constexpr std::string_view usage =
        "Usage: orbit [--intro] [video]\n       orbit --version\n       orbit --export [--edges] "
        "[--no-glyph-match] [--afterimage] INPUT OUTPUT.mp4\n";
    if (!args.empty() && args.front() == "--export") {
        RenderStyle style;
        std::size_t i = 1;
        for (; i + 2 < args.size(); ++i) {
            if (args[i] == "--edges")
                style.mode = Mode::edges;
            else if (args[i] == "--no-glyph-match")
                style.effects.glyphMatch = false;
            else if (args[i] == "--afterimage")
                style.effects.afterimage = true;
            else {
                std::cerr << usage;
                return 2;
            }
        }
        if (args.size() != i + 2) {
            std::cerr << usage;
            return 2;
        }
        try {
            exportVideo(ffmpegProgram(), args[args.size() - 2], args.back(), style);
            std::cout << "MP4 saved.\n";
            return 0;
        } catch (const std::exception& e) {
            std::cerr << "ORBIT: " << e.what() << '\n';
            return 1;
        }
    }
    bool replay = false;
    fs::path file;
    for (const auto& arg : args) {
        if (arg == "--intro")
            replay = true;
        else if (arg == "--help" || arg == "-h") {
            std::cout << "ORBIT " ORBIT_VERSION " / ASCII CINEMA\n"
                      << usage << "Repository: " ORBIT_GITHUB_URL "\n";
            return 0;
        } else if (file.empty())
            file = arg;
        else {
            std::cerr << usage;
            return 2;
        }
    }
    try {
        return App{}.run(replay, file);
    } catch (const std::exception& e) {
        std::cerr << "ORBIT: " << e.what() << '\n';
        return 1;
    }
}

}
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    return orbit::launch({argv + 1, argv + argc});
}
