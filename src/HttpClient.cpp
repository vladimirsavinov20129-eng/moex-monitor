#include "HttpClient.h"

#include "Logger.h"

#include <curl/curl.h>

#include <chrono>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace {
std::once_flag curlInitFlag;

void initializeCurl() {
    const CURLcode result = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (result != CURLE_OK) {
        throw std::runtime_error("curl_global_init failed");
    }
}

std::size_t writeCallback(char* data, std::size_t size, std::size_t count,
                          void* userData) {
    const std::size_t bytes = size * count;
    static_cast<std::string*>(userData)->append(data, bytes);
    return bytes;
}
}

HttpClient::HttpClient(Logger& logger, RetryConfig retry)
    : logger_(logger), retry_(retry) {
    std::call_once(curlInitFlag, initializeCurl);
}

std::string HttpClient::get(const std::string& url) const {
    std::string lastError;
    int backoffMs = retry_.initialBackoffMs;

    for (int attempt = 1; attempt <= retry_.maxAttempts; ++attempt) {
        CURL* curl = curl_easy_init();
        if (curl == nullptr) {
            throw std::runtime_error("curl_easy_init failed");
        }

        std::string response;
        char errorBuffer[CURL_ERROR_SIZE] = {};
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errorBuffer);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "moex-monitor/1.0");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
        curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");

        const CURLcode result = curl_easy_perform(curl);
        long statusCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &statusCode);
        curl_easy_cleanup(curl);

        if (result == CURLE_OK && statusCode >= 200 && statusCode < 300) {
            return response;
        }

        std::ostringstream message;
        message << "GET " << url << " failed (attempt " << attempt << '/'
                << retry_.maxAttempts << ", HTTP " << statusCode << "): "
                << (errorBuffer[0] != '\0' ? errorBuffer : curl_easy_strerror(result));
        lastError = message.str();
        logger_.warning(lastError);

        const bool retryableHttp = statusCode == 0 || statusCode == 408 ||
                                   statusCode == 429 || statusCode >= 500;
        if (attempt == retry_.maxAttempts || !retryableHttp) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs));
        backoffMs *= 2;
    }

    throw std::runtime_error(lastError);
}
