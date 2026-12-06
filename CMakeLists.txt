cmake_minimum_required(VERSION 3.20)
project(sb2020 LANGUAGES C CXX)

# neogeorecomp, patched for the Neo Geo CD (scripts/setup.sh).
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/neogeorecomp/src/cdbios.c)
    message(FATAL_ERROR "third_party/neogeorecomp is missing or unpatched: run scripts/setup.sh")
endif()
add_subdirectory(third_party/neogeorecomp EXCLUDE_FROM_ALL)

# The folder tools/extract_disc.py wrote (IPL.TXT and the files it lists).
# Without it the game builds interpreter-only.
set(SB2020_GAME_DIR "" CACHE PATH "Folder holding the disc's extracted files")
set(SB2020_FILES 8 CACHE STRING "Number of generated C files")

add_executable(sb2020_recomp src/recomp_main.c)
target_link_libraries(sb2020_recomp PRIVATE m68krecomp_core)

add_executable(sb2020 src/main.c)
target_link_libraries(sb2020 PRIVATE neogeorecomp)

if(SB2020_GAME_DIR)
    get_filename_component(game_dir ${SB2020_GAME_DIR} ABSOLUTE BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
    if(NOT EXISTS ${game_dir}/IPL.TXT)
        message(FATAL_ERROR "${game_dir} has no IPL.TXT: run tools/extract_disc.py first")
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
        COMMAND sb2020_recomp --game-path ${game_dir} --out ${gen} --files ${SB2020_FILES} ${entry_args}
        DEPENDS sb2020_recomp ${game_dir}/IPL.TXT ${game_dir}/030_P1.PRG ${entry_files}
        COMMENT "Recompiling the program")
    target_sources(sb2020 PRIVATE ${gen_sources})
    target_include_directories(sb2020 PRIVATE ${gen})
    target_compile_definitions(sb2020 PRIVATE SB2020_RECOMPILED)
    if(NOT MSVC)
        set_source_files_properties(${gen_sources} PROPERTIES COMPILE_OPTIONS "-w")
    endif()
else()
    message(STATUS "sb2020: no SB2020_GAME_DIR, building interpreter-only")
endif()

if(MSVC)
    target_compile_definitions(sb2020 PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
