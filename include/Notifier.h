#pragma once

#include "Models.h"

#include <memory>
#include <string>

class Logger;

class INotifier {
public:
    virtual ~INotifier() = default;
    virtual void notify(const Alert& alert) = 0;
};

class ConsoleNotifier final : public INotifier {
public:
    void notify(const Alert& alert) override;
};

#ifdef _WIN32
class WindowsToastNotifier final : public INotifier {
public:
    explicit WindowsToastNotifier(Logger& logger);
    ~WindowsToastNotifier() override;
    void notify(const Alert& alert) override;

private:
    Logger& logger_;
    class Impl;
    std::unique_ptr<Impl> impl_;
};
#endif

std::unique_ptr<INotifier> createNotifier(Logger& logger);
