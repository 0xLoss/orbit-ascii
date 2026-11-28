#include "media.hpp"

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>
#include <wrl/client.h>

#include <stdexcept>
#include <utility>

namespace orbit {
namespace {
using Microsoft::WRL::ComPtr;
constexpr LONGLONG second = 10'000'000;
constexpr DWORD videoStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);

void mediaCheck(HRESULT hr) {
    if (FAILED(hr))
        throw std::runtime_error("Windows media codec unavailable");
}

struct Runtime {
    HRESULT com;
    Runtime() : com(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {
        if (com != RPC_E_CHANGED_MODE)
            mediaCheck(com);
        try {
            for (auto dll : {L"mfplat.dll", L"mfreadwrite.dll"}) {
                auto lib = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                if (!lib)
                    throw std::runtime_error("Windows Media Feature Pack is missing");
                FreeLibrary(lib);
            }
            mediaCheck(MFStartup(MF_VERSION));
        } catch (...) {
            if (SUCCEEDED(com))
                CoUninitialize();
            throw;
        }
    }
    ~Runtime() {
        MFShutdown();
        if (SUCCEEDED(com))
            CoUninitialize();
    }
};

ComPtr<IMFMediaType> videoType(GUID subtype) {
    ComPtr<IMFMediaType> m;
    mediaCheck(MFCreateMediaType(&m));
    mediaCheck(m->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
    mediaCheck(m->SetGUID(MF_MT_SUBTYPE, subtype));
    return m;
}

struct Stamp {
    Picture picture;
    LONGLONG time{}, duration{};
};

class Reader final : public FrameReader {
    Runtime runtime_;
    ComPtr<IMFSourceReader> reader_;
    Size budget_, source_{}, visible_{}, scaled_{};
    int left_{}, top_{};
    LONG stride_{};
    UINT32 rotation_{};
    LONGLONG nominal_{second / videoRate}, origin_{}, index_{};
    Stamp current_, next_;
    bool pending_{};

    void format() {
        ComPtr<IMFMediaType> m;
        mediaCheck(reader_->GetCurrentMediaType(videoStream, &m));
        UINT32 w{}, h{}, a = 1, b = 1;
        mediaCheck(MFGetAttributeSize(m.Get(), MF_MT_FRAME_SIZE, &w, &h));
        if (!w || !h || w > 32768 || h > 32768)
            throw std::runtime_error("Invalid video dimensions");
        source_ = {int(w), int(h)};
        LONG fallback{};
        mediaCheck(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1, w, &fallback));
        stride_ = LONG(MFGetAttributeUINT32(m.Get(), MF_MT_DEFAULT_STRIDE, UINT32(fallback)));
        if (FAILED(MFGetAttributeRatio(m.Get(), MF_MT_PIXEL_ASPECT_RATIO, &a, &b)) || !a || !b)
            a = b = 1;
        visible_ = source_;
        left_ = top_ = 0;
        ComPtr<IMFMediaType> original;
        if (SUCCEEDED(reader_->GetNativeMediaType(videoStream, 0, &original))) {
            UINT32 nw{}, nh{};
            if (SUCCEEDED(MFGetAttributeSize(original.Get(), MF_MT_FRAME_SIZE, &nw, &nh)) && nw && nh &&
                nw <= w && nh <= h)
                visible_ = {int(nw), int(nh)};
        }
        for (const auto& key : {MF_MT_MINIMUM_DISPLAY_APERTURE, MF_MT_GEOMETRIC_APERTURE}) {
            MFVideoArea area{};
            if (FAILED(m->GetBlob(key, reinterpret_cast<BYTE*>(&area), sizeof(area), nullptr)))
                continue;
            const int x = area.OffsetX.value, y = area.OffsetY.value;
            if (x >= 0 && y >= 0 && area.Area.cx > 0 && area.Area.cy > 0 && area.Area.cx <= source_.w - x &&
                area.Area.cy <= source_.h - y) {
                left_ = x;
                top_ = y;
                visible_ = {int(area.Area.cx), int(area.Area.cy)};
                break;
            }
        }
        double width = double(visible_.w) * a / b, height = visible_.h;
        rotation_ = MFGetAttributeUINT32(m.Get(), MF_MT_VIDEO_ROTATION, 0);
        if (rotation_ == 90 || rotation_ == 270)
            std::swap(width, height);
        const double k = std::min(budget_.w / width, budget_.h / height);
        scaled_ = {std::max(1, int(std::lround(width * k))), std::max(1, int(std::lround(height * k)))};
        if (SUCCEEDED(MFGetAttributeRatio(m.Get(), MF_MT_FRAME_RATE, &a, &b)) && a && b)
            nominal_ = std::max<LONGLONG>(1, second * b / a);
    }

    void convert(const BYTE* top, LONG stride, Picture& p) const {
        p.size = scaled_;
        p.pixels.resize(std::size_t(scaled_.w) * scaled_.h);
        for (int y = 0; y < scaled_.h; ++y)
            for (int x = 0; x < scaled_.w; ++x) {
                double u = (x + .5) / scaled_.w, v = (y + .5) / scaled_.h;
                switch (rotation_) {
                case 90:
                    std::swap(u, v);
                    v = 1 - v;
                    break;
                case 180:
                    u = 1 - u;
                    v = 1 - v;
                    break;
                case 270:
                    std::swap(u, v);
                    u = 1 - u;
                    break;
                }
                const auto* px = top + std::ptrdiff_t(top_ + int(v * visible_.h)) * stride +
                                 (left_ + int(u * visible_.w)) * 4;
                p.pixels[y * scaled_.w + x] = {px[2], px[1], px[0]};
            }
    }

    bool read(Stamp& s) {
        for (;;) {
            ComPtr<IMFSample> sample;
            DWORD flags{};
            mediaCheck(reader_->ReadSample(videoStream, 0, nullptr, &flags, &s.time, &sample));
            if (flags & MF_SOURCE_READERF_ERROR)
                throw std::runtime_error("Video decode failed");
            if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)
                format();
            if (!sample) {
                if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
                    return false;
                continue;
            }
            if (FAILED(sample->GetSampleDuration(&s.duration)) || s.duration <= 0)
                s.duration = nominal_;
            ComPtr<IMFMediaBuffer> buf;
            mediaCheck(sample->ConvertToContiguousBuffer(&buf));
            ComPtr<IMF2DBuffer> surface;
            BYTE* data{};
            LONG pitch{};
            if (SUCCEEDED(buf.As(&surface)) && SUCCEEDED(surface->Lock2D(&data, &pitch))) {
                try {
                    convert(data, pitch, s.picture);
                } catch (...) {
                    surface->Unlock2D();
                    throw;
                }
                mediaCheck(surface->Unlock2D());
            } else {
                DWORD bytes{};
                mediaCheck(buf->Lock(&data, nullptr, &bytes));
                try {
                    if (std::abs(std::int64_t(stride_)) * source_.h > bytes)
                        throw std::runtime_error("Short video buffer");
                    if (stride_ < 0)
                        data -= std::ptrdiff_t(source_.h - 1) * stride_;
                    convert(data, stride_, s.picture);
                } catch (...) {
                    buf->Unlock();
                    throw;
                }
                mediaCheck(buf->Unlock());
            }
            return true;
        }
    }

