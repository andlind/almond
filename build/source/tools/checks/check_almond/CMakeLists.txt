cmake_minimum_required(VERSION 3.14)
project(check_almond LANGUAGES CXX)

find_package(CURL REQUIRED)
find_package(jsoncpp CONFIG REQUIRED)

add_executable(check_almond main.cpp)
target_compile_features(check_almond PRIVATE cxx_std_17)
set_target_properties(check_almond PROPERTIES CXX_EXTENSIONS OFF)

if(TARGET JsonCpp::JsonCpp)
    target_link_libraries(check_almond PRIVATE CURL::libcurl JsonCpp::JsonCpp)
elseif(TARGET jsoncpp_lib)
    target_link_libraries(check_almond PRIVATE CURL::libcurl jsoncpp_lib)
else()
    target_link_libraries(check_almond PRIVATE CURL::libcurl jsoncpp_static)
endif()
