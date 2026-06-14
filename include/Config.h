#pragma once

#include <map>
#include <string>
#include <vector>

struct RetryConfig {
    int maxAttempts = 3;
    int initialBackoffMs = 500;
};

struct Config {
    std::vector<std::string> tickers;
    bool monitorAllMarket = false;
    double alertThresholdPercent = 1.0;
    int pollIntervalSeconds = 60;
    int newsPollIntervalSeconds = 300;
    std::vector<std::string> newsSources;
    std::map<std::string, std::vector<std::string>> keywords;
    std::string stateFile = "prices.json";
    std::string logFile = "log.txt";
    RetryConfig retry;

    static Config load(const std::string& path);
};
