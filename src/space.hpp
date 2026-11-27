#pragma once

#include "canvas.hpp"

namespace orbit {

constexpr float introDuration = 7.f;
inline constexpr char introSeenMarker[] = "intro.alignment-v2.seen";

class IntroScene {
  public:
    void draw(Canvas& frame, Size size, float time, float cellAspect = 2.f);

  private:
    Canvas nebula_;
};

void drawMenuBackground(Canvas& frame, float time, float cellAspect);

}
