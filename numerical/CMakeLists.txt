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

option(ECHORESTORE_ENABLE_HANKEL_SVD "Enable the Hankel/SVD implementation" OFF)

if(ECHORESTORE_ENABLE_HANKEL_SVD)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/hankel.cpp" OR
       NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/include/echorestore/numerical/hankel.hpp")
        message(FATAL_ERROR "Hankel/SVD implementation is missing: add src/hankel.cpp and include/echorestore/numerical/hankel.hpp")
    endif()
    target_sources(echorestore_numerical_module PRIVATE src/hankel.cpp)
endif()

add_executable(echorestore_recover apps/recover.cpp)
target_link_libraries(echorestore_recover PRIVATE echorestore::numerical)
target_compile_definitions(echorestore_recover PRIVATE
    ECHORESTORE_ENABLE_HANKEL_SVD=$<BOOL:${ECHORESTORE_ENABLE_HANKEL_SVD}>)
