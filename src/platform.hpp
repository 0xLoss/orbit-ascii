#pragma once

#include "process.hpp"

namespace orbit {

enum class Pick { selected, cancelled, unavailable };
struct Selection {
    Pick result;
    fs::path path{};
};

Selection pickVideo();
Selection saveVideo(const fs::path& suggested);
fs::path ffmpegProgram();
fs::path settingsDirectory();
bool openLink(const char* url);

}
