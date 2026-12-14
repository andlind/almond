cmake_minimum_required(VERSION 3.14)
project(check_prometheus LANGUAGES CXX)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

find_package(CURL 7.62 REQUIRED)
find_package(nlohmann_json 3.11.3 CONFIG QUIET)
find_package(cxxopts 3.1.1 CONFIG QUIET)

include(FetchContent)
if(NOT TARGET nlohmann_json::nlohmann_json)
    FetchContent_Declare(nlohmann_json
        URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.11.3
        URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406)
    FetchContent_MakeAvailable(nlohmann_json)
endif()
if(NOT TARGET cxxopts::cxxopts)
    FetchContent_Declare(cxxopts
        URL https://codeload.github.com/jarro2783/cxxopts/tar.gz/refs/tags/v3.1.1
        URL_HASH SHA256=523175f792eb0ff04f9e653c90746c12655f10cb70f1d5e6d6d9491420298a08)
    FetchContent_MakeAvailable(cxxopts)
endif()

add_executable(check_prometheus main.cpp)
target_compile_features(check_prometheus PRIVATE cxx_std_17)
set_target_properties(check_prometheus PROPERTIES CXX_EXTENSIONS OFF)
target_link_libraries(check_prometheus PRIVATE CURL::libcurl nlohmann_json::nlohmann_json cxxopts::cxxopts)

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "/opt/almond" CACHE PATH "Install prefix" FORCE)
endif()
install(TARGETS check_prometheus RUNTIME DESTINATION plugins)
