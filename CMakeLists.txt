cmake_minimum_required(VERSION 3.24)
project(SimpleCut VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(CMAKE_CROSSCOMPILING)
    # Stock target SDKs also ship target executables. Resolve code generators on the host.
    foreach(component Core Gui Widgets)
        set(module Qt6${component}Tools)
        file(GLOB configs "${QT_HOST_PATH}/lib/cmake/${module}/${module}Config.cmake"
            "${QT_HOST_PATH}/lib/*/cmake/${module}/${module}Config.cmake")
        if(NOT configs)
            message(FATAL_ERROR "Missing host ${module} under QT_HOST_PATH=${QT_HOST_PATH}")
        endif()
        list(GET configs 0 config)
        get_filename_component(${module}_DIR "${config}" DIRECTORY)
    endforeach()
endif()
if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 6.10.2 EXACT REQUIRED COMPONENTS Core CorePrivate Gui GuiPrivate Widgets Concurrent)
option(SIMPLECUT_BUILD_ASSIMP "Build the required Assimp readers and scene writers from source" OFF)
if(SIMPLECUT_BUILD_ASSIMP)
    include(FetchContent)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_OBJ_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_PLY_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_3MF_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_STL_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_NO_EXPORT OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_ALL_EXPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_GLTF_EXPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_GLTF_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_FBX_EXPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_FBX_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
    set(ASSIMP_INSTALL OFF CACHE BOOL "" FORCE)
    set(ASSIMP_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_ZLIB ON CACHE BOOL "" FORCE)
    FetchContent_Declare(assimp URL https://github.com/assimp/assimp/archive/refs/tags/v6.0.4.tar.gz
        URL_HASH SHA256=afa5487efdd285661afa842c85187cd8c541edad92e8d4aa85be4fca7476eccc)
    FetchContent_MakeAvailable(assimp)
else()
    find_package(assimp CONFIG REQUIRED)
endif()

set(CMAKE_AUTOMOC ON)
add_library(simplecut_model STATIC desktop/core/model.cpp)
target_include_directories(simplecut_model PUBLIC desktop)
target_link_libraries(simplecut_model PUBLIC Qt6::Gui)
add_library(simplecut_io STATIC desktop/io/mesh_io.cpp desktop/io/export_scope.cpp desktop/io/print_export.cpp
    desktop/io/scene_export.cpp desktop/io/scene_import.cpp desktop/io/production_3mf.cpp desktop/io/blend_export.cpp
    desktop/io/meshopt_gltf.cpp desktop/third_party/meshoptimizer/indexcodec.cpp
    desktop/third_party/meshoptimizer/vertexcodec.cpp desktop/third_party/meshoptimizer/vertexfilter.cpp)
target_link_libraries(simplecut_io PUBLIC simplecut_model PRIVATE assimp::assimp Qt6::CorePrivate)
add_library(simplecut_appearance STATIC desktop/appearance/settings.cpp)
target_link_libraries(simplecut_appearance PUBLIC simplecut_model)
add_library(simplecut_view STATIC desktop/edit/document_history.cpp desktop/edit/model_edit.cpp desktop/edit/cut_caps.cpp desktop/selection/selection_checks.cpp desktop/selection/selection_features.cpp desktop/selection/mesh_selection.cpp desktop/viewport/camera.cpp desktop/viewport/move_gizmo.cpp desktop/viewport/part_preview.cpp desktop/viewport/line_selection.cpp desktop/viewport/viewport.cpp desktop/viewport/navigation.cpp)
target_link_libraries(simplecut_view PUBLIC simplecut_model simplecut_appearance Qt6::Widgets PRIVATE Qt6::GuiPrivate Qt6::Concurrent)

# qsb always runs on the build host, including Linux cross-builds.
find_program(SIMPLECUT_QSB NAMES qsb qsb.exe
    HINTS "${QT_HOST_PATH}/bin" "${Qt6_DIR}/../../../bin" "/usr/lib/qt6/bin"
    NO_CMAKE_FIND_ROOT_PATH REQUIRED)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS desktop/appearance/shading.inc)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/desktop/appearance/shading.inc" SIMPLECUT_SHADING)
configure_file(desktop/shaders/surface.frag "${CMAKE_CURRENT_BINARY_DIR}/shaders/surface.frag" @ONLY)
foreach(shader grid.vert grid.frag surface.vert surface.frag outline.vert outline.frag)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/shaders/${shader}.qsb")
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/desktop/shaders/${shader}")
    if(shader STREQUAL "surface.frag")
        set(source "${CMAKE_CURRENT_BINARY_DIR}/shaders/surface.frag")
    endif()
    add_custom_command(OUTPUT "${output}"
        COMMAND "${SIMPLECUT_QSB}" --glsl "150,300 es" --hlsl 50 --msl 12
                -o "${output}" "${source}"
        DEPENDS "${source}" VERBATIM)
    list(APPEND shaders "${output}")
