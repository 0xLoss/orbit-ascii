#pragma once

#include "observatory.hpp"

namespace orbit::observatory {

enum class Route { stay, home, quit };

class Screening {
  public:
    std::size_t selection() const { return selected_; }
    const Scene& scene() const { return program()[selected_]; }
    bool playing() const { return playing_; }
    bool paused() const { return paused_; }
    float seconds() const { return float(clock_); }
    void advance(double elapsed);
    Route input(int key);

  private:
    void gallery(std::size_t index);
    std::size_t selected_{};
    double clock_ = program().front().previewAt;
    bool playing_{}, paused_{};
};
}
