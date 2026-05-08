cmake_minimum_required(VERSION 3.21)

project(SerpentUnifiedQt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTORCC OFF)
set(CMAKE_AUTOUIC OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets Charts)

qt_add_executable(SerpentUnifiedQt
    src/main.cpp
    src/MainWindow.cpp
    src/MainWindow.h
    src/core/DepParser.cpp
    src/core/DepParser.h
    src/core/GeometryModel.cpp
    src/core/GeometryModel.h
    src/core/ResParser.cpp
    src/core/ResParser.h
    src/core/SerpentCase.cpp
    src/core/SerpentCase.h
    src/core/UnifiedEvolution.cpp
    src/core/UnifiedEvolution.h
    src/widgets/DepTab.cpp
    src/widgets/DepTab.h
    src/widgets/HeatmapWidget.cpp
    src/widgets/HeatmapWidget.h
    src/widgets/ResTab.cpp
    src/widgets/ResTab.h
)

target_include_directories(SerpentUnifiedQt PRIVATE src)
target_link_libraries(SerpentUnifiedQt PRIVATE Qt6::Widgets Qt6::Charts)

if(MINGW)
    set_source_files_properties(src/core/UnifiedEvolution.cpp PROPERTIES COMPILE_OPTIONS "-O1")
endif()
