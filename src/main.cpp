#include "BlockingQueue.h"
#include "Config.h"
#include "HttpClient.h"
#include "Logger.h"
#include "Models.h"
#include "MoexClient.h"
#include "NewsFetcher.h"
#include "Notifier.h"
#include "PriceStore.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <exception>
#include <iostream>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace {
std::atomic_bool running{true};

void requestShutdown() {
    running.store(false);
}

void signalHandler(int) {
    requestShutdown();
}

#ifdef _WIN32
BOOL WINAPI consoleControlHandler(DWORD controlType) {
    if (controlType == CTRL_C_EVENT || controlType == CTRL_BREAK_EVENT ||
        controlType == CTRL_CLOSE_EVENT || controlType == CTRL_SHUTDOWN_EVENT) {
        requestShutdown();
        return TRUE;
    }
    return FALSE;
}
#endif

bool interruptibleSleep(int seconds) {
    for (int elapsed = 0; elapsed < seconds && running.load(); ++elapsed) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    return running.load();
}

double percentageChange(double oldPrice, double newPrice) {
    return oldPrice == 0.0 ? 0.0 : ((newPrice - oldPrice) / oldPrice) * 100.0;
}
}

int main(int argc, char* argv[]) {
    const std::string configPath = argc > 1 ? argv[1] : "config.json";

    try {
        const Config config = Config::load(configPath);
        Logger logger(config.logFile);
        logger.info("MOEX Monitor starting with config " + configPath);

        std::signal(SIGINT, signalHandler);
        std::signal(SIGTERM, signalHandler);
#ifdef _WIN32
        SetConsoleCtrlHandler(consoleControlHandler, TRUE);
        SetConsoleOutputCP(CP_UTF8);
#endif

        HttpClient httpClient(logger, config.retry);
        MoexClient moexClient(httpClient);
        NewsFetcher newsFetcher(httpClient, logger, config.newsSources);
        PriceStore priceStore(config.stateFile, logger);
        priceStore.load();
        std::unique_ptr<INotifier> notifier = createNotifier(logger);

        std::vector<NewsItem> latestNews;
        std::shared_mutex newsMutex;
        BlockingQueue<Alert> alerts;

        std::thread newsThread([&] {
            logger.info("News worker started");
            while (running.load()) {
                try {
                    std::vector<NewsItem> fetched = newsFetcher.getLatestNews();
                    {
                        std::unique_lock<std::shared_mutex> lock(newsMutex);
                        latestNews = std::move(fetched);
                    }
                    logger.info("News snapshot updated");
                } catch (const std::exception& error) {
                    logger.error("News worker error: " + std::string(error.what()));
                }
                if (!interruptibleSleep(config.newsPollIntervalSeconds)) {
                    break;
                }
            }
            logger.info("News worker stopped");
        });

        std::thread priceThread([&] {
            logger.info("Price worker started");
            const auto processQuote = [&](const Quote& quote) {
                const auto previous = priceStore.get(quote.ticker);
                if (previous.has_value() && *previous > 0.0) {
                    const double change =
                        percentageChange(*previous, quote.lastPrice);
                    if (std::abs(change) >= config.alertThresholdPercent) {
                        std::vector<NewsItem> newsSnapshot;
                        {
                            std::shared_lock<std::shared_mutex> lock(newsMutex);
                            newsSnapshot = latestNews;
                        }
                        Alert alert;
                        alert.ticker = quote.ticker;
                        alert.oldPrice = *previous;
                        alert.newPrice = quote.lastPrice;
                        alert.changePercent = change;
                        alert.relatedNews = NewsFetcher::findRelated(
                            quote.ticker, config.keywords, newsSnapshot);
                        alerts.push(std::move(alert));
                    }
                }
                priceStore.set(quote.ticker, quote.lastPrice);
            };

            while (running.load()) {
                std::size_t updatedQuotes = 0;
                if (config.monitorAllMarket) {
                    try {
                        const std::vector<Quote> quotes =
                            moexClient.getAllMarketQuotes();
                        for (const auto& quote : quotes) {
                            if (!running.load()) {
                                break;
                            }
                            processQuote(quote);
                            ++updatedQuotes;
                        }
                        logger.info("All-market snapshot updated: " +
                                    std::to_string(updatedQuotes) +
                                    " securities with available prices");
                    } catch (const std::exception& error) {
                        logger.error("All-market quote update failed: " +
                                     std::string(error.what()));
                    }
                } else {
                    for (const auto& ticker : config.tickers) {
                        if (!running.load()) {
                            break;
                        }
                        try {
                            const Quote quote = moexClient.getQuote(ticker);
                            processQuote(quote);
                            ++updatedQuotes;
                            logger.info(ticker + " price updated to " +
                                        std::to_string(quote.lastPrice) +
                                        ", daily change " +
                                        std::to_string(quote.changePercent) + "%");
                        } catch (const std::exception& error) {
                            logger.error("Quote update failed for " + ticker + ": " +
                                         error.what());
                        }
                    }
                }

                try {
                    priceStore.save();
                } catch (const std::exception& error) {
                    logger.error("Cannot save price state: " +
                                 std::string(error.what()));
                }

                if (!interruptibleSleep(config.pollIntervalSeconds)) {
                    break;
                }
            }
            logger.info("Price worker stopped");
        });

        std::thread notificationThread([&] {
            logger.info("Notification worker started");
            while (const auto alert = alerts.pop()) {
                try {
                    notifier->notify(*alert);
                    logger.info("Alert sent for " + alert->ticker);
                } catch (const std::exception& error) {
                    logger.error("Notification failed: " +
                                 std::string(error.what()));
                }
            }
            logger.info("Notification worker stopped");
        });

        std::cout << "MOEX Monitor is running. Press Ctrl+C to stop.\n";
        while (running.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }

        logger.info("Shutdown requested");
        newsThread.join();
        priceThread.join();
        alerts.close();
        notificationThread.join();

        try {
            priceStore.save();
        } catch (const std::exception& error) {
            logger.error("Final state save failed: " + std::string(error.what()));
        }
        logger.info("MOEX Monitor stopped");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Fatal error: " << error.what() << '\n';
        return 1;
    }
}
