#include "Logger.h"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
std::string levelName(Logger::Level level) {
    switch (level) {
    case Logger::Level::Info:
        return "INFO";
    case Logger::Level::Warning:
        return "WARN";
    case Logger::Level::Error:
        return "ERROR";
    }
    return "UNKNOWN";
}
}

Logger::Logger(const std::string& filePath)
    : file_(filePath, std::ios::app) {
    if (!file_) {
        throw std::runtime_error("Cannot open log file: " + filePath);
    }
}

void Logger::log(Level level, const std::string& message) {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm localTime{};
#ifdef _WIN32
    localtime_s(&localTime, &time);
#else
    localtime_r(&time, &localTime);
#endif

    std::lock_guard<std::mutex> lock(mutex_);
    file_ << std::put_time(&localTime, "%Y-%m-%d %H:%M:%S")
          << " [" << levelName(level) << "] " << message << '\n';
    file_.flush();

    if (level == Level::Error) {
        std::cerr << message << '\n';
    }
}

void Logger::info(const std::string& message) {
    log(Level::Info, message);
}

void Logger::warning(const std::string& message) {
    log(Level::Warning, message);
}

void Logger::error(const std::string& message) {
    log(Level::Error, message);
}
