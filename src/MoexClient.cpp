#include "MoexClient.h"

#include "HttpClient.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <stdexcept>
#include <vector>

#include <nlohmann/json.hpp>

namespace {
std::size_t columnIndex(const nlohmann::json& block, const std::string& name) {
    const auto columns = block.at("columns").get<std::vector<std::string>>();
    const auto it = std::find(columns.begin(), columns.end(), name);
    if (it == columns.end()) {
        throw std::runtime_error("MOEX response has no column: " + name);
    }
    return static_cast<std::size_t>(std::distance(columns.begin(), it));
}

double nullableNumber(const nlohmann::json& row, std::size_t index) {
    if (index >= row.size() || row[index].is_null()) {
        return 0.0;
    }
    return row[index].get<double>();
}

}

MoexClient::MoexClient(const HttpClient& httpClient)
    : httpClient_(httpClient) {}

Quote MoexClient::getQuote(const std::string& ticker) const {
    const std::string url =
        "https://iss.moex.com/iss/engines/stock/markets/shares/securities/" +
        ticker +
        ".json?iss.meta=off&iss.only=marketdata,securities"
        "&marketdata.columns=SECID,LAST,LASTTOPREVPRICE"
        "&securities.columns=SECID,PREVPRICE";

    const nlohmann::json json = nlohmann::json::parse(httpClient_.get(url));
    const auto& marketData = json.at("marketdata");
    const auto& rows = marketData.at("data");
    if (rows.empty()) {
        throw std::runtime_error("MOEX returned no market data for " + ticker);
    }

    const std::size_t lastIndex = columnIndex(marketData, "LAST");
    const std::size_t changeIndex = columnIndex(marketData, "LASTTOPREVPRICE");

    double lastPrice = 0.0;
    double changePercent = 0.0;
    for (const auto& row : rows) {
        const double candidate = nullableNumber(row, lastIndex);
        if (candidate > 0.0) {
            lastPrice = candidate;
            changePercent = nullableNumber(row, changeIndex);
            break;
        }
    }

    if (lastPrice <= 0.0) {
        throw std::runtime_error("No current LAST price for " + ticker);
    }

    if (std::abs(changePercent) < 1e-12) {
        const auto& securities = json.at("securities");
        const auto& securityRows = securities.at("data");
        if (!securityRows.empty()) {
            const double previous = nullableNumber(
                securityRows.front(), columnIndex(securities, "PREVPRICE"));
            if (previous > 0.0) {
                changePercent = ((lastPrice - previous) / previous) * 100.0;
            }
        }
    }

    return Quote{ticker, lastPrice, changePercent,
                 std::chrono::system_clock::now()};
}

std::vector<Quote> MoexClient::getAllMarketQuotes() const {
    std::map<std::string, Quote> quotesByTicker;
    const std::string url =
        "https://iss.moex.com/iss/engines/stock/markets/shares/"
        "securities.json?iss.meta=off&primary_board=1"
        "&iss.only=marketdata"
        "&marketdata.columns=SECID,LAST,MARKETPRICE,LASTTOPREVPRICE";
    const nlohmann::json json =
        nlohmann::json::parse(httpClient_.get(url));
    const auto& marketData = json.at("marketdata");
    const auto& rows = marketData.at("data");
    const std::size_t tickerIndex = columnIndex(marketData, "SECID");
    const std::size_t lastIndex = columnIndex(marketData, "LAST");
    const std::size_t marketPriceIndex =
        columnIndex(marketData, "MARKETPRICE");
    const std::size_t changeIndex =
        columnIndex(marketData, "LASTTOPREVPRICE");

    for (const auto& row : rows) {
        if (tickerIndex >= row.size() || row[tickerIndex].is_null()) {
            continue;
        }
        const std::string ticker = row[tickerIndex].get<std::string>();
        double price = nullableNumber(row, lastIndex);
        if (price <= 0.0) {
            price = nullableNumber(row, marketPriceIndex);
        }
        if (ticker.empty() || price <= 0.0) {
            continue;
        }

        quotesByTicker.try_emplace(
            ticker,
            Quote{ticker, price, nullableNumber(row, changeIndex),
                  std::chrono::system_clock::now()});
    }

    if (quotesByTicker.empty()) {
        throw std::runtime_error(
            "MOEX returned no prices from active share-market boards");
    }

    std::vector<Quote> result;
    result.reserve(quotesByTicker.size());
    for (auto& [ticker, quote] : quotesByTicker) {
        (void)ticker;
        result.push_back(std::move(quote));
    }
    return result;
}