  public:
    Reader(const fs::path& file, Size budget)
        : budget_{std::clamp(budget.w, 96, 1280), std::clamp(budget.h, 72, 720)} {
        ComPtr<IMFAttributes> attrs;
        mediaCheck(MFCreateAttributes(&attrs, 1));
        mediaCheck(attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE));
        mediaCheck(MFCreateSourceReaderFromURL(fs::absolute(file).c_str(), attrs.Get(), &reader_));
        mediaCheck(reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE));
        mediaCheck(reader_->SetStreamSelection(videoStream, TRUE));
        auto rgb = videoType(MFVideoFormat_RGB32);
        mediaCheck(reader_->SetCurrentMediaType(videoStream, nullptr, rgb.Get()));
        format();
    }
    bool next(Picture& p) override {
        if (index_ == 0) {
            if (!read(current_))
                return false;
            origin_ = current_.time;
            pending_ = read(next_);
        }
        const auto stamp = origin_ + index_ * second / videoRate;
        while (pending_ && next_.time <= stamp) {
            std::swap(current_, next_);
            pending_ = read(next_);
        }
        if (!pending_ && stamp >= current_.time + current_.duration)
            return false;
        ++index_;
        p = current_.picture;
        return true;
    }
};

class Writer final : public FrameWriter {
    Runtime runtime_;
    ComPtr<IMFSinkWriter> sink_;
    Size size_;
    DWORD stream_{};
    LONGLONG count_{};
    ComPtr<IMFMediaType> type(GUID subtype) const {
        auto m = videoType(subtype);
        mediaCheck(MFSetAttributeSize(m.Get(), MF_MT_FRAME_SIZE, size_.w, size_.h));
        mediaCheck(MFSetAttributeRatio(m.Get(), MF_MT_FRAME_RATE, videoRate, 1));
        mediaCheck(MFSetAttributeRatio(m.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1));
        mediaCheck(m->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive));
        mediaCheck(m->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT601));
        return m;
    }

  public:
    Writer(const fs::path& file, Size size) : size_(size) {
        mediaCheck(MFCreateSinkWriterFromURL(file.c_str(), nullptr, nullptr, &sink_));
        auto h264 = type(MFVideoFormat_H264);
        mediaCheck(
            h264->SetUINT32(MF_MT_AVG_BITRATE, std::clamp(size.w * size.h * 12, 1'000'000, 15'000'000)));
        mediaCheck(sink_->AddStream(h264.Get(), &stream_));
        auto nv12 = type(MFVideoFormat_NV12);
        mediaCheck(sink_->SetInputMediaType(stream_, nv12.Get(), nullptr));
        mediaCheck(sink_->BeginWriting());
    }
    void write(std::span<const Color> pixels) override {
        const auto [w, h] = size_;
        const DWORD length = w * h * 3 / 2;
        ComPtr<IMFMediaBuffer> buf;
        mediaCheck(MFCreateMemoryBuffer(length, &buf));
        BYTE* data{};
        mediaCheck(buf->Lock(&data, nullptr, nullptr));
        for (int y = 0; y < h; y += 2)
            for (int x = 0; x < w; x += 2) {
                int r = 0, g = 0, b = 0;
                for (int yy = 0; yy < 2; ++yy)
                    for (int xx = 0; xx < 2; ++xx) {
                        const int i = (y + yy) * w + x + xx;
                        const Color c = pixels[i];
                        data[i] = BYTE(16 + ((66 * c.r + 129 * c.g + 25 * c.b + 128) >> 8));
                        r += c.r;
                        g += c.g;
                        b += c.b;
                    }
                auto* uv = data + w * h + y / 2 * w + x;
                uv[0] = BYTE(128 + ((-38 * r - 74 * g + 112 * b + 512) >> 10));
                uv[1] = BYTE(128 + ((112 * r - 94 * g - 18 * b + 512) >> 10));
            }
        mediaCheck(buf->Unlock());
        mediaCheck(buf->SetCurrentLength(length));
        ComPtr<IMFSample> sample;
        mediaCheck(MFCreateSample(&sample));
        mediaCheck(sample->AddBuffer(buf.Get()));
        const auto start = count_ * second / videoRate, end = (count_ + 1) * second / videoRate;
        mediaCheck(sample->SetSampleTime(start));
        mediaCheck(sample->SetSampleDuration(end - start));
        mediaCheck(sink_->WriteSample(stream_, sample.Get()));
        ++count_;
    }
    void finish() override { mediaCheck(sink_->Finalize()); }
};
}

std::unique_ptr<FrameReader> windowsReader(const fs::path& path, Size budget) {
    return std::make_unique<Reader>(path, budget);
}
std::unique_ptr<FrameWriter> windowsWriter(const fs::path& path, Size size) {
    return std::make_unique<Writer>(path, size);
}
}
