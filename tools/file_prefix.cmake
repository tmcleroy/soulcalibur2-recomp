# SPDX-License-Identifier: GPL-3.0-or-later
# Included into the game's build (tools/build_game.py, CMAKE_PROJECT_INCLUDE): the builder's own folders kept out of
# the programs. __FILE__ (in the runtime's messages and asserts) and debug paths are written relative to the
# repository, so a release names no one's home folder.
if(SC2_SOURCE_ROOT)
    add_compile_options("-ffile-prefix-map=${SC2_SOURCE_ROOT}=.")
endif()
# Android: the game is a library there, and a library's calls to its own functions and reads of its own globals (the
# translated code's registers among them) went through the dynamic linker's tables, which a program's never do: bound
# directly, as in a program (nothing outside the library replaces them)
if(ANDROID)
    add_compile_options(-fno-semantic-interposition)
    add_link_options(-Wl,-Bsymbolic)
endif()
# Switchres (GPL-2.0-or-later; recomp-common's switchres.cmake, downloaded and linked in statically on Windows and Linux): the
# arcade monitor's modes made at the Xbox's exact rate (runtime/sc2_crt.cpp, recomp-common's arcade_screen.h). Linked
# into the game's program once the runtime's CMakeLists has made it, at the end of its folder (the project at the top
# only, not those it fetches)
if(SC2_SOURCE_ROOT AND CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR AND NOT SC2_SWITCHRES)
    set(SC2_SWITCHRES ON)
    include("${SC2_SOURCE_ROOT}/recomp-common/switchres.cmake")
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL recomp_switchres recomp_program_runner)
endif()
# Windows: the game's manifest (launcher/windows/utf8.manifest: a folder named in any language opens), put in the
# program once the runtime's CMakeLists has made it, as above
if(WIN32 AND SC2_SOURCE_ROOT AND CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR AND NOT SC2_MANIFEST)
    set(SC2_MANIFEST "${SC2_SOURCE_ROOT}/launcher/windows/utf8.manifest")
    enable_language(RC)
    configure_file("${SC2_SOURCE_ROOT}/launcher/windows/manifest.rc.in" "${CMAKE_BINARY_DIR}/manifest.rc" @ONLY)
    set_property(SOURCE "${CMAKE_BINARY_DIR}/manifest.rc" PROPERTY OBJECT_DEPENDS "${SC2_MANIFEST}")
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL
        target_sources recomp_program_runner PRIVATE "${CMAKE_BINARY_DIR}/manifest.rc")
endif()
