#pragma once

#include "canvas.hpp"
#include "process.hpp"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace orbit {

constexpr int videoRate = 30;
enum class Mode { full, edges };
struct Picture {
    Size size{};
    std::vector<Color> pixels;
};

class Decoder {
  public:
    Decoder(const fs::path& program, const fs::path& file, Size budget);
    ~Decoder();
    bool take(Picture& frame);
    bool finished();
    bool failed();

  private:
    void decode();
    fs::path file_;
    Size budget_;
    std::unique_ptr<Process> process_;
    std::mutex mutex_;
    std::condition_variable space_;
    std::deque<Picture> ready_;
    std::vector<Picture> pool_;
    bool stopping_{}, ended_{}, broken_{};
    std::thread worker_;
};

class VideoRenderer {
  public:
    void draw(Canvas& canvas, const Picture& frame, float aspect, Mode mode, int footerRows = 0);

  private:
    std::vector<Color> samples_;
    std::vector<float> luma_;
};

}
