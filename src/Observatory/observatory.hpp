#pragma once

#include "canvas.hpp"

#include <span>

namespace orbit {
class Terminal;
}

namespace orbit::observatory {

class Stage;
struct Scene {
    std::u32string_view title, description;
    int seconds;
    float previewAt;
    Color accent;
    void (*draw)(Stage&);
};

std::span<const Scene> program();

class Projector {
  public:
    void draw(const Scene& scene, Canvas& out, Size size, float aspect, float seconds);

  private:
    Canvas working_;
};

bool browse(Terminal& terminal);

}
