find_package(Boost 1.75 REQUIRED COMPONENTS json)

add_library(echorestore_numerical_module STATIC
    src/input.cpp
    src/recovery.cpp)
add_library(echorestore::numerical ALIAS echorestore_numerical_module)

target_include_directories(echorestore_numerical_module PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(echorestore_numerical_module
    PUBLIC echorestore_options echorestore::audio
    PRIVATE Boost::json)
