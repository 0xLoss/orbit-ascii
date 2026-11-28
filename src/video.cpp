#include "video.hpp"
#include "media.hpp"

#include <array>
#include <charconv>
#include <cstring>
#include <stdexcept>

namespace orbit {
namespace {

std::vector<fs::path> arguments(const fs::path& file, Size budget) {
    const auto w = std::to_string(std::clamp(budget.w, 96, 1280)),
               h = std::to_string(std::clamp(budget.h, 72, 720));
    const std::string filter = "fps=" + std::to_string(videoRate) + ",scale='max(1,min(" + w + ",round(" + h +
                               "*dar)))':'max(1,min(" + h + ",round(" + w + "/dar)))':flags=area,setsar=1";
    return {"-nostdin",
            "-hide_banner",
            "-loglevel",
            "error",
            "-filter_threads",
            "1",
            "-i",
            fs::absolute(file),
            "-map",
            "0:V:0",
            "-an",
            "-sn",
            "-dn",
            "-vf",
            filter,
            "-c:v",
            "ppm",
            "-threads",
            "1",
            "-f",
            "image2pipe",
            "pipe:1"};
}

class FrameStream final : public FrameReader {
  public:
    explicit FrameStream(Process& pipe) : pipe_(pipe) {}
    bool next(Picture& frame) override {
        if (!refill())
            return false;
        if (word() != "P6")
            throw std::runtime_error("Invalid frame header");
        const int w = integer(), h = integer();
        if (w < 1 || w > 1280 || h < 1 || h > 720 || integer() != 255)
            throw std::runtime_error("Invalid frame dimensions");
        frame.size = {w, h};
        frame.pixels.resize(static_cast<std::size_t>(w) * h);
        static_assert(sizeof(Color) == 3);
        std::span<char> out(reinterpret_cast<char*>(frame.pixels.data()), frame.pixels.size() * 3);
        const auto cached = std::min(end_ - pos_, out.size());
        std::memcpy(out.data(), bytes_.data() + pos_, cached);
        pos_ += cached;
        out = out.subspan(cached);
        while (!out.empty()) {
            const auto n = pipe_.read(out);
            if (!n)
                throw std::runtime_error("Incomplete frame");
            out = out.subspan(n);
        }
        return true;
    }

  private:
    bool refill() {
        if (pos_ == end_) {
            pos_ = 0;
            end_ = pipe_.read(bytes_);
        }
        return pos_ != end_;
    }
    std::string_view word() {
        std::size_t count = 0;
        while (refill()) {
            const char c = bytes_[pos_++];
            if (c == '\n' || c == ' ' || c == '\t') {
                if (count)
                    return {token_.data(), count};
                continue;
            }
            if (count == token_.size())
                break;
            token_[count++] = c;
        }
        throw std::runtime_error("Incomplete frame header");
    }
    int integer() {
        const auto s = word();
        int n{};
        const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
        return ec == std::errc{} && end == s.data() + s.size() ? n : -1;
    }
    Process& pipe_;
    std::array<char, 8192> bytes_{};
    std::array<char, 16> token_{};
    std::size_t pos_{}, end_{};
};

float luminance(Color c) {
    return (.2126f * c.r + .7152f * c.g + .0722f * c.b);
}

}

Decoder::Decoder(const fs::path& program, const fs::path& file, Size budget)
    : file_(file), budget_(budget),
      process_(program.empty() ? nullptr : std::make_unique<Process>(program, arguments(file, budget))),
      worker_(&Decoder::decode, this) {
}

Decoder::~Decoder() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    space_.notify_one();
    if (process_)
        process_->terminate();
    worker_.join();
}

