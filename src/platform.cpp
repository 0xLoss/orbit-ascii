#include "platform.hpp"

#include <array>
#include <cstdlib>
#include <optional>

#ifdef _WIN32
#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace orbit {

#ifdef _WIN32
namespace {
struct Apartment {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ~Apartment() {
        if (SUCCEEDED(hr))
            CoUninitialize();
    }
};
struct TaskString {
    PWSTR value{};
    ~TaskString() { CoTaskMemFree(value); }
};
Selection fileDialog(const fs::path& suggested) {
    const bool save = !suggested.empty();
    Apartment com;
    Microsoft::WRL::ComPtr<IFileDialog> dialog;
    if (FAILED(com.hr) || FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr,
                                                  CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return {Pick::unavailable};
    constexpr COMDLG_FILTERSPEC filters[] = {
        {L"Video files", L"*.mp4;*.mkv;*.mov;*.avi;*.webm;*.m4v;*.mpg;*.mpeg;*.wmv;*.ts;*.gif"},
        {L"All files", L"*.*"}};
    FILEOPENDIALOGOPTIONS options{};
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR |
                       (save ? FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST : FOS_FILEMUSTEXIST));
    constexpr COMDLG_FILTERSPEC mp4{L"MP4 video", L"*.mp4"};
    dialog->SetFileTypes(save ? 1 : 2, save ? &mp4 : filters);
    if (save) {
        dialog->SetDefaultExtension(L"mp4");
        dialog->SetFileName(suggested.filename().c_str());
        Microsoft::WRL::ComPtr<IShellItem> folder;
        if (SUCCEEDED(
                SHCreateItemFromParsingName(suggested.parent_path().c_str(), nullptr, IID_PPV_ARGS(&folder))))
            dialog->SetFolder(folder.Get());
    }
    dialog->SetTitle(save ? L"Export ASCII video" : L"Open video");
    dialog->SetOkButtonLabel(save ? L"Save" : L"Open");
    HWND owner = GetConsoleWindow();
    const auto hr = dialog->Show(IsWindowVisible(owner) ? owner : nullptr);
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        return {Pick::cancelled};
    Microsoft::WRL::ComPtr<IShellItem> item;
    TaskString path;
    if (FAILED(hr) || FAILED(dialog->GetResult(&item)) ||
        FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path.value)))
        return {Pick::unavailable};
    return {Pick::selected, path.value};
}
}

Selection pickVideo() {
    return fileDialog({});
}
Selection saveVideo(const fs::path& suggested) {
    return fileDialog(suggested);
}

fs::path settingsDirectory() {
    const DWORD length = GetEnvironmentVariableW(L"ORBIT_CONFIG_HOME", nullptr, 0);
    if (length) {
        std::wstring path(length, L'\0');
        const auto n = GetEnvironmentVariableW(L"ORBIT_CONFIG_HOME", path.data(), length);
        if (n && n < length) {
            path.resize(n);
            return path;
        }
    }
    TaskString path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path.value)))
        return fs::path(path.value) / L"OrbitAscii";
    return {};
}

