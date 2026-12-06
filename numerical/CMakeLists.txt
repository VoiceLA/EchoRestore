find_package(Boost 1.75 REQUIRED COMPONENTS json)

add_library(echorestore_numerical_module STATIC
    src/input.cpp
    src/recovery.cpp
    src/pipeline.cpp)
add_library(echorestore::numerical ALIAS echorestore_numerical_module)

target_include_directories(echorestore_numerical_module PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(echorestore_numerical_module
    PUBLIC echorestore_options echorestore::audio
    PRIVATE Boost::json)

option(ECHORESTORE_ENABLE_HANKEL_SVD "Enable the Hankel/SVD implementation" ON)

if(ECHORESTORE_ENABLE_HANKEL_SVD)
    find_package(Eigen3 REQUIRED NO_MODULE)
    if(Eigen3_VERSION VERSION_LESS 3.4)
        message(FATAL_ERROR "EchoRestore's Hankel/SVD implementation requires Eigen 3.4 or newer")
    endif()
    target_sources(echorestore_numerical_module PRIVATE src/hankel.cpp)
    target_link_libraries(echorestore_numerical_module PRIVATE Eigen3::Eigen)
endif()

add_executable(echorestore_recover apps/recover.cpp)
target_link_libraries(echorestore_recover PRIVATE echorestore::numerical)
target_compile_definitions(echorestore_recover PRIVATE
    ECHORESTORE_ENABLE_HANKEL_SVD=$<BOOL:${ECHORESTORE_ENABLE_HANKEL_SVD}>)
