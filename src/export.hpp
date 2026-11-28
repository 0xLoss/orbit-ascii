#pragma once

#include "video.hpp"

#include <functional>

namespace orbit {

using ExportProgress = std::function<bool(std::uint64_t)>;
bool exportVideo(const fs::path& program, const fs::path& input, const fs::path& output, Mode mode,
                 bool replace = false, const ExportProgress& progress = {});

}
