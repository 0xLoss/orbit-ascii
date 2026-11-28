#include "export.hpp"
#include "media.hpp"

#include <array>
#include <chrono>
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

using Glyph = std::array<unsigned, 7>;
constexpr Glyph glyph(char32_t c) {
    switch (c) {
    case '.':
        return {0, 0, 0, 0, 0, 4, 4};
    case ',':
        return {0, 0, 0, 0, 0, 4, 8};
    case ':':
        return {0, 4, 4, 0, 4, 4, 0};
    case ';':
        return {0, 4, 4, 0, 4, 4, 8};
    case '!':
        return {4, 4, 4, 4, 4, 0, 4};
    case 'i':
        return {4, 0, 12, 4, 4, 4, 14};
    case '+':
        return {0, 4, 4, 31, 4, 4, 0};
    case '*':
        return {0, 21, 14, 31, 14, 21, 0};
    case 'o':
        return {0, 0, 14, 17, 17, 17, 14};
    case 'x':
        return {0, 0, 17, 10, 4, 10, 17};
    case '%':
        return {25, 26, 2, 4, 8, 11, 19};
    case '#':
        return {10, 10, 31, 10, 31, 10, 10};
    case '@':
        return {14, 17, 23, 21, 23, 16, 15};
    case '|':
        return {4, 4, 4, 4, 4, 4, 4};
    case '-':
        return {0, 0, 0, 31, 0, 0, 0};
    case '/':
        return {1, 1, 2, 4, 8, 16, 16};
    case '\\':
        return {16, 16, 8, 4, 2, 1, 1};
    default:
        return {};
    }
}

void rasterize(const Canvas& canvas, std::vector<Color>& rgb) {
    const auto [w, h] = canvas.size();
    const int stride = w * 8;
    rgb.assign(std::size_t(stride) * h * 16, {});
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const auto cell = canvas.cells()[y * w + x];
            if (cell.glyph == ' ')
                continue;
            const auto bits = glyph(cell.glyph);
            for (int row = 0; row < 7; ++row) {
                auto* dest = rgb.data() + std::size_t(y * 16 + 1 + row * 2) * stride + x * 8 + 1;
                for (int col = 0; col < 5; ++col)
                    if (bits[row] & (16u >> col))
                        dest[col] = dest[col + stride] = cell.color;
            }
        }
}

}

bool exportVideo(const fs::path& program, const fs::path& input, const fs::path& output, Mode mode,
                 bool replace, const ExportProgress& progress) {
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
    StagingFile temp(dest.parent_path());
    Decoder decoder(program, input, {640, 640});
    Picture picture;
    Canvas cells;
    VideoRenderer renderer;
    std::vector<Color> pixels;
    std::unique_ptr<FrameWriter> writer;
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
        if (!writer) {
            const double scale = 1280.0 / std::max(picture.size.w, picture.size.h);
            grid = {std::clamp(int(std::lround(picture.size.w * scale / 8)), 8, 160),
                    std::clamp(int(std::lround(picture.size.h * scale / 16)), 4, 80)};
            const Size raster{8 * grid.w, 16 * grid.h};
#ifdef _WIN32
            if (program.empty())
                writer = windowsWriter(temp.file(), raster);
            else
#endif
                writer = std::make_unique<PipeWriter>(program, temp.file(), raster);
        }
        cells.clear(grid);
        renderer.draw(cells, picture, 2.f, mode);
        rasterize(cells, pixels);
        writer->write(pixels);
        ++frames;
    }
    if (decoder.failed() || !frames)
        throw std::runtime_error("Could not decode the video track.");
    writer->finish();
    writer.reset();
    temp.publish(dest, replace);
    return true;
}

}
