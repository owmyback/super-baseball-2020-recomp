cmake_minimum_required(VERSION 3.20)
project(sb2020 LANGUAGES C CXX)

# neogeorecomp, patched for the Neo Geo CD (scripts/setup.sh).
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/neogeorecomp/src/cdbios.c)
    message(FATAL_ERROR "third_party/neogeorecomp is missing or unpatched: run scripts/setup.sh")
endif()
# The window is ours (SDL3, src/window.c); the toolkit's own SDL2 window is
# left out, so the two SDLs never meet in one program.
set(CMAKE_DISABLE_FIND_PACKAGE_SDL2 ON)
add_subdirectory(third_party/neogeorecomp EXCLUDE_FROM_ALL)
find_package(SDL3 3.2 CONFIG REQUIRED)

# libchdr (BSD-3) reads the player's CHD; its codecs (LZMA, zlib, zstd, FLAC) are bundled.
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libchdr/CMakeLists.txt)
    message(FATAL_ERROR "third_party/libchdr is missing: run scripts/setup.sh")
endif()
set(CHDR_WANT_TESTS OFF CACHE BOOL "" FORCE)
set(CHDR_WANT_RAW_DATA_SECTOR ON CACHE BOOL "" FORCE)
set(CHDR_WANT_SUBCODE ON CACHE BOOL "" FORCE)
set(INSTALL_STATIC_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/libchdr EXCLUDE_FROM_ALL)

# Where the generator gets the program: your disc image (SB2020_DISC: .chd,
# .cue or .iso), or the folder tools/extract_disc.py wrote (SB2020_GAME_DIR).
# With neither, the game builds interpreter-only.
set(SB2020_DISC "" CACHE FILEPATH "Your disc image (.chd, .cue or .iso)")
set(SB2020_GAME_DIR "" CACHE PATH "Folder holding the disc's extracted files")
set(SB2020_FILES 8 CACHE STRING "Number of generated C files")

add_library(sb2020_disclib STATIC src/disc.c)
target_include_directories(sb2020_disclib PUBLIC third_party/neogeorecomp/include)
target_link_libraries(sb2020_disclib PUBLIC chdr-static)

add_executable(sb2020_disc src/disc_tool.c)
target_link_libraries(sb2020_disc PRIVATE sb2020_disclib)

add_executable(sb2020_recomp src/recomp_main.c)
target_link_libraries(sb2020_recomp PRIVATE m68krecomp_core sb2020_disclib)

add_executable(sb2020 src/main.c src/window.c src/input.c src/menu.c src/settings.c src/log_file.c
    src/render.c src/render_check.c src/motion.c src/explore.c
    src/achievements.c src/ach_logic.c src/launcher.c)
target_link_libraries(sb2020 PRIVATE neogeorecomp sb2020_disclib SDL3::SDL3)

# The achievements' rules and the launcher channel's lines, without the game: ctest
enable_testing()
add_executable(sb2020_ach_test tests/ach_test.c src/ach_logic.c src/launcher.c)
target_include_directories(sb2020_ach_test PRIVATE src)
add_test(NAME achievements COMMAND sb2020_ach_test)

if(SB2020_DISC OR SB2020_GAME_DIR)
    if(SB2020_DISC)
        get_filename_component(source ${SB2020_DISC} ABSOLUTE BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
        if(NOT EXISTS ${source})
            message(FATAL_ERROR "SB2020_DISC: ${source} does not exist")
        endif()
        set(source_args --disc ${source})
        set(source_deps ${source})
    else()
        get_filename_component(source ${SB2020_GAME_DIR} ABSOLUTE BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
        if(NOT EXISTS ${source}/IPL.TXT)
            message(FATAL_ERROR "${source} has no IPL.TXT: run tools/extract_disc.py first")
        endif()
        set(source_args --game-path ${source})
        set(source_deps ${source}/IPL.TXT ${source}/030_P1.PRG)
    endif()
    set(gen ${CMAKE_CURRENT_BINARY_DIR}/generated)
    file(MAKE_DIRECTORY ${gen})
    # Extra entry points from profile runs (--dump-misses), if any: gitignored.
    file(GLOB entry_files ${CMAKE_CURRENT_SOURCE_DIR}/entries*.txt)
    set(entry_args "")
    foreach(f ${entry_files})
        list(APPEND entry_args --entries ${f})
    endforeach()
    set(gen_sources ${gen}/recomp_table.c)
    math(EXPR last "${SB2020_FILES} - 1")
    foreach(i RANGE ${last})
        if(i LESS 10)
            list(APPEND gen_sources ${gen}/recomp_0${i}.c)
        else()
            list(APPEND gen_sources ${gen}/recomp_${i}.c)
        endif()
    endforeach()
    add_custom_command(
        OUTPUT ${gen_sources} ${gen}/recomp_common.h
        COMMAND sb2020_recomp ${source_args} --out ${gen} --files ${SB2020_FILES} ${entry_args}
        DEPENDS sb2020_recomp ${source_deps} ${entry_files}
        COMMENT "Recompiling the program"
        VERBATIM)
    target_sources(sb2020 PRIVATE ${gen_sources})
    target_include_directories(sb2020 PRIVATE ${gen})
    target_compile_definitions(sb2020 PRIVATE SB2020_RECOMPILED)
    if(NOT MSVC)
        set_source_files_properties(${gen_sources} PROPERTIES COMPILE_OPTIONS "-w")
    endif()
else()
    message(STATUS "sb2020: no SB2020_DISC or SB2020_GAME_DIR, building interpreter-only")
endif()

if(MSVC)
    target_compile_definitions(sb2020 PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(sb2020_ach_test PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(sb2020_disclib PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(sb2020_disc PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(sb2020 PRIVATE -Wall -Wextra)
    target_compile_options(sb2020_ach_test PRIVATE -Wall -Wextra)
    target_compile_options(sb2020_disclib PRIVATE -Wall -Wextra)
    target_compile_options(sb2020_disc PRIVATE -Wall -Wextra)
endif()