bool openLink(const char* url) {
    const std::string_view text(url);
    const fs::path address(std::u8string(text.begin(), text.end()));
    return reinterpret_cast<INT_PTR>(
               ShellExecuteW(nullptr, L"open", address.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

fs::path ffmpegProgram() {
    std::wstring buf(32768, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n && n < buf.size()) {
        buf.resize(n);
        const auto local = fs::path(buf).parent_path() / L"ffmpeg.exe";
        std::error_code ec;
        if (fs::is_regular_file(local, ec))
            return local;
    }
    const DWORD len = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    if (!len)
        return {};
    std::wstring path(len, L'\0');
    const DWORD got = GetEnvironmentVariableW(L"PATH", path.data(), len);
    if (!got || got >= len)
        return {};
    buf.resize(32768);
    const DWORD found =
        SearchPathW(path.c_str(), L"ffmpeg.exe", nullptr, DWORD(buf.size()), buf.data(), nullptr);
    if (!found || found >= buf.size())
        return {};
    buf.resize(found);
    return buf;
}
#else
namespace {
struct CommandResult {
    int code;
    std::string output;
};
std::optional<CommandResult> capture(const fs::path& tool, const std::vector<fs::path>& args) {
    try {
        Process process(tool, args);
        std::string out;
        std::array<char, 1024> buf;
        while (auto n = process.read(buf)) {
            if (out.size() + n <= 65536)
                out.append(buf.data(), n);
        }
        if (!out.empty() && out.back() == '\n')
            out.pop_back();
        return CommandResult{process.wait(), std::move(out)};
    } catch (const std::system_error&) {
        return {};
    }
}
}

Selection pickVideo() {
#ifdef __APPLE__
    const auto r =
        capture("/usr/bin/osascript",
                {"-e", "try", "-e", "POSIX path of (choose file with prompt \"ORBIT / Open video\")", "-e",
                 "on error number -128", "-e", "return \"\"", "-e", "end try"});
    if (r && r->code == 0)
        return r->output.empty() ? Selection{Pick::cancelled} : Selection{Pick::selected, r->output};
#else
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY"))
        return {Pick::unavailable};
    for (const auto& tool : {"zenity", "kdialog"}) {
        auto r = tool == std::string_view("zenity")
                     ? capture(tool, {"--file-selection", "--title=ORBIT / Open video"})
                     : capture(tool, {"--getopenfilename", "."});
        if (r && r->code == 0 && !r->output.empty())
            return {Pick::selected, r->output};
        if (r && r->code == 1)
            return {Pick::cancelled};
    }
#endif
    return {Pick::unavailable};
}

Selection saveVideo(const fs::path& suggested) {
#ifdef __APPLE__
    const auto r = capture(
        "/usr/bin/osascript",
        {"-e", "on run argv", "-e", "try", "-e",
         "POSIX path of (choose file name with prompt \"Export ASCII video\" default name (item 1 of argv))",
         "-e", "on error number -128", "-e", "return \"\"", "-e", "end try", "-e", "end run",
         suggested.filename()});
    if (r && r->code == 0)
        return r->output.empty() ? Selection{Pick::cancelled} : Selection{Pick::selected, r->output};
#else
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY"))
        return {Pick::unavailable};
    for (const auto tool : {"zenity", "kdialog"}) {
        auto r =
            tool == std::string_view("zenity")
                ? capture(tool, {"--file-selection", "--save", "--confirm-overwrite",
                                 "--title=Export ASCII video", "--filename=" + suggested.string()})
                : capture(tool, {"--title", "Export ASCII video", "--getsavefilename", suggested, "*.mp4"});
        if (r && r->code == 0 && !r->output.empty())
            return {Pick::selected, r->output};
        if (r && r->code == 1)
            return {Pick::cancelled};
    }
#endif
    return {Pick::unavailable};
}

fs::path settingsDirectory() {
    if (const char* dir = std::getenv("ORBIT_CONFIG_HOME"); dir && *dir)
        return dir;
    const char* home = std::getenv("HOME");
#ifdef __APPLE__
    if (home)
        return fs::path(home) / "Library/Application Support/OrbitAscii";
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return fs::path(xdg) / "orbit-ascii";
    if (home)
        return fs::path(home) / ".config/orbit-ascii";
#endif
    return {};
}

bool openLink(const char* url) {
#ifdef __APPLE__
    const auto r = capture("open", {url});
#else
    const auto r = capture("xdg-open", {url});
#endif
    return r && r->code == 0;
}

fs::path ffmpegProgram() {
    std::error_code ec;
#ifdef __APPLE__
    std::uint32_t n = 0;
    _NSGetExecutablePath(nullptr, &n);
    std::string buf(n, '\0');
    if (_NSGetExecutablePath(buf.data(), &n) != 0)
        return "ffmpeg";
    auto exe = fs::canonical(buf.c_str(), ec);
#else
    auto exe = fs::read_symlink("/proc/self/exe", ec);
#endif
    auto local = exe.parent_path() / "ffmpeg";
    if (!ec && fs::is_regular_file(local, ec))
        return local;
    return "ffmpeg";
}
#endif

}
