#pragma once

#include <fstream>
#include <mutex>
#include <string>

class Logger {
public:
    enum class Level { Info, Warning, Error };

    explicit Logger(const std::string& filePath);
    void log(Level level, const std::string& message);
    void info(const std::string& message);
    void warning(const std::string& message);
    void error(const std::string& message);

private:
    std::ofstream file_;
    std::mutex mutex_;
};
