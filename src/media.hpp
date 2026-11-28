#pragma once

#include "video.hpp"

namespace orbit {

class FrameReader {
  public:
    virtual ~FrameReader() = default;
    virtual bool next(Picture& frame) = 0;
};

class FrameWriter {
  public:
    virtual ~FrameWriter() = default;
    virtual void write(std::span<const Color> pixels) = 0;
    virtual void finish() = 0;
};

#ifdef _WIN32
std::unique_ptr<FrameReader> windowsReader(const fs::path& file, Size budget);
std::unique_ptr<FrameWriter> windowsWriter(const fs::path& file, Size size);
#endif

}
