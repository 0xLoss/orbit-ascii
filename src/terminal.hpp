#pragma once

#include "canvas.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace orbit {

struct View {
    Size size;
    float aspect;
};
enum Key { none = 0, escape = 27, enter = 13, up = 256, down, left, right, quit };

class Terminal {
  public:
    Terminal();
    ~Terminal();
    View view() const;
    int key();
    void present(const Canvas& frame);
    std::filesystem::path readPath(bool saving = false);

  private:
    void write(std::string_view data) const;
    struct Native;
    std::unique_ptr<Native> native_;
    Size lastSize_{};
    std::vector<Cell> last_;
    std::string buffer_;
};

}
