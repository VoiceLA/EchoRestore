find_package(Boost 1.75 REQUIRED COMPONENTS json)
find_package(Eigen3 REQUIRED NO_MODULE)
if(Eigen3_VERSION VERSION_LESS 3.4)
    message(FATAL_ERROR "EchoRestore's numerical component requires Eigen 3.4 or newer")
endif()

add_library(echorestore_numerical_module STATIC
    src/hankel.cpp
    src/input.cpp
    src/recovery.cpp)
add_library(echorestore::numerical ALIAS echorestore_numerical_module)

target_include_directories(echorestore_numerical_module PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(echorestore_numerical_module
    PUBLIC echorestore_options echorestore::audio
    PRIVATE Boost::json Eigen3::Eigen)
