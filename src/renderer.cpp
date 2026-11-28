#include "renderer.hpp"
#include "glyphs.hpp"

#include <bit>

namespace orbit {
namespace {

float luminance(Color c) {
    return .2126f * c.r + .7152f * c.g + .0722f * c.b;
}
int distance(Color a, Color b) {
    return std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b)});
}
int peak(Color c) {
    return std::max({c.r, c.g, c.b});
}

struct Mask {
    char32_t glyph;
    std::uint64_t bits;
    int count;
    float weight;
};
constexpr std::string_view alphabet = "/\\|-_()YV^LT=[]<>+*ox%#@i!:;,.";
const auto masks = [] {
    std::array<Mask, alphabet.size()> out{};
    for (std::size_t n = 0; n < out.size(); ++n) {
        const auto c = static_cast<unsigned char>(alphabet[n]);
        std::uint64_t bits = 0;
        for (auto row : glyphs[c])
            bits = (bits << 5) | row;
        const int count = std::popcount(bits);
        out[n] = {c, bits, count, 1.f / std::sqrt(float(count * (35 - count)))};
    }
    return out;
}();

template <std::size_t N>
void sampleAxis(std::vector<std::array<int, N>>& map, int cells, int pixels, int stride) {
    map.resize(cells);
    for (int i = 0; i < cells; ++i)
        for (std::size_t k = 0; k < N; ++k)
            map[i][k] = int(((2LL * i * N + 2 * k + 1) * pixels) / (2 * cells * N)) * stride;
}

Cell match(const Picture& frame, const std::array<int, 5>& xs, const std::array<int, 7>& ys, Color& mean) {
    std::array<Color, 35> patch;
    std::array<int, 35> values;
    int n = 0, lo = 255, hi = 0, sum = 0, r = 0, g = 0, b = 0;
    for (int y : ys)
        for (int x : xs) {
            const Color c = frame.pixels[y + x];
            const int v = (54 * c.r + 183 * c.g + 19 * c.b) >> 8;
            patch[n] = c;
            values[n++] = v;
            sum += v;
            r += c.r;
            g += c.g;
            b += c.b;
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
    mean = rgb(r / 35.f, g / 35.f, b / 35.f);
    Cell result{static_cast<char32_t>(density(std::sqrt(sum / (35.f * 255)))), mean};
    if (hi - lo < 28)
        return result;
    std::uint64_t light = 0;
    const int totalR = r, totalG = g, totalB = b;
    r = g = b = 0;
    for (int j = 0; j < n; ++j) {
        const bool bright = values[j] * n > sum;
        light = (light << 1) | std::uint64_t(bright);
        if (bright) {
            r += patch[j].r;
            g += patch[j].g;
            b += patch[j].b;
        }
    }
    const int lit = std::popcount(light);
    //Compare both polarities so dark lines also keep their shape.
    const float norm = std::sqrt(float(lit * (n - lit)));
    float best = .48f * norm;
    char32_t winner{};
    bool inverted = false;
    for (const auto& m : masks) {
        const int correlation = n * std::popcount(light & m.bits) - lit * m.count;
        const float score = std::abs(correlation) * m.weight;
        if (score > best) {
            best = score;
            winner = m.glyph;
            inverted = correlation < 0;
        }
    }
    if (winner) {
        const Color bright = rgb(float(r) / lit, float(g) / lit, float(b) / lit);
        const Color shade =
            rgb(float(totalR - r) / (n - lit), float(totalG - g) / (n - lit), float(totalB - b) / (n - lit));
        const float detail = smooth(.48f, .84f, best / norm) * smooth(28, 104, float(hi - lo));
        result = inverted ? Cell{winner, mix(bright, shade, detail), gain(bright, .58f * detail)}
                          : Cell{winner, bright, gain(shade, .11f * detail)};
    }
    return result;
}

Color centerSample(const Picture& p, int x, int y, Size grid) {
    const auto [sw, sh] = p.size;
    const float u = std::clamp((x + .5f) * sw / grid.w - .5f, 0.f, float(sw - 1));
    const float v = std::clamp((y + .5f) * sh / grid.h - .5f, 0.f, float(sh - 1));
    const int x0 = int(u), x1 = std::min(x0 + 1, sw - 1), y0 = int(v), y1 = std::min(y0 + 1, sh - 1);
    const auto* a = p.pixels.data() + y0 * sw;
    const auto* b = p.pixels.data() + y1 * sw;
    return mix(mix(a[x0], a[x1], u - x0), mix(b[x0], b[x1], u - x0), v - y0);
}
}

void VideoRenderer::sample(const Picture& picture, RenderStyle style, float aspect) {
    const auto [w, h] = flat_.size;
    flat_.cells.resize(w * h);
    flat_.samples.resize(w * h);
    if (style.mode == Mode::edges)
        luma_.resize(w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int i = y * w + x;
            if (style.mode == Mode::full && style.effects.glyphMatch) {
                flat_.cells[i] = match(picture, columns_[x], rows_[y], flat_.samples[i]);
            } else {
                const Color c = centerSample(picture, x, y, flat_.size);
                flat_.samples[i] = c;
                const float l = luminance(c);
                if (style.mode == Mode::edges)
                    luma_[i] = l;
                else
                    flat_.cells[i] = {static_cast<char32_t>(density(std::sqrt(l / 255.f))), c};
            }
        }
    if (style.mode == Mode::edges)
        edges(aspect);
}

