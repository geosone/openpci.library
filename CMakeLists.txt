# openpci.library for 68k AmigaOS, built with m68k-amigaos-gcc, with the back end for a PCI bridge of the
# Phase5 G-REX kind (GrexOpenPci/), the three OpenPciInfo tools, lspci and PCIScan (tools/) and cybpci.library (cybpci/:
# the interface of the Phase5 G-REX PCI library as a layer on top of openpci.library).
#
#   cmake -S . -B build && cmake --build build
#
# Options / cache variables:
#   M68K_BIN      directory with m68k-amigaos-gcc (default /opt/amiga/bin)
#   OPENPCI_OUT   where the results go (default <build directory>/out)
#   OPENPCI_TOOLS build the tools too (default ON)
#   OPENPCI_CYBPCI build cybpci.library too (default ON)
#
# The compiler is called directly (the library is built without C library and start-up code, so that it can
# also be started from a ROM); no CMake toolchain file is needed. Can be used with add_subdirectory().
# The original SAS/C and MorphOS build files (smakefile, makefile) are untouched.
cmake_minimum_required(VERSION 3.16)
project(openpci.library NONE)

set(M68K_BIN "/opt/amiga/bin" CACHE PATH "Directory with the m68k-amigaos GCC")
set(OPENPCI_OUT "${CMAKE_CURRENT_BINARY_DIR}/out" CACHE PATH "Directory for openpci.library and the tools")
option(OPENPCI_TOOLS "Build the OpenPciInfo tools and lspci" ON)
option(OPENPCI_CYBPCI "Build cybpci.library" ON)

find_program(OPENPCI_CC m68k-amigaos-gcc HINTS "${M68K_BIN}")
if(NOT OPENPCI_CC)
    message(FATAL_ERROR "m68k-amigaos-gcc not found (set M68K_BIN)")
endif()
set(S "${CMAKE_CURRENT_SOURCE_DIR}")
set(OPENPCI_ENV ${CMAKE_COMMAND} -E env "PATH=${M68K_BIN}:$ENV{PATH}")

# openpci.c first: its first function makes the file return at once when it is started as a program
set(OPENPCI_SOURCES
    openpci.c openpcifunctable.c pcibus.c pci_find.c pci_in_out.c pci_interrupt.c pci_readwrite_config.c
    pci_set_master.c pci_allocfree_dma_mem.c pci_logictophysic_addr.c pci_obtainrelease_card.c
    GrexOpenPci/GrexWrapper.c GrexOpenPci/pcicore.c)
list(TRANSFORM OPENPCI_SOURCES PREPEND "${S}/")
file(GLOB OPENPCI_HEADERS "${S}/*.h" "${S}/GrexOpenPci/*.h" "${S}/libraries/*.h" "${S}/internlibraries/*.h")

add_custom_command(
    OUTPUT "${OPENPCI_OUT}/openpci.library"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENPCI_OUT}"
    COMMAND ${OPENPCI_ENV} "${OPENPCI_CC}" -m68020-60 -O1 -fno-toplevel-reorder -nostartfiles -nostdlib
            -D__GrexWrapper__ "-I${S}" -o "${OPENPCI_OUT}/openpci.library" ${OPENPCI_SOURCES} -lgcc
    DEPENDS ${OPENPCI_SOURCES} ${OPENPCI_HEADERS}
    COMMENT "openpci.library (68k, back end for a bridge of the G-REX kind)"
    VERBATIM)
add_custom_target(openpci ALL DEPENDS "${OPENPCI_OUT}/openpci.library")

# The tools: device list; the same with a hex dump of the configuration space; the same with a test of
# obtain / release. They use the C library and the call headers in gcc-include/ (generated from
# fd/openpci_lib.fd with fd2sfd and sfdc).
if(OPENPCI_TOOLS)
    set(OPENPCI_TOOL_FILES)
    foreach(pair "openpciinfo:OpenPciInfo" "openpciinfo_HexDumpPCI:OpenPciInfoHexDump"
                 "openpciinfo_TstObtainRelease:OpenPciInfoObtain")
        string(REPLACE ":" ";" pair "${pair}")
        list(GET pair 0 dir)
        list(GET pair 1 name)
        file(GLOB tool_headers "${S}/${dir}/*.h" "${S}/gcc-include/*/*.h")
        add_custom_command(
            OUTPUT "${OPENPCI_OUT}/${name}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENPCI_OUT}"
            COMMAND ${OPENPCI_ENV} "${OPENPCI_CC}" -noixemul -m68020 -O1 "-I${S}/gcc-include" "-I${S}" "-I${S}/${dir}"
                    -o "${OPENPCI_OUT}/${name}" "${S}/${dir}/OpenPciInfo.c"
            DEPENDS "${S}/${dir}/OpenPciInfo.c" ${tool_headers}
            COMMENT "${name} (tool of openpci.library)"
            VERBATIM)
        list(APPEND OPENPCI_TOOL_FILES "${OPENPCI_OUT}/${name}")
    endforeach()
    # lspci: device list in the manner of the pciutils program; PCIScan: the same devices in the layout of
    # the G-REX scan tool
    file(GLOB own_tool_headers "${S}/libraries/*.h" "${S}/gcc-include/*/*.h" "${S}/tools/*.h")
    foreach(pair "lspci:lspci" "pciscan:PCIScan")
        string(REPLACE ":" ";" pair "${pair}")
        list(GET pair 0 source)
        list(GET pair 1 name)
        add_custom_command(
            OUTPUT "${OPENPCI_OUT}/${name}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENPCI_OUT}"
            COMMAND ${OPENPCI_ENV} "${OPENPCI_CC}" -noixemul -m68020 -O1 -Wall "-I${S}/gcc-include" "-I${S}"
                    -o "${OPENPCI_OUT}/${name}" "${S}/tools/${source}.c"
            DEPENDS "${S}/tools/${source}.c" ${own_tool_headers}
            COMMENT "${name} (tool of openpci.library)"
            VERBATIM)
        list(APPEND OPENPCI_TOOL_FILES "${OPENPCI_OUT}/${name}")
    endforeach()
    add_custom_target(openpci_tools ALL DEPENDS ${OPENPCI_TOOL_FILES})
endif()

# cybpci.library: built like openpci.library itself, so that it can be started from a ROM too
if(OPENPCI_CYBPCI)
    add_custom_command(
        OUTPUT "${OPENPCI_OUT}/cybpci.library"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENPCI_OUT}"
        COMMAND ${OPENPCI_ENV} "${OPENPCI_CC}" -m68020-60 -O1 -Wall -Wno-pointer-sign -fno-toplevel-reorder
                -nostartfiles -nostdlib -o "${OPENPCI_OUT}/cybpci.library" "${S}/cybpci/cybpci.c" -lgcc
        DEPENDS "${S}/cybpci/cybpci.c" "${S}/libraries/openpci.h"
        COMMENT "cybpci.library (interface of the Phase5 G-REX library, on top of openpci.library)"
        VERBATIM)
    add_custom_target(cybpci ALL DEPENDS "${OPENPCI_OUT}/cybpci.library")
endif()
