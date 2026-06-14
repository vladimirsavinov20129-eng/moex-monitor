#pragma once

#include "Config.h"

#include <string>

class Logger;

class HttpClient {
public:
    HttpClient(Logger& logger, RetryConfig retry);
    std::string get(const std::string& url) const;

private:
    Logger& logger_;
    RetryConfig retry_;
};