void VideoRenderer::edges(float aspect) {
    const auto [w, h] = flat_.size;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int u = std::max(0, x - 1), v = std::min(w - 1, x + 1);
            const auto* a = luma_.data() + std::max(0, y - 1) * w;
            const auto* b = luma_.data() + y * w;
            const auto* c = luma_.data() + std::min(h - 1, y + 1) * w;
            const float dx = (a[v] - a[u]) + 2 * (b[v] - b[u]) + (c[v] - c[u]);
            const float dy = ((c[u] - a[u]) + 2 * (c[x] - a[x]) + (c[v] - a[v])) / aspect;
            const float ax = std::abs(dx), ay = std::abs(dy);
            auto& cell = flat_.cells[y * w + x];
            if (ax + ay < 74.f) {
                cell = {};
                continue;
            }
            const char32_t glyph = ax > ay * 2.414f ? '|' : ay > ax * 2.414f ? '-' : dx * dy > 0 ? '/' : '\\';
            cell = {glyph,
                    mix(flat_.samples[y * w + x], frost, .19f + .22f * std::min(1.f, (ax + ay) / 840))};
        }
}

void VideoRenderer::trails(unsigned elapsed) {
    history_.resize(flat_.cells.size());
    if (elapsed) {
        std::size_t changed = 0;
        for (std::size_t i = 0; i < history_.size(); ++i)
            changed += distance(flat_.samples[i], history_[i].source) > 40;
        if (changed * 5 > history_.size() * 3)
            elapsed = 0;
    }
    const float decay = std::pow(.79f, float(elapsed));
    const auto [w, hgt] = flat_.size;
    auto continuation = [&](int i, Color old) {
        const int x = i % w, y = i / w;
        for (int step : {1, 2, 3, 5, 8})
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = x + step * dx, yy = y + step * dy;
                    if ((dx || dy) && xx >= 0 && yy >= 0 && xx < w && yy < hgt &&
                        distance(flat_.samples[yy * w + xx], old) < 25)
                        return true;
                }
        return false;
    };
    for (std::size_t i = 0; i < history_.size(); ++i) {
        auto& h = history_[i];
        auto& cell = flat_.cells[i];
        const Color current = flat_.samples[i];
        if (!elapsed)
            h.ambient = current;
        h.strength = elapsed && distance(current, h.ground) < 24 ? h.strength * decay : 0.f;
        const bool revealed = distance(h.source, h.ambient) > distance(current, h.ambient) + 22;
        if (elapsed && h.visible && distance(h.source, current) > 27 &&
            (revealed || peak(h.source) > peak(current) + 16) && continuation(int(i), h.source)) {
            h.ink = h.lastInk;
            h.ground = current;
            h.strength = .86f;
        }
        h.source = current;
        h.lastInk = cell.color;
        h.visible = cell.glyph != ' ';
        if (h.strength > .075f) {
            const auto trace = h.strength < .22f && h.visible ? cell.glyph
                               : h.strength > .64f            ? U';'
                               : h.strength > .29f            ? U':'
                                                              : U'.';
            cell = {trace, mix(cell.color, h.ink, h.strength), cell.background};
        }
    }
}

void VideoRenderer::draw(Canvas& canvas, const Picture& picture, float aspect, RenderStyle style,
                         std::uint64_t index, int footerRows, OrbitPose pose) {
    const auto [sw, sh] = picture.size;
    const auto [cw, ch] = canvas.size();
    if (!sw || !sh || cw < 1 || ch <= footerRows)
        return;
    const float scale = std::min(float(cw) / sw, (ch - footerRows) * aspect / sh);
    const Size grid{std::clamp(int(std::lround(sw * scale)), 1, cw),
                    std::clamp(int(std::lround(sh * scale / aspect)), 1, ch - footerRows)};
    const bool layout = grid != flat_.size || source_ != picture.size;
    const bool reset = layout || aspect != aspect_ || style.mode != style_.mode ||
                       style.effects.afterimage != style_.effects.afterimage ||
                       (style.mode == Mode::full && style.effects.glyphMatch != style_.effects.glyphMatch);
    if (reset || index != index_) {
        if (layout) {
            sampleAxis(columns_, grid.w, sw, 1);
            sampleAxis(rows_, grid.h, sh, sw);
        }
        flat_.size = grid;
        source_ = picture.size;
        sample(picture, style, aspect);
        if (style.effects.afterimage) {
            const auto gap = index - index_;
            trails(!reset && gap <= 10 ? unsigned(gap) : 0);
        } else
            history_.clear();
        index_ = index;
        style_ = style;
        aspect_ = aspect;
        depthReady_ = false;
    }
    const int left = (cw - grid.w) / 2, top = (ch - footerRows - grid.h) / 2;
    if (style.effects.freezeOrbit && pose.tilted()) {
        if (!depthReady_) {
            layers_.prepare(flat_);
            depthReady_ = true;
        }
        layers_.paint(canvas, flat_, left, top, aspect, float(pose.yaw), float(pose.pitch));
    } else {
        for (int y = 0; y < grid.h; ++y)
            for (int x = 0; x < grid.w; ++x)
                canvas.put(left + x, top + y, flat_.cells[y * grid.w + x]);
    }
}

}
