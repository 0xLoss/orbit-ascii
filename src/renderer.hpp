#pragma once

#include "canvas.hpp"

#include <array>

namespace orbit {

enum class Mode { full, edges };
struct Effects {
    bool glyphMatch = true, freezeOrbit = true, afterimage = false;
    bool operator==(const Effects&) const = default;
};
struct RenderStyle {
    Mode mode = Mode::full;
    Effects effects{};
    bool operator==(const RenderStyle&) const = default;
};
struct Picture {
    Size size{};
    std::vector<Color> pixels;
};
struct AsciiFrame {
    Size size{};
    std::vector<Cell> cells;
    std::vector<Color> samples;
};
struct OrbitPose {
    float yaw{}, pitch{};
    void turn(float dx, float dy) {
        yaw = std::clamp(yaw + dx, -24.f, 24.f);
        pitch = std::clamp(pitch + dy, -15.f, 15.f);
    }
    bool tilted() const { return yaw != 0 || pitch != 0; }
    bool easeTo(OrbitPose target, float seconds) {
        if (yaw == target.yaw && pitch == target.pitch)
            return false;
        const float blend = 1 - std::exp(-18.f * seconds);
        auto ease = [blend](float a, float b) { return std::abs(a - b) < .04f ? b : std::lerp(a, b, blend); };
        yaw = ease(yaw, target.yaw);
        pitch = ease(pitch, target.pitch);
        return true;
    }
};

class OrbitLayers {
  public:
    void prepare(const AsciiFrame& frame);
    void paint(Canvas& out, const AsciiFrame& frame, int left, int top, float aspect, float yaw,
               float pitch) const;

  private:
    std::vector<std::uint8_t> layer_;
    std::vector<int> backdrop_;
};

class VideoRenderer {
  public:
    void draw(Canvas& canvas, const Picture& frame, float aspect, RenderStyle style, std::uint64_t index,
              int footerRows = 0, OrbitPose pose = {});
    const AsciiFrame& flat() const { return flat_; }

  private:
    struct Trail {
        Color source{}, ink{}, lastInk{}, ground{}, ambient{};
        float strength{};
        bool visible{};
    };
    void sample(const Picture& picture, RenderStyle style, float aspect);
    void edges(float aspect);
    void trails(unsigned elapsed);
    AsciiFrame flat_;
    Size source_{};
    float aspect_{};
    RenderStyle style_{};
    std::uint64_t index_{};
    std::vector<std::array<int, 5>> columns_;
    std::vector<std::array<int, 7>> rows_;
    std::vector<float> luma_;
    std::vector<Trail> history_;
    OrbitLayers layers_;
    bool depthReady_{};
};
}
