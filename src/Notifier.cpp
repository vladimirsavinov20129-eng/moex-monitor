#include "Notifier.h"

#include "Logger.h"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#include <Windows.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/base.h>
#endif

namespace {
std::string formatAlert(const Alert& alert) {
    std::ostringstream output;
    output << alert.ticker << ": " << std::fixed << std::setprecision(2)
           << alert.oldPrice << " -> " << alert.newPrice << " ("
           << std::showpos << alert.changePercent << "%)";
    return output.str();
}
}

void ConsoleNotifier::notify(const Alert& alert) {
    std::cout << "\n[ALERT] " << formatAlert(alert) << '\n';
    for (const auto& item : alert.relatedNews) {
        std::cout << "  - " << item.title;
        if (!item.source.empty()) {
            std::cout << " [" << item.source << ']';
        }
        std::cout << '\n';
        if (!item.link.empty()) {
            std::cout << "    " << item.link << '\n';
        }
    }
    std::cout << std::flush;
}

#ifdef _WIN32
namespace {
std::string notificationBody(const Alert& alert) {
    std::string body = formatAlert(alert);
    for (const auto& item : alert.relatedNews) {
        body += "\n" + item.title;
    }
    return body;
}
}

class WindowsToastNotifier::Impl {
public:
    bool show(const Alert& alert) const {
        try {
            thread_local const bool apartmentInitialized = [] {
                winrt::init_apartment(winrt::apartment_type::multi_threaded);
                return true;
            }();
            (void)apartmentInitialized;
            using namespace winrt::Windows::Data::Xml::Dom;
            using namespace winrt::Windows::UI::Notifications;

            XmlDocument xml = ToastNotificationManager::GetTemplateContent(
                ToastTemplateType::ToastText02);
            const XmlNodeList textNodes = xml.GetElementsByTagName(L"text");
            textNodes.Item(0).AppendChild(
                xml.CreateTextNode(L"MOEX price alert"));
            textNodes.Item(1).AppendChild(xml.CreateTextNode(
                winrt::to_hstring(notificationBody(alert))));

            const ToastNotification toast(xml);
            ToastNotificationManager::CreateToastNotifier(L"MOEX Monitor")
                .Show(toast);
            return true;
        } catch (const winrt::hresult_error&) {
            return false;
        }
    }
};

WindowsToastNotifier::WindowsToastNotifier(Logger& logger)
    : logger_(logger), impl_(std::make_unique<Impl>()) {}

WindowsToastNotifier::~WindowsToastNotifier() = default;

void WindowsToastNotifier::notify(const Alert& alert) {
    ConsoleNotifier console;
    console.notify(alert);
    if (!impl_->show(alert)) {
        logger_.warning("Windows notification failed; alert was printed to console");
    }
}
#endif

std::unique_ptr<INotifier> createNotifier(Logger& logger) {
#ifdef _WIN32
    return std::make_unique<WindowsToastNotifier>(logger);
#else
    (void)logger;
    return std::make_unique<ConsoleNotifier>();
#endif
}
