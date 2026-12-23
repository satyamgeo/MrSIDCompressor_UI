cmake_minimum_required(VERSION 3.25)
cmake_policy(SET CMP0091 NEW)

project(MrSIDCompressor_UI LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

set(wxWidgets_USE_STATIC ON)
find_package(wxWidgets 3.2 CONFIG REQUIRED COMPONENTS core)

add_executable(MrSIDCompressor_UI WIN32
    src/main.cpp
    src/MainFrame.cpp
    src/MainFrame.h
    src/ActionButton.cpp
    src/ActionButton.h
    src/ImageMetadata.cpp
    src/ImageMetadata.h
    src/Theme.h
    src/dpi.manifest
)
target_link_libraries(MrSIDCompressor_UI PRIVATE wx::core windowscodecs ole32)

set(MRSID_UI_ICON_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/lucide")
set(MRSID_UI_ICON_OUTPUT_DIR "$<TARGET_FILE_DIR:MrSIDCompressor_UI>/resources/icons/lucide")
add_custom_target(MrSIDCompressor_UI_resources
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${MRSID_UI_ICON_OUTPUT_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${MRSID_UI_ICON_SOURCE_DIR}" "${MRSID_UI_ICON_OUTPUT_DIR}"
    VERBATIM
)
add_dependencies(MrSIDCompressor_UI MrSIDCompressor_UI_resources)
