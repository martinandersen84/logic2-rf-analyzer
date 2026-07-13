cmake_minimum_required(VERSION 3.13)

project(RFAnalyzer CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# enable FrameV2 (Logic 2 data table and HLA support)
add_definitions(-DLOGIC2)

# Saleae SDK bundled in the AnalyzerSDK folder (cloned from github.com/saleae/AnalyzerSDK)
find_package(AnalyzerSDK REQUIRED PATHS ${CMAKE_CURRENT_SOURCE_DIR}/AnalyzerSDK NO_DEFAULT_PATH)

set(SOURCES
    src/RFAnalyzer.cpp
    src/RFAnalyzer.h
    src/RFAnalyzerSettings.cpp
    src/RFAnalyzerSettings.h
    src/RFAnalyzerResults.cpp
    src/RFAnalyzerResults.h
    src/RFSimulationDataGenerator.cpp
    src/RFSimulationDataGenerator.h
)

add_library(RFAnalyzer SHARED ${SOURCES})
target_link_libraries(RFAnalyzer PRIVATE Saleae::AnalyzerSDK)

# Tests against the SDK test harness (no Logic app or hardware needed):
#   cmake -B build -DRF_BUILD_TESTS=ON && cmake --build build && ctest --test-dir build
option(RF_BUILD_TESTS "Build the analyzer tests" OFF)
if(RF_BUILD_TESTS)
    enable_testing()
    add_subdirectory(AnalyzerSDK/testlib)

    add_executable(RFAnalyzerTest
        tests/RFAnalyzerTest.cpp
        tests/Logic2Stubs.cpp
        ${SOURCES}
    )
    target_include_directories(RFAnalyzerTest PRIVATE src)
    target_link_libraries(RFAnalyzerTest PRIVATE AnalyzerTestHarness)

    add_test(NAME RFAnalyzerTest COMMAND RFAnalyzerTest)
endif()
