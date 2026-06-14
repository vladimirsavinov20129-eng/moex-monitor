#include "NewsFetcher.h"

#include "HttpClient.h"
#include "Logger.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <string_view>
#include <utility>

#include <pugixml.hpp>

namespace {
std::string localName(std::string_view name) {
    const auto colon = name.find(':');
    return std::string(colon == std::string_view::npos ? name : name.substr(colon + 1));
}

pugi::xml_node childByLocalName(const pugi::xml_node& parent,
                                std::string_view expected) {
    for (const pugi::xml_node child : parent.children()) {
        if (localName(child.name()) == expected) {
            return child;
        }
    }
    return {};
}

std::string childText(const pugi::xml_node& parent, std::string_view name) {
    return childByLocalName(parent, name).text().as_string();
}

std::string atomLink(const pugi::xml_node& entry) {
    for (const pugi::xml_node child : entry.children()) {
        if (localName(child.name()) == "link") {
            const std::string relation = child.attribute("rel").as_string();
            if (relation.empty() || relation == "alternate") {
                return child.attribute("href").as_string();
            }
        }
    }
    return {};
}

std::string sourceFromUrl(const std::string& url) {
    const auto scheme = url.find("://");
    const std::size_t start = scheme == std::string::npos ? 0 : scheme + 3;
    const auto end = url.find('/', start);
    return url.substr(start, end - start);
}

std::string lowercase(std::string value) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index) {
        const unsigned char first = static_cast<unsigned char>(value[index]);
        if (first < 0x80) {
            result.push_back(static_cast<char>(std::tolower(first)));
            continue;
        }

        if (index + 1 < value.size()) {
            const unsigned char second =
                static_cast<unsigned char>(value[index + 1]);
            if (first == 0xD0 && second == 0x81) {
                result.push_back(static_cast<char>(0xD1));
                result.push_back(static_cast<char>(0x91));
                ++index;
                continue;
            }
            if (first == 0xD0 && second >= 0x90 && second <= 0x9F) {
                result.push_back(static_cast<char>(0xD0));
                result.push_back(static_cast<char>(second + 0x20));
                ++index;
                continue;
            }
            if (first == 0xD0 && second >= 0xA0 && second <= 0xAF) {
                result.push_back(static_cast<char>(0xD1));
                result.push_back(static_cast<char>(second - 0x20));
                ++index;
                continue;
            }
        }

        result.push_back(value[index]);
    }
    return result;
}

bool containsCaseInsensitive(const std::string& text, const std::string& needle) {
    // UTF-8 Cyrillic has stable byte sequences for matching when spelling/case agrees.
    const std::string lowerText = lowercase(text);
    const std::string lowerNeedle = lowercase(needle);
    return lowerText.find(lowerNeedle) != std::string::npos;
}

void appendRssItems(const pugi::xml_node& channel, const std::string& fallbackSource,
                    std::vector<NewsItem>& result) {
    const std::string channelTitle = childText(channel, "title");
    const std::string source = channelTitle.empty() ? fallbackSource : channelTitle;

    for (const pugi::xml_node node : channel.children()) {
        if (localName(node.name()) != "item") {
            continue;
        }
        NewsItem item;
        item.title = childText(node, "title");
        item.link = childText(node, "link");
        item.pubDate = childText(node, "pubDate");
        item.description = childText(node, "description");
        item.source = source;
        if (!item.title.empty()) {
            result.push_back(std::move(item));
        }
    }
}

void appendAtomItems(const pugi::xml_node& feed, const std::string& fallbackSource,
                     std::vector<NewsItem>& result) {
    const std::string feedTitle = childText(feed, "title");
    const std::string source = feedTitle.empty() ? fallbackSource : feedTitle;

    for (const pugi::xml_node node : feed.children()) {
        if (localName(node.name()) != "entry") {
            continue;
        }
        NewsItem item;
        item.title = childText(node, "title");
        item.link = atomLink(node);
        item.pubDate = childText(node, "published");
        if (item.pubDate.empty()) {
            item.pubDate = childText(node, "updated");
        }
        item.description = childText(node, "summary");
        if (item.description.empty()) {
            item.description = childText(node, "content");
        }
        item.source = source;
        if (!item.title.empty()) {
            result.push_back(std::move(item));
        }
    }
}
}

NewsFetcher::NewsFetcher(const HttpClient& httpClient, Logger& logger,
                         std::vector<std::string> sources)
    : httpClient_(httpClient), logger_(logger), sources_(std::move(sources)) {}

std::vector<NewsItem> NewsFetcher::getLatestNews() const {
    std::vector<NewsItem> result;
    std::set<std::string> seenLinks;

    for (const auto& sourceUrl : sources_) {
        try {
            const std::string xml = httpClient_.get(sourceUrl);
            pugi::xml_document document;
            const pugi::xml_parse_result parseResult =
                document.load_buffer(xml.data(), xml.size(),
                                     pugi::parse_default | pugi::parse_ws_pcdata);
            if (!parseResult) {
                logger_.warning("Invalid RSS/Atom XML from " + sourceUrl + ": " +
                                parseResult.description());
                continue;
            }

            const pugi::xml_node root = document.document_element();
            const std::string fallbackSource = sourceFromUrl(sourceUrl);
            if (localName(root.name()) == "rss" || localName(root.name()) == "RDF") {
                pugi::xml_node channel = childByLocalName(root, "channel");
                if (localName(root.name()) == "RDF") {
                    appendRssItems(root, fallbackSource, result);
                } else {
                    appendRssItems(channel ? channel : root, fallbackSource, result);
                }
            } else if (localName(root.name()) == "feed") {
                appendAtomItems(root, fallbackSource, result);
            } else {
                logger_.warning("Unsupported news feed format: " + sourceUrl);
            }
        } catch (const std::exception& error) {
            logger_.warning("Cannot fetch news from " + sourceUrl + ": " + error.what());
        }
    }

    result.erase(std::remove_if(result.begin(), result.end(),
                                [&seenLinks](const NewsItem& item) {
                                    if (item.link.empty()) {
                                        return false;
                                    }
                                    return !seenLinks.insert(item.link).second;
                                }),
                 result.end());
    return result;
}

std::vector<NewsItem> NewsFetcher::findRelated(
    const std::string& ticker,
    const std::map<std::string, std::vector<std::string>>& keywords,
    const std::vector<NewsItem>& news,
    std::size_t limit) {
    std::vector<std::string> terms{ticker};
    const auto keywordIt = keywords.find(ticker);
    if (keywordIt != keywords.end()) {
        terms.insert(terms.end(), keywordIt->second.begin(), keywordIt->second.end());
    }

    std::vector<NewsItem> related;
    for (const auto& item : news) {
        const std::string searchable = item.title + " " + item.description;
        const bool matches = std::any_of(
            terms.begin(), terms.end(), [&searchable](const std::string& term) {
                return containsCaseInsensitive(searchable, term);
            });
        if (matches) {
            related.push_back(item);
            if (related.size() == limit) {
                break;
            }
        }
    }
    return related;
}
