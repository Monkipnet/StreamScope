cmake_minimum_required(VERSION 3.24)

project(StreamScope
    VERSION 0.8.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Widgets
    Network
)

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)

pkg_check_modules(GSTREAMER REQUIRED IMPORTED_TARGET
    gstreamer-1.0
    gstreamer-app-1.0
)

set(STREAMSCOPE_SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/MainWindow.h
    src/InputEngine.cpp
    src/InputEngine.h
    src/TsAnalyzer.cpp
    src/TsAnalyzer.h
    src/LevelBarWidget.cpp
    src/LevelBarWidget.h
    src/TrendWidget.cpp
    src/TrendWidget.h
    src/StatusLampWidget.cpp
    src/StatusLampWidget.h
    src/PidSpectrumWidget.cpp
    src/PidSpectrumWidget.h
    src/HlsMonitor.cpp
    src/HlsMonitor.h
    src/HlsTsSource.cpp
    src/HlsTsSource.h
    src/AnalysisWorker.cpp
    src/AnalysisWorker.h
    src/MonitorHistory.cpp
    src/MonitorHistory.h
)

if(WIN32)
    add_executable(StreamScope WIN32 ${STREAMSCOPE_SOURCES})
else()
    add_executable(StreamScope ${STREAMSCOPE_SOURCES})
endif()

target_link_libraries(StreamScope PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Network
    PkgConfig::GSTREAMER
    Threads::Threads
)

if(WIN32 AND TARGET Qt6::EntryPoint)
    target_link_libraries(StreamScope PRIVATE Qt6::EntryPoint)
endif()

if(MSVC)
    target_compile_options(StreamScope PRIVATE
        /W4
        /permissive-
        /utf-8
    )
else()
    target_compile_options(StreamScope PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(StreamScopeLiveTest
        tests/LiveMonitorTest.cpp
        src/AnalysisWorker.cpp
        src/TsAnalyzer.cpp)
    target_include_directories(StreamScopeLiveTest PRIVATE src)
    target_link_libraries(StreamScopeLiveTest PRIVATE Qt6::Core Threads::Threads)
    add_test(NAME live_monitor COMMAND StreamScopeLiveTest)
    add_executable(StreamScopeHistoryTest tests/MonitorHistoryTest.cpp src/MonitorHistory.cpp)
    target_include_directories(StreamScopeHistoryTest PRIVATE src)
    target_link_libraries(StreamScopeHistoryTest PRIVATE Qt6::Widgets)
    add_test(NAME monitor_history COMMAND StreamScopeHistoryTest)
    set_tests_properties(monitor_history PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()
