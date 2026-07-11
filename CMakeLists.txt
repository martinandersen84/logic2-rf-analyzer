cmake_minimum_required(VERSION 3.13)

project(RFAnalyzer CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# habilita FrameV2 (tabla de datos de Logic 2 y soporte para HLAs)
add_definitions(-DLOGIC2)

# SDK de Saleae incluido en la carpeta AnalyzerSDK (clonado de github.com/saleae/AnalyzerSDK)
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

# Tests contra el test harness del SDK (no requieren Logic ni hardware):
#   cmake -B build -DRF_BUILD_TESTS=ON && cmake --build build && ctest --test-dir build
option(RF_BUILD_TESTS "Compilar los tests del analizador" OFF)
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
