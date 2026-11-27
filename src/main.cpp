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
            const int key = term_.key(), count = page == Page::home ? 4 : 2;
            if (key == Key::none) {
                std::this_thread::sleep_until(std::min(nextFrame, Clock::now() + 16ms));
                continue;
            }
            if (key == Key::quit)
                return 0;
            dirty = true;
            notice_ = {};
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
                if (!openLink(ORBIT_GITHUB_URL))
                    notice_ = U"Could not open your browser.";
                break;
            case 3:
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

    bool play(const fs::path& path) {
        std::error_code ec;
        if (!fs::is_regular_file(path, ec)) {
            notice_ = U"File not found. Check the path.";
            return true;
        }
        try {
            const auto view = term_.view();
            Decoder decoder(ffmpegProgram(), path, {view.size.w * 2, int(view.size.h * view.aspect * 2)});
            VideoRenderer renderer;
            Picture picture;
            constexpr auto tick = std::chrono::nanoseconds(1'000'000'000 / videoRate);
            auto deadline = Clock::now();
            bool paused = false, dirty = true;
            Size previous{};
            for (;;) {
                const int k = term_.key();
                if (k == Key::quit)
                    return false;
                if (k == Key::escape || k == 'q' || k == 'Q')
                    return true;
                if (k == ' ' && !picture.pixels.empty()) {
                    paused = !paused;
                    deadline = Clock::now() + tick;
                    dirty = true;
                }
                if (k == 'm' || k == 'M') {
                    selectMode(mode_ == Mode::edges ? Mode::full : Mode::edges);
                    dirty = true;
                }
                const auto now = Clock::now();
                if (!paused && now >= deadline) {
                    const bool first = picture.pixels.empty();
                    if (decoder.take(picture)) {
                        if (first)
                            deadline = now;
                        deadline += tick;
                        dirty = true;
                        while (deadline <= now && decoder.take(picture))
                            deadline += tick;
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
                        renderer.draw(frame_, picture, current.aspect, mode_, 1);
                    const Text status = paused ? U"PAUSED" : mode_ == Mode::full ? U"COLOR" : U"EDGES";
                    frame_.text(1, current.size.h - 1, status, ice);
                    const Text controls = paused ? U"Space: Resume   M: Mode   Esc: Back"
                                                 : U"Space: Pause   M: Mode   Esc: Back";
                    if (current.size.w >= 48)
                        frame_.text(current.size.w - int(controls.size()) - 1, current.size.h - 1, controls,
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
    Text notice_{};
};

int launch(const std::vector<fs::path>& args) {
    bool replay = false;
    fs::path file;
    for (const auto& arg : args) {
        if (arg == "--intro")
            replay = true;
        else if (arg == "--help" || arg == "-h") {
            std::cout << "ORBIT / ASCII CINEMA\nUsage: orbit [--intro] [video]\nRepository: " ORBIT_GITHUB_URL
                         "\n";
            return 0;
        } else if (file.empty())
            file = arg;
        else {
            std::cerr << "Usage: orbit [--intro] [video]\n";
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
