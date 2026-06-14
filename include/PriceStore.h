#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <string>

class Logger;

class PriceStore {
public:
    PriceStore(std::string filePath, Logger& logger);

    void load();
    std::optional<double> get(const std::string& ticker) const;
    void set(const std::string& ticker, double price);
    void save() const;

private:
    std::string filePath_;
    Logger& logger_;
    mutable std::mutex mutex_;
    std::map<std::string, double> prices_;
};
