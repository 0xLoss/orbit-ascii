#include "export.hpp"
#include "glyphs.hpp"
#include "media.hpp"

#include <array>
#include <chrono>
#include <numbers>
#include <random>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/syscall.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <stdio.h>
#endif

namespace orbit {
namespace {

class StagingFile {
    fs::path dir_;

  public:
    explicit StagingFile(const fs::path& parent) {
        std::random_device random;
        for (int i = 0; i < 12; ++i) {
            auto dir = parent / (".orbit-" + std::to_string(random()) + "-" + std::to_string(random()));
            if (fs::create_directory(dir)) {
                dir_ = std::move(dir);
                return;
            }
        }
        throw std::runtime_error("Could not create an export file.");
    }
    fs::path file() const { return dir_ / "video.mp4"; }
    ~StagingFile() {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }
    void publish(const fs::path& dest, bool replace) const {
#ifdef _WIN32
        if (!MoveFileExW(file().c_str(), dest.c_str(), replace ? MOVEFILE_REPLACE_EXISTING : 0))
            throw std::runtime_error("Could not save the MP4 at this location.");
#else
        if (replace) {
            fs::rename(file(), dest);
            return;
        }
#if defined(__linux__) && defined(SYS_renameat2)
        if (syscall(SYS_renameat2, AT_FDCWD, file().c_str(), AT_FDCWD, dest.c_str(), RENAME_NOREPLACE) == 0)
            return;
#elif defined(__APPLE__)
        if (renamex_np(file().c_str(), dest.c_str(), RENAME_EXCL) == 0)
            return;
#endif
        fs::create_hard_link(file(), dest);
#endif
    }
};

class PipeWriter final : public FrameWriter {
    Process process_;

  public:
    PipeWriter(const fs::path& program, const fs::path& file, Size size)
        : process_(program,
                   {"-nostdin",
                    "-v",
                    "error",
                    "-f",
                    "rawvideo",
                    "-pix_fmt",
                    "rgb24",
                    "-s",
                    std::to_string(size.w) + "x" + std::to_string(size.h),
                    "-r",
                    std::to_string(videoRate),
                    "-i",
                    "pipe:0",
                    "-an",
                    "-c:v",
                    "libx264",
                    "-preset",
                    "veryfast",
                    "-crf",
                    "17",
                    "-pix_fmt",
                    "yuv420p",
                    "-movflags",
                    "+faststart",
                    "-f",
                    "mp4",
                    file},
                   PipeMode::write) {}
    void write(std::span<const Color> pixels) override {
        if (!process_.write(std::as_bytes(pixels)))
            throw std::runtime_error("H.264 encoding failed.");
    }
    void finish() override {
        process_.closePipe();
        if (process_.wait() != 0)
            throw std::runtime_error("Could not finish the MP4.");
    }
};

void rasterize(const Canvas& canvas, std::vector<Color>& rgb) {
    const auto [w, h] = canvas.size();
    const int stride = w * 8;
    rgb.assign(std::size_t(stride) * h * 16, {});
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const auto cell = canvas.cells()[y * w + x];
            if (cell.background != Color{}) {
                auto* base = rgb.data() + std::size_t(y * 16) * stride + x * 8;
                for (int row = 0; row < 16; ++row)
                    std::fill_n(base + row * stride, 8, cell.background);
            }
            if (cell.glyph == ' ' || cell.glyph >= glyphs.size())
                continue;
            const auto& bits = glyphs[cell.glyph];
            for (int row = 0; row < 7; ++row) {
                auto* dest = rgb.data() + std::size_t(y * 16 + 1 + row * 2) * stride + x * 8 + 1;
                for (int col = 0; col < 5; ++col)
                    if (bits[row] & (16u >> col))
                        dest[col] = dest[col + stride] = cell.color;
            }
        }
}

fs::path destination(const fs::path& input, const fs::path& output, bool replace) {
    if (!fs::is_regular_file(input))
        throw std::runtime_error("Input video not found.");
    const auto dest = fs::absolute(output);
    auto ext = dest.extension().u8string();
    for (auto& c : ext)
        if (c >= u8'A' && c <= u8'Z')
            c += u8'a' - u8'A';
    if (ext != u8".mp4")
        throw std::runtime_error("Choose a file with the .mp4 extension.");
    if (fs::exists(dest)) {
        if (fs::equivalent(input, dest))
            throw std::runtime_error("Choose a different file from the input.");
        if (!replace || !fs::is_regular_file(dest))
            throw std::runtime_error("That path already exists. Choose a new file.");
    }
    return dest;
}

class MovieOutput {
    fs::path program_, dest_;
    StagingFile temp_;
    bool replace_;
    std::unique_ptr<FrameWriter> writer_;
    std::vector<Color> pixels_;

