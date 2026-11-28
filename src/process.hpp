#pragma once

#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace orbit {

namespace fs = std::filesystem;
enum class PipeMode { read, write };

class Process {
  public:
    Process(const fs::path& program, const std::vector<fs::path>& arguments, PipeMode mode = PipeMode::read);
    ~Process();
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    std::size_t read(std::span<char> buffer);
    bool write(std::span<const std::byte> buffer);
    void closePipe();
    void terminate();
    int wait();

  private:
    struct Native;
    std::unique_ptr<Native> native_;
    int status_{-1};
};

}
