#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>

class Logger {
public:
    enum class Level { Error = 0, Info = 1, Debug = 2 };
    using Sink = std::function<void(const std::string&)>;
    void open(const std::filesystem::path& path, Level minLevel);
    void setSink(Sink sink);
    void log(Level level, const std::string& message);
private:
    void rotate();
    std::mutex mutex_;
    std::filesystem::path path_;
    std::uintmax_t written_ = 0;
    std::ofstream file_;
    Sink sink_;
    Level minLevel_ = Level::Info;
};
