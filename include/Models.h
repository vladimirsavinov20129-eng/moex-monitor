#pragma once

#include <chrono>
#include <string>
#include <vector>

struct Quote {
    std::string ticker;
    double lastPrice = 0.0;
    double changePercent = 0.0;
    std::chrono::system_clock::time_point timestamp;
};

struct NewsItem {
    std::string title;
    std::string link;
    std::string pubDate;
    std::string source;
    std::string description;
};

struct Alert {
    std::string ticker;
    double oldPrice = 0.0;
    double newPrice = 0.0;
    double changePercent = 0.0;
    std::vector<NewsItem> relatedNews;
};
