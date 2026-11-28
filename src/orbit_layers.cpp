#include "renderer.hpp"

#include <numbers>

namespace orbit {
namespace {
constexpr int planes = 8;
float difference(Color a, Color b) {
    return float(std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b)) / 3;
}
}

void OrbitLayers::prepare(const AsciiFrame& frame) {
    const auto [w, h] = frame.size;
    const int count = w * h;
    layer_.resize(count);
    backdrop_.assign(count, -1);
    if (!count)
        return;
    float r = 0, g = 0, b = 0;
    int n = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (!x || !y || x == w - 1 || y == h - 1) {
                const auto c = frame.samples[y * w + x];
                r += c.r;
                g += c.g;
                b += c.b;
                ++n;
            }
    const Color border = rgb(r / n, g / n, b / n);
    std::vector<float> depth(count), smoothDepth(count);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int i = y * w + x;
            const auto c = frame.samples[i];
            const float u = (2.f * x + 1) / w - 1, v = (2.f * y + 1) / h - 1;
            const float contrast = difference(c, border) / 118.f;
            const float detail = (difference(c, frame.samples[y * w + std::min(w - 1, x + 2)]) +
                                  difference(c, frame.samples[std::min(h - 1, y + 2) * w + x])) /
                                 255.f;
            depth[i] = std::clamp(.78f * contrast + .18f * detail + .14f * std::max(0.f, 1 - u * u - v * v),
                                  0.f, 1.f);
        }
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int i = y * w + x;
                float sum = 2 * depth[i], weight = 2;
                for (int j : {y * w + std::max(0, x - 1), y * w + std::min(w - 1, x + 1),
                              std::max(0, y - 1) * w + x, std::min(h - 1, y + 1) * w + x}) {
                    const float k = 1.f / (1.f + .05f * difference(frame.samples[i], frame.samples[j]));
                    sum += k * depth[j];
                    weight += k;
                }
                smoothDepth[i] = sum / weight;
            }
        depth.swap(smoothDepth);
    }
    const int farthest = int(std::min_element(depth.begin(), depth.end()) - depth.begin());
    std::vector<int> queue;
    queue.reserve(count);
    for (int i = 0; i < count; ++i) {
        layer_[i] = static_cast<std::uint8_t>(std::lround(depth[i] * (planes - 1)));
        if (layer_[i] <= 1 || i == farthest) {
            backdrop_[i] = i;
            queue.push_back(i);
        }
    }
    //Extend distant cells into gaps uncovered by the camera.
    for (std::size_t q = 0; q < queue.size(); ++q) {
        const int i = queue[q], x = i % w;
        for (int j : {x > 0 ? i - 1 : i, x + 1 < w ? i + 1 : i, i - w, i + w}) {
            if (j < 0 || j >= count || backdrop_[j] >= 0)
                continue;
            backdrop_[j] = backdrop_[i];
            queue.push_back(j);
        }
    }
}

void OrbitLayers::paint(Canvas& out, const AsciiFrame& frame, int left, int top, float aspect, float yaw,
                        float pitch) const {
    const auto [w, h] = frame.size;
    const float cx = (w - 1) * .5f, cy = (h - 1) * .5f;
    constexpr float rad = std::numbers::pi_v<float> / 180;
    const float sy = std::sin(yaw * rad), sp = std::sin(pitch * rad), ay = std::cos(yaw * rad),
                ap = std::cos(pitch * rad);
    const float extent = .68f * std::min(float(w), h * aspect);
    std::array<float, planes> dx{}, dy{};
    for (int p = 0; p < planes; ++p) {
        const float z = (float(p) / (planes - 1) - .26f) * extent;
        dx[p] = sy * z;
        dy[p] = -sp * ay * z;
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            for (int p = planes - 1; p >= 0; --p) {
                const float u = (x - cx - dx[p]) / ay;
                const int sx = int(std::lround(u + cx)),
                          syi = int(
                              std::lround(((y - cy) * aspect - dy[p] - sp * sy * u) / (ap * aspect) + cy));
                if (sx < 0 || sx >= w || syi < 0 || syi >= h)
                    continue;
                const int i = syi * w + sx;
                if (layer_[i] == p) {
                    out.put(left + x, top + y, frame.cells[i]);
                    break;
                }
                if (p == 0)
                    out.put(left + x, top + y, frame.cells[backdrop_[i]]);
            }
        }
}
}
