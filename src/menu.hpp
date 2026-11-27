#pragma once

#include "canvas.hpp"

namespace orbit {

enum class Mode;
enum class Page { home, modes };

void menuFrame(Canvas& frame, Page page, Mode mode, int choice, std::u32string_view notice);

}
