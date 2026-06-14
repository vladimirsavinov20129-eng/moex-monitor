#pragma once

#include "Models.h"

#include <map>
#include <string>
#include <vector>

class HttpClient;
class Logger;

class NewsFetcher {
public:
    NewsFetcher(const HttpClient& httpClient, Logger& logger,
                std::vector<std::string> sources);

    std::vector<NewsItem> getLatestNews() const;
    static std::vector<NewsItem> findRelated(
        const std::string& ticker,
        const std::map<std::string, std::vector<std::string>>& keywords,
        const std::vector<NewsItem>& news,
        std::size_t limit = 3);

private:
    const HttpClient& httpClient_;
    Logger& logger_;
    std::vector<std::string> sources_;
};