endforeach()
qt_add_resources(simplecut_view shaders PREFIX "/shaders" BASE "${CMAKE_CURRENT_BINARY_DIR}/shaders" FILES ${shaders})
qt_add_resources(simplecut_view navigation PREFIX "/navigation" BASE desktop/assets FILES desktop/assets/blender-navigation.json)
add_library(simplecut_ui STATIC desktop/app/object_list.cpp desktop/app/preview_tile.cpp desktop/app/loading_overlay.cpp desktop/app/object_properties.cpp desktop/app/cut_fill_picker.cpp desktop/app/delete_panel.cpp desktop/app/selection_panel.cpp desktop/app/export_dialog.cpp desktop/app/open_model_dialog.cpp desktop/app/window.cpp desktop/app/appearance_palette.cpp)
target_link_libraries(simplecut_ui PUBLIC simplecut_view simplecut_io PRIVATE Qt6::Concurrent)
qt_add_resources(simplecut_ui option_previews PREFIX "/previews" BASE desktop/assets/previews FILES
    desktop/assets/previews/automatic.png
    desktop/assets/previews/collection.png
    desktop/assets/previews/current-selection.png
    desktop/assets/previews/edge-protection.png
    desktop/assets/previews/entire-model.png
    desktop/assets/previews/island-gap.png
    desktop/assets/previews/island.png
    desktop/assets/previews/join-islands.png
    desktop/assets/previews/line-half.png
    desktop/assets/previews/neck.png
    desktop/assets/previews/part.png
    desktop/assets/previews/plate.png
    desktop/assets/previews/seam.png
)
qt_add_resources(simplecut_ui cut_previews PREFIX "/cut" BASE desktop/assets FILES desktop/assets/schulterpanzer-fuelloptionen.png)
add_library(simplecut_example OBJECT EXCLUDE_FROM_ALL desktop/assets/example_model.qrc)
set_target_properties(simplecut_example PROPERTIES AUTORCC ON)
target_link_libraries(simplecut_example PRIVATE Qt6::Core)
qt_add_executable(SimpleCut WIN32 MACOSX_BUNDLE desktop/app/main.cpp)
target_link_libraries(SimpleCut PRIVATE simplecut_ui "$<$<CONFIG:Debug>:simplecut_example>")
target_compile_definitions(SimpleCut PRIVATE "$<$<CONFIG:Debug>:SIMPLECUT_START_WITH_EXAMPLE>")
set_target_properties(SimpleCut PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER org.simplecut.viewer
    MACOSX_BUNDLE_BUNDLE_NAME SimpleCut MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
install(TARGETS SimpleCut BUNDLE DESTINATION . RUNTIME DESTINATION bin)
option(SIMPLECUT_BUNDLE_LINUX_QT "Deploy native Linux Qt runtime on install" OFF)
if(WIN32 AND CMAKE_CROSSCOMPILING AND MINGW)
    include(cmake/windows-runtime.cmake)
elseif(NOT CMAKE_CROSSCOMPILING AND (WIN32 OR APPLE OR SIMPLECUT_BUNDLE_LINUX_QT))
    qt_generate_deploy_app_script(TARGET SimpleCut OUTPUT_SCRIPT deploy_script NO_TRANSLATIONS)
    install(SCRIPT ${deploy_script})
endif()
include(CTest)
if(BUILD_TESTING)
    add_executable(mesh_roundtrip desktop/tests/mesh_roundtrip.cpp)
    target_link_libraries(mesh_roundtrip PRIVATE simplecut_io)
    add_test(NAME mesh_roundtrip COMMAND mesh_roundtrip)
    if(NOT CMAKE_CROSSCOMPILING)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            find_program(SIMPLECUT_TEST_BLENDER NAMES blender)
            set(blender_args)
            if(SIMPLECUT_TEST_BLENDER)
                list(APPEND blender_args "${SIMPLECUT_TEST_BLENDER}")
            endif()
            add_test(NAME export_formats COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/desktop/tests/check_exports.py"
                $<TARGET_FILE:mesh_roundtrip> ${blender_args})
        endif()
    endif()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(viewport_test desktop/tests/viewport_test.cpp)
    target_link_libraries(viewport_test PRIVATE simplecut_ui simplecut_example Qt6::Test)
    add_test(NAME viewport_test COMMAND viewport_test)
endif()

install(FILES desktop/third_party/meshoptimizer/LICENSE.md DESTINATION Lizenzen RENAME meshoptimizer.txt)
install(FILES desktop/third_party/earcut/LICENSE DESTINATION Lizenzen RENAME earcut.txt)
