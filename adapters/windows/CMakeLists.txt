cmake_minimum_required(VERSION 3.24)
project(Tagnotes LANGUAGES CXX RC)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
   NOT MSVC_CXX_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "Tagnotes requires the MSVC x64 toolchain on Windows.")
endif()

set(TAGNOTES_CORE_DIR "" CACHE PATH "Directory containing the Kotlin/Native DLL and generated C header")
if(NOT EXISTS "${TAGNOTES_CORE_DIR}/tagnotes_api.h" OR NOT EXISTS "${TAGNOTES_CORE_DIR}/tagnotes.dll")
    message(FATAL_ERROR "Build the Kotlin/Native DLL first with adapters/windows/build.ps1.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_CURRENT_BINARY_DIR}/bin>")
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/utf-8;/permissive-;/EHsc>")

configure_file("${TAGNOTES_CORE_DIR}/tagnotes.dll" bin/tagnotes.dll COPYONLY)
add_library(tagnotes_store STATIC NotesStore.cpp WindowsText.cpp)
target_include_directories(tagnotes_store PRIVATE "${TAGNOTES_CORE_DIR}")
target_link_libraries(tagnotes_store PUBLIC shell32 ole32 uuid)

add_executable(Tagnotes WIN32 Workspace.cpp WorkspaceStyle.cpp Tagnotes.rc Tagnotes.manifest)
target_link_libraries(Tagnotes PRIVATE tagnotes_store comctl32 gdi32 gdiplus user32)

include(CTest)
if(BUILD_TESTING)
    add_executable(tagnotes_store_test NotesStoreTest.cpp)
    target_link_libraries(tagnotes_store_test PRIVATE tagnotes_store)
    add_test(NAME windows_notes_store COMMAND tagnotes_store_test)
endif()