void Decoder::decode() {
    bool broken = false;
    try {
        std::unique_ptr<FrameReader> stream;
        if (process_)
            stream = std::make_unique<FrameStream>(*process_);
#ifdef _WIN32
        else
            stream = windowsReader(file_, budget_);
#else
        else
            throw std::runtime_error("FFmpeg not found");
#endif
        for (;;) {
            Picture frame;
            {
                std::unique_lock lock(mutex_);
                space_.wait(lock, [&] { return stopping_ || ready_.size() < 3; });
                if (stopping_)
                    break;
                if (!pool_.empty()) {
                    frame = std::move(pool_.back());
                    pool_.pop_back();
                }
            }
            if (!stream->next(frame))
                break;
            std::lock_guard lock(mutex_);
            ready_.push_back(std::move(frame));
        }
    } catch (const std::exception&) {
        broken = true;
    }
    std::lock_guard lock(mutex_);
    broken_ = broken;
    ended_ = true;
}

bool Decoder::take(Picture& frame) {
    std::lock_guard lock(mutex_);
    if (ready_.empty())
        return false;
    if (frame.pixels.capacity())
        pool_.push_back(std::move(frame));
    frame = std::move(ready_.front());
    ready_.pop_front();
    space_.notify_one();
    return true;
}
bool Decoder::finished() {
    std::lock_guard lock(mutex_);
    return ended_ && ready_.empty();
}
bool Decoder::failed() {
    {
        std::lock_guard lock(mutex_);
        if (broken_)
            return true;
    }
    return process_ && process_->wait() != 0;
}

void VideoRenderer::draw(Canvas& canvas, const Picture& frame, float aspect, Mode mode, int footerRows) {
    const auto [sw, sh] = frame.size;
    const auto [cw, ch] = canvas.size();
    if (!sw || !sh || cw < 1 || ch <= footerRows)
        return;
    const float fit = std::min(float(cw) / sw, float(ch - footerRows) * aspect / sh);
    const int w = std::clamp(int(std::lround(sw * fit)), 1, cw),
              h = std::clamp(int(std::lround(sh * fit / aspect)), 1, ch - footerRows);
    const int left = (cw - w) / 2, top = (ch - footerRows - h) / 2;
    if (mode == Mode::edges) {
        samples_.resize(w * h);
        luma_.resize(w * h);
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float u = std::clamp((x + .5f) * sw / w - .5f, 0.f, float(sw - 1));
            const float v = std::clamp((y + .5f) * sh / h - .5f, 0.f, float(sh - 1));
            const int x0 = int(u), x1 = std::min(x0 + 1, sw - 1), y0 = int(v), y1 = std::min(y0 + 1, sh - 1);
            const auto* a = frame.pixels.data() + y0 * sw;
            const auto* b = frame.pixels.data() + y1 * sw;
            const Color c = mix(mix(a[x0], a[x1], u - x0), mix(b[x0], b[x1], u - x0), v - y0);
            const float l = luminance(c);
            if (mode == Mode::full)
                canvas.put(left + x, top + y, density(std::sqrt(l / 255.f)), c);
            else {
                samples_[y * w + x] = c;
                luma_[y * w + x] = l;
            }
        }
    if (mode != Mode::edges)
        return;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int u = std::max(0, x - 1), v = std::min(w - 1, x + 1);
            const auto* a = luma_.data() + std::max(0, y - 1) * w;
            const auto* b = luma_.data() + y * w;
            const auto* c = luma_.data() + std::min(h - 1, y + 1) * w;
            const float dx = (a[v] - a[u]) + 2 * (b[v] - b[u]) + (c[v] - c[u]);
            const float dy = ((c[u] - a[u]) + 2 * (c[x] - a[x]) + (c[v] - a[v])) / aspect;
            const float ax = std::abs(dx), ay = std::abs(dy);
            if (ax + ay < 74.f)
                continue;
            const char glyph = ax > ay * 2.414f ? '|' : ay > ax * 2.414f ? '-' : dx * dy > 0 ? '/' : '\\';
            const Color color = mix(samples_[y * w + x], frost, .19f + .22f * std::min(1.f, (ax + ay) / 840));
            canvas.put(left + x, top + y, glyph, color);
        }
}

}
