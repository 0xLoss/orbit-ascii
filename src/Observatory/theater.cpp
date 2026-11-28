#include "screening.hpp"
#include "terminal.hpp"

#include <chrono>
#include <string>
#include <thread>

namespace orbit::observatory {
void Screening::gallery(std::size_t index) {
    selected_ = index;
    playing_ = paused_ = false;
    clock_ = scene().previewAt;
}

void Screening::advance(double elapsed) {
    if (paused_ || elapsed <= 0)
        return;
    clock_ += elapsed;
    if (clock_ < scene().seconds)
        return;
    if (playing_)
        gallery(selected_);
    else
        clock_ = std::fmod(clock_, double(scene().seconds));
}

Route Screening::input(int key) {
    if (key == Key::quit)
        return Route::quit;
    if (playing_) {
        switch (key) {
        case Key::escape:
        case 'q':
        case 'Q':
            gallery(selected_);
            break;
        case ' ':
            paused_ = !paused_;
            break;
        case Key::left:
            clock_ = std::max(0., clock_ - 5.);
            break;
        case Key::right:
            clock_ += 5.;
            if (clock_ >= scene().seconds)
                gallery(selected_);
            break;
        case 'r':
        case 'R':
            clock_ = 0.;
            paused_ = false;
            break;
        default:
            break;
        }
        return Route::stay;
    }
    const auto count = program().size();
    if (key == Key::escape || key == 'q' || key == 'Q' || key == 'o' || key == 'O')
        return Route::home;
    if (key == Key::up || key == Key::left)
        gallery((selected_ + count - 1) % count);
    else if (key == Key::down || key == Key::right)
        gallery((selected_ + 1) % count);
    else if (key >= '0' && key <= '9')
        gallery(key == '0' ? 9 : std::size_t(key - '1'));
    else if (key == Key::enter) {
        playing_ = true;
        paused_ = false;
        clock_ = 0;
    }
    return Route::stay;
}

namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

std::u32string duration(int seconds) {
    return {char32_t('0' + seconds / 60), U':', char32_t('0' + seconds % 60 / 10),
            char32_t('0' + seconds % 10)};
}

void synopsis(Canvas& out, int x, int y, int width, std::u32string_view text, int lastRow) {
    while (!text.empty() && y <= lastRow && width > 0) {
        auto n = std::min(std::size_t(width), text.size());
        if (n < text.size()) {
            const auto space = text.rfind(' ', n);
            if (space != text.npos && space > 0)
                n = space;
        }
        out.text(x, y++, text.substr(0, n), muted);
        text.remove_prefix(n);
        while (!text.empty() && text.front() == ' ')
            text.remove_prefix(1);
    }
}

void galleryFrame(Canvas& out, Canvas& preview, Projector& projector, const Screening& show, View view) {
    const auto [w, h] = view.size;
    out.clear(view.size);
    const auto& scene = show.scene();
    const int margin = w >= 96 ? 3 : (w >= 24 ? 1 : 0), usable = w - 2 * margin;
    if (h < 6 || usable < 18) {
        out.text(margin, 0, U"Observatory", ice);
        out.text(margin, std::min(1, h - 1), scene.title, scene.accent);
        if (h >= 3)
            out.text(margin, 2, U"Enter: Play", muted);
        return;
    }
    const int header = h >= 21 ? 1 : 0;
    out.text(margin, header, U"Observatory", frost);
    if (w >= 40)
        out.text(w - margin - 5, header, U"ORBIT", ice);
    out.rule(margin, header + 1, usable, {52, 82, 102});
    const int top = header + 2, foot = h - (h >= 20 ? 3 : 1), body = foot - top;
    const bool wide = usable >= 63 && body >= 11;
    const int listW = wide ? 24 : usable;
    int listY = top, step = 1, room = body;
    int px = margin, py = top, pw = 0, ph = 0;
    if (wide) {
        const int panel = usable - listW - 3;
        ph = std::max(3, std::min(body - 4, int(std::lround(panel / (1.78f * view.aspect)))));
        pw = std::clamp(int(std::lround(ph * 1.78f * view.aspect)), 1, panel);
        px = margin + listW + 3 + (panel - pw) / 2;
        py = top + std::max(0, (body - ph - 3) / 2);
        step = body >= 21 ? 2 : 1;
        listY = top + std::max(0, (body - 10 * step) / 2);
        room = 10;
    } else if (body >= 7) {
        ph = std::max(2, std::min(body / 2, int(std::lround(usable / (1.78f * view.aspect)))));
        pw = std::clamp(int(std::lround(ph * 1.78f * view.aspect)), 1, usable);
        px = margin + (usable - pw) / 2;
        listY = top + ph + 1;
        room = foot - listY;
    }
    if (pw && ph) {
        projector.draw(scene, preview, {pw, ph}, view.aspect, show.seconds());
        for (int y = 0; y < ph; ++y)
            for (int x = 0; x < pw; ++x)
                out.put(px + x, py + y, preview.cells()[y * pw + x]);
        if (wide) {
            out.text(px, py + ph, scene.title, scene.accent);
            synopsis(out, px, py + ph + 1, pw, scene.description, foot - 1);
        }
    }
    const int total = int(program().size());
    room = std::clamp(room, 1, total);
    const int first = std::clamp(int(show.selection()) - room / 2, 0, total - room);
    for (int row = 0; row < room; ++row) {
        const int i = first + row, y = listY + step * row;
        const bool on = i == int(show.selection());
        const auto& item = program()[i];
        if (on)
            out.put(margin, y, '>', item.accent);
        out.put(margin + 2, y, '0' + (i + 1) % 10, on ? item.accent : muted);
        out.text(margin + 4, y, item.title.substr(0, std::max(1, listW - 9)), on ? frost : muted);
        out.text(margin + listW - 4, y, duration(item.seconds), on ? item.accent : muted);
    }
    if (h >= 20) {
        out.rule(margin, foot, usable, {52, 82, 102});
        out.text(margin, foot + 1,
                 w >= 48 ? U"Arrows / 1-0: Select    Enter: Play    Esc: Back" : U"1-0: Select   Enter: Play",
                 ice);
        out.text(margin, foot + 2,
                 w >= 56 ? U"In a film: Space pauses, Left/Right seeks, Esc returns."
                         : U"Space: Pause   Esc: Back",
                 muted);
    } else
        out.text(margin, h - 1,
                 w >= 36 ? U"1-0: Select   Enter: Play   Esc: Back" : U"Enter: Play   Esc: Back", ice);
}
}

bool browse(Terminal& terminal) {
    Screening show;
    Projector projector;
    Canvas frame, preview;
    auto last = Clock::now(), next = last;
    View previous{};
    bool dirty = true;
    for (;;) {
        const auto now = Clock::now();
        const bool wasPlaying = show.playing();
        show.advance(std::chrono::duration<double>(now - last).count());
        last = now;
        const int key = terminal.key();
        const Route route = show.input(key);
        if (route != Route::stay)
            return route == Route::home;
        dirty = dirty || key != Key::none || wasPlaying != show.playing();
        if (now >= next || dirty) {
            const auto view = terminal.view();
            if (dirty || !show.paused() || view.size != previous.size || view.aspect != previous.aspect) {
                if (show.playing())
                    projector.draw(show.scene(), frame, view.size, view.aspect, show.seconds());
                else
                    galleryFrame(frame, preview, projector, show, view);
                terminal.present(frame);
                previous = view;
            }
            dirty = false;
            next = now + (show.playing() && !show.paused() ? 40ms : 90ms);
        }
        std::this_thread::sleep_until(std::min(next, Clock::now() + 12ms));
    }
}
}