  public:
    MovieOutput(const fs::path& program, const fs::path& input, const fs::path& output, bool replace)
        : program_(program), dest_(destination(input, output, replace)), temp_(dest_.parent_path()),
          replace_(replace) {}
    void append(const Canvas& frame) {
        if (!writer_) {
            const Size raster{frame.size().w * 8, frame.size().h * 16};
#ifdef _WIN32
            if (program_.empty())
                writer_ = windowsWriter(temp_.file(), raster);
            else
#endif
                writer_ = std::make_unique<PipeWriter>(program_, temp_.file(), raster);
        }
        rasterize(frame, pixels_);
        writer_->write(pixels_);
    }
    void finish() {
        writer_->finish();
        writer_.reset();
        temp_.publish(dest_, replace_);
    }
};
}

bool exportVideo(const fs::path& program, const fs::path& input, const fs::path& output, RenderStyle style,
                 bool replace, const ExportProgress& progress) {
    MovieOutput movie(program, input, output, replace);
    Decoder decoder(program, input, {800, 720});
    Picture picture;
    Canvas cells;
    VideoRenderer renderer;
    Size grid{};
    std::uint64_t frames = 0;
    for (;;) {
        if (progress && !progress(frames))
            return false;
        if (!decoder.take(picture)) {
            if (decoder.finished())
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        if (!frames) {
            const double scale = 1280.0 / std::max(picture.size.w, picture.size.h);
            grid = {std::clamp(int(std::lround(picture.size.w * scale / 8)), 8, 160),
                    std::clamp(int(std::lround(picture.size.h * scale / 16)), 4, 80)};
        }
        cells.clear(grid);
        renderer.draw(cells, picture, 2.f, style, frames);
        movie.append(cells);
        ++frames;
    }
    if (decoder.failed() || !frames)
        throw std::runtime_error("Could not decode the video track.");
    movie.finish();
    return true;
}

bool exportOrbit(const fs::path& program, const fs::path& input, const fs::path& output,
                 const AsciiFrame& frozen, float aspect, OrbitPose pose, bool replace,
                 const ExportProgress& progress) {
    const auto [sw, sh] = frozen.size;
    if (sw < 1 || sh < 1)
        throw std::runtime_error("Pause on a video frame first.");
    MovieOutput movie(program, input, output, replace);
    const float scale = std::min({1.f, 160.f / sw, 160.f / (sh * aspect)});
    AsciiFrame clip;
    clip.size = {std::clamp(int(std::lround(sw * scale)), 8, 160),
                 std::clamp(int(std::lround(sh * aspect * scale / 2)), 4, 80)};
    clip.cells.reserve(clip.size.w * clip.size.h);
    clip.samples.reserve(clip.size.w * clip.size.h);
    for (int y = 0; y < clip.size.h; ++y)
        for (int x = 0; x < clip.size.w; ++x) {
            const int i = int((y + .5f) * sh / clip.size.h) * sw + int((x + .5f) * sw / clip.size.w);
            clip.cells.push_back(frozen.cells[i]);
            clip.samples.push_back(frozen.samples[i]);
        }
    OrbitLayers layers;
    layers.prepare(clip);
    if (!pose.tilted())
        pose = {18, -6};
    Canvas canvas;
    constexpr int duration = 2 * videoRate;
    for (int i = 0; i < duration; ++i) {
        if (progress && !progress(i))
            return false;
        const float turn = .5f - .5f * std::cos(2 * std::numbers::pi_v<float> * i / (duration - 1));
        canvas.clear(clip.size);
        layers.paint(canvas, clip, 0, 0, 2.f, turn * pose.yaw, turn * pose.pitch);
        movie.append(canvas);
    }
    movie.finish();
    return true;
}

}
