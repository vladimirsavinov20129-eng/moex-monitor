#pragma once

#include "Models.h"

#include <string>
#include <vector>

class HttpClient;

class MoexClient {
public:
    explicit MoexClient(const HttpClient& httpClient);
    Quote getQuote(const std::string& ticker) const;
    std::vector<Quote> getAllMarketQuotes() const;

private:
    const HttpClient& httpClient_;
};
