#include "menu.hpp"
#include "video.hpp"

#include <array>

namespace orbit {
namespace {

using Text = std::u32string_view;

constexpr std::array<std::uint16_t, 26> letters{
    0b010'101'111'101'101, 0b110'101'110'101'110, 0b011'100'100'100'011, 0b110'101'101'101'110,
    0b111'100'110'100'111, 0b111'100'110'100'100, 0b011'100'101'101'011, 0b101'101'111'101'101,
    0b111'010'010'010'111, 0b001'001'001'101'010, 0b101'101'110'101'101, 0b100'100'100'100'111,
    0b101'111'111'101'101, 0b101'111'111'111'101, 0b111'101'101'101'111, 0b110'101'110'100'100,
    0b010'101'101'111'011, 0b110'101'110'101'101, 0b011'100'010'001'110, 0b111'010'010'010'010,
    0b101'101'101'101'111, 0b101'101'101'101'010, 0b101'101'111'111'101, 0b101'101'010'101'101,
    0b101'101'010'010'010, 0b111'001'010'100'111};

int pixelWidth(Text text) {
    int width = 0;
    for (char32_t c : text)
        width += c == U' ' ? 2 : 4;
    return std::max(0, width - 1);
}

void pixelText(Canvas& f, int x, int y, Text text, Color color, int scale = 1) {
    constexpr std::array blocks{U' ', U'▀', U'▄', U'█'};
    for (char32_t c : text) {
        if (c == U' ') {
            x += 2 * scale;
            continue;
        }
        if (c >= U'a' && c <= U'z')
            c -= U'a' - U'A';
        if (c < U'A' || c > U'Z')
            continue;
        const auto bits = letters[c - U'A'];
        const auto bit = [bits](int row, int col) { return row < 5 && (bits & (0x4000 >> (3 * row + col))); };
        for (int row = 0; row < 5 * scale; row += 2) {
            for (int col = 0; col < 3; ++col) {
                const auto glyph = blocks[bit(row / scale, col) + 2 * bit((row + 1) / scale, col)];
                if (glyph != U' ')
                    for (int i = 0; i < scale; ++i)
                        f.put(x + col * scale + i, y + row / 2, glyph, color);
            }
        }
        x += 4 * scale;
    }
}

void message(Canvas& f, int x, int y, int width, Text text, Color color) {
    while (!text.empty()) {
        auto n = std::min(text.size(), static_cast<std::size_t>(width));
        if (n < text.size()) {
            const auto space = text.rfind(U' ', n);
            if (space != text.npos && space > 0)
                n = space;
        }
        f.text(x, y++, text.substr(0, n), color);
        text.remove_prefix(n);
        while (!text.empty() && text.front() == U' ')
            text.remove_prefix(1);
    }
}

struct Label {
    Text full, compact;
};
constexpr std::array items{Label{U"Render mode", U"Mode"}, Label{U"Open video", U"Open"},
                           Label{U"Observatory", U"Observatory"}, Label{U"GitHub", U"GitHub"},
                           Label{U"Quit", U"Quit"}};
static_assert(items.size() == homeItemCount);
constexpr std::array modes{Label{U"Full color", U"Color"}, Label{U"Edges", U"Edges"}};

}

void menuFrame(Canvas& f, Page page, Mode mode, int choice, Text notice) {
    const auto [w, h] = f.size();
    const int x = std::min(9, w / 14);
    const int width =
        std::min(std::max(1, w - x - 1), std::clamp(2 * w / 5, 22, page == Page::home ? 48 : 40));
    const int logoScale = h >= 28 && width >= 38 ? 2 : int(h >= 16 && width >= 19);
    const int logoHeight = logoScale ? (5 * logoScale + 1) / 2 : 1;
    const bool home = page == Page::home, pixels = h >= (home ? 28 : 23) && width >= 29;
    const int count = home ? int(items.size()) : int(modes.size());
    const int rowHeight = pixels ? 3 : 1, rowGap = pixels ? int(h >= (home ? 34 : 29)) : int(h >= 19);
    const int headerGap = int(h >= 20);
    const int height = logoHeight + 2 + headerGap + count * rowHeight + (count - 1) * rowGap + 5;
    int y = std::max(0, (h - height) / 2);
    f.scrim(x - 1, y - 1, {width + 1, height + 1});
    if (logoScale)
        pixelText(f, x, y, U"ORBIT", frost, logoScale);
    else
        f.text(x, y, U"ORBIT", frost);
    y += logoHeight;
    f.text(x, y++, home ? U"ASCII video player" : U"Render mode", ice);
    constexpr Color divider{62, 91, 109};
    f.rule(x, y++, width, divider);
    y += headerGap;
    for (int i = 0; i < count; ++i) {
        const int mid = y + rowHeight / 2;
        const bool active = i == choice;
        const auto label = home ? items[i] : modes[i];
        const Color color = active ? frost : muted;
        if (active)
            f.put(x, mid, '>', ice);
        f.put(x + 2, mid, U'1' + i, active ? gold : muted);
        const int room = width - 5 - (home ? 0 : 2);
        if (pixels && pixelWidth(label.compact) <= room) {
            pixelText(f, x + 5, y, pixelWidth(label.full) <= room ? label.full : label.compact, color);
        } else
            f.text(x + 5, mid, label.full, color);
        if (!home && i == int(mode))
            f.put(x + width - 1, mid, '*', gold);
        y += rowHeight + rowGap;
    }
    y -= rowGap;
    f.rule(x, y++, width, divider);
    f.text(x, y++, mode == Mode::full ? U"Mode: Full color" : U"Mode: Edges", ice);
    if (!notice.empty())
        message(f, x, y, width, notice, gold);
    else {
        if (home)
            f.text(x, y++, U"S: Effects   E: Export", ice);
        message(f, x, y, width, home ? U"P: File path   R: Replay intro" : U"Esc: Back", muted);
    }
}

void effectsMenu(Canvas& f, const Effects& effects, int choice) {
    const auto [w, h] = f.size();
    const int x = std::min(9, w / 14), width = std::clamp(w - x - 1, 1, 40), gap = h >= 18 ? 2 : 1;
    int y = std::max(0, (h - (12 + 3 * gap)) / 2);
    f.scrim(x - 1, y - 1, {width + 1, 12 + 3 * gap});
    if (h >= 18 && width >= 23) {
        pixelText(f, x, y, U"EFFECTS", frost);
        y += 3;
    } else
        f.text(x, y++, U"Effects", frost);
    f.rule(x, y++, width, {62, 91, 109});
    constexpr std::array<Text, 3> labels{U"Glyph Match", U"Freeze Orbit", U"Afterimage"};
    const bool enabled[]{effects.glyphMatch, effects.freezeOrbit, effects.afterimage};
    for (int i = 0; i < 3; ++i) {
        if (i == choice)
            f.put(x, y, '>', ice);
        f.put(x + 2, y, '1' + i, gold);
        f.text(x + 4, y, labels[i], i == choice ? frost : muted);
        f.text(x + std::min(22, std::max(16, width - 3)), y, enabled[i] ? U"ON" : U"OFF",
               enabled[i] ? ice : muted);
        y += gap;
    }
    f.rule(x, y++, width, {62, 91, 109});
    f.text(x, y++, U"1-3: Toggle   Esc: Back", muted);
    constexpr std::array<Text, 3> hints{U"Match strokes to shapes in full color.",
                                        U"Pause and turn the frame with arrows.",
                                        U"Leave fading color behind moving objects."};
    message(f, x, y, width, hints[choice], ice);
}

}
