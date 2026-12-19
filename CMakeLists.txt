cmake_minimum_required(VERSION 3.20)
project(yt-dlp-qt VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Network)

# Core library (shared between the app and unit tests)
add_library(ytdlp_core STATIC
    src/models/DownloadItem.h
    src/models/DownloadItem.cpp
    src/core/YtDlpRunner.h
    src/core/YtDlpRunner.cpp
    src/core/DownloadManager.h
    src/core/DownloadManager.cpp
)

target_include_directories(ytdlp_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(ytdlp_core PUBLIC
    Qt6::Core
    Qt6::Network
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ytdlp_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Main GUI application
add_executable(yt-dlp-qt WIN32
    src/main.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/SettingsDialog.h
    src/ui/SettingsDialog.cpp
    resources/resources.qrc
)

target_link_libraries(yt-dlp-qt PRIVATE
    ytdlp_core
    Qt6::Widgets
    Qt6::Gui
    Qt6::Network
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(yt-dlp-qt PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Install targets
include(GNUInstallDirs)
install(TARGETS yt-dlp-qt
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
if(UNIX AND NOT APPLE)
    install(FILES resources/yt-dlp-qt.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
    )
    install(FILES resources/app_icon.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME yt-dlp-qt.svg
    )
endif()

# Unit tests
option(BUILD_TESTING "Build unit tests" ON)
if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 6.2 COMPONENTS Test)
    if(Qt6Test_FOUND)
        add_executable(fake_ytdlp
            tests/fake_ytdlp.cpp
        )
        add_executable(ytdlp_tests
            tests/test_core.h
            tests/test_core.cpp
        )
        target_link_libraries(ytdlp_tests PRIVATE
            ytdlp_core
            Qt6::Test
        )
        target_compile_definitions(ytdlp_tests PRIVATE
            FAKE_YTDLP_PATH="$<TARGET_FILE:fake_ytdlp>"
        )
        add_dependencies(ytdlp_tests fake_ytdlp)
        add_test(NAME ytdlp_core_tests COMMAND ytdlp_tests)
    endif()
endif()
