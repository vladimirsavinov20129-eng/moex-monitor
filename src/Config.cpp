#include "Config.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

namespace {
std::string uppercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    return value;
}
}

Config Config::load(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("Cannot open configuration file: " + path);
    }

    nlohmann::json json;
    input >> json;

    Config config;
    config.tickers = json.value("tickers", std::vector<std::string>{});
    config.monitorAllMarket = json.value("monitor_all_market", false);
    config.alertThresholdPercent = json.value("alert_threshold_percent", 1.0);
    config.pollIntervalSeconds = json.value("poll_interval_seconds", 60);
    config.newsPollIntervalSeconds = json.value(
        "news_poll_interval_seconds", std::max(60, config.pollIntervalSeconds));
    config.newsSources = json.value("news_sources", std::vector<std::string>{});
    config.keywords = json.value(
        "keywords", std::map<std::string, std::vector<std::string>>{});
    config.stateFile = json.value("state_file", "prices.json");
    config.logFile = json.value("log_file", "log.txt");

    if (json.contains("retry")) {
        const auto& retry = json.at("retry");
        config.retry.maxAttempts = retry.value("max_attempts", 3);
        config.retry.initialBackoffMs = retry.value("initial_backoff_ms", 500);
    }

    if (!config.monitorAllMarket && config.tickers.empty()) {
        throw std::runtime_error(
            "Configuration must contain tickers or enable monitor_all_market");
    }
    if (config.alertThresholdPercent <= 0.0) {
        throw std::runtime_error("alert_threshold_percent must be positive");
    }
    if (config.pollIntervalSeconds <= 0 || config.newsPollIntervalSeconds <= 0) {
        throw std::runtime_error("Polling intervals must be positive");
    }
    if (config.retry.maxAttempts <= 0 || config.retry.initialBackoffMs < 0) {
        throw std::runtime_error("Retry settings are invalid");
    }

    for (auto& ticker : config.tickers) {
        ticker = uppercase(ticker);
    }

    std::map<std::string, std::vector<std::string>> normalizedKeywords;
    for (auto& [ticker, words] : config.keywords) {
        normalizedKeywords[uppercase(ticker)] = std::move(words);
    }
    config.keywords = std::move(normalizedKeywords);

    return config;
}
