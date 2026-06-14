#include "PriceStore.h"

#include "Logger.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

PriceStore::PriceStore(std::string filePath, Logger& logger)
    : filePath_(std::move(filePath)), logger_(logger) {}

void PriceStore::load() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ifstream input(filePath_);
    if (!input) {
        logger_.info("No previous price state found; starting fresh");
        return;
    }

    try {
        nlohmann::json json;
        input >> json;
        prices_ = json.get<std::map<std::string, double>>();
        logger_.info("Loaded price state from " + filePath_);
    } catch (const std::exception& error) {
        logger_.warning("Ignoring invalid price state: " + std::string(error.what()));
        prices_.clear();
    }
}

std::optional<double> PriceStore::get(const std::string& ticker) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = prices_.find(ticker);
    if (it == prices_.end()) {
        return std::nullopt;
    }
    return it->second;
}

void PriceStore::set(const std::string& ticker, double price) {
    std::lock_guard<std::mutex> lock(mutex_);
    prices_[ticker] = price;
}

void PriceStore::save() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::filesystem::path target(filePath_);
    const std::filesystem::path temporary = target.string() + ".tmp";

    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) {
            throw std::runtime_error("Cannot write price state: " + temporary.string());
        }
        output << nlohmann::json(prices_).dump(2) << '\n';
    }

    std::error_code error;
    std::filesystem::rename(temporary, target, error);
    if (error) {
        std::filesystem::remove(target, error);
        error.clear();
        std::filesystem::rename(temporary, target, error);
    }
    if (error) {
        throw std::runtime_error("Cannot replace price state: " + error.message());
    }
}
