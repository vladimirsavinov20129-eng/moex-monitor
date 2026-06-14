cmake_minimum_required(VERSION 3.21)

project(moex-monitor VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(CURL CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)

add_executable(moex-monitor
    src/main.cpp
    src/Config.cpp
    src/HttpClient.cpp
    src/Logger.cpp
    src/MoexClient.cpp
    src/NewsFetcher.cpp
    src/Notifier.cpp
    src/PriceStore.cpp
)

target_include_directories(moex-monitor PRIVATE include)

target_link_libraries(moex-monitor PRIVATE
    CURL::libcurl
    nlohmann_json::nlohmann_json
    pugixml::pugixml
)

if(WIN32)
    target_compile_definitions(moex-monitor PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        UNICODE
        _UNICODE
        _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
    )
    target_link_libraries(moex-monitor PRIVATE windowsapp)
endif()

if(MSVC)
    target_compile_options(moex-monitor PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(moex-monitor PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(GNUInstallDirs)
install(TARGETS moex-monitor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES config.json DESTINATION ${CMAKE_INSTALL_BINDIR})
