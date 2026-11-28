#pragma once

#include "renderer.hpp"

namespace orbit {

enum class Page { home, modes };
inline constexpr int homeItemCount = 5;

void menuFrame(Canvas& frame, Page page, Mode mode, int choice, std::u32string_view notice);
void effectsMenu(Canvas& frame, const Effects& effects, int choice);

}
