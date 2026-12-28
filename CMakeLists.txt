cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(NOT DEFINED ENV{VITASDK})
        message(FATAL_ERROR "VITASDK is not set")
    endif()
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain")
endif()

project(PowerMenuPlus VERSION 1.0.1 LANGUAGES C CXX ASM)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

add_executable(PowerMenuPlus src/main.c src/updater.cpp src/sysmem_stub.S)
# No C runtime inside SceShell. C17: taiHEN's TAI_CONTINUE doesn't compile as
# C23, which GCC 15 and later take by default.
target_compile_options(PowerMenuPlus PRIVATE
    "$<$<COMPILE_LANGUAGE:C>:-std=gnu17;-O2;-fno-builtin;-Wall;-Wextra>"
    "$<$<COMPILE_LANGUAGE:CXX>:-O2;-fno-rtti;-fno-exceptions;-fno-unwind-tables;-fno-builtin;-fno-threadsafe-statics;-Wall;-Wextra>")
target_compile_definitions(PowerMenuPlus PRIVATE PMP_VERSION="${PROJECT_VERSION}")
target_link_options(PowerMenuPlus PRIVATE -nostartfiles -nostdlib -Wl,--defsym=__sce_headroom=0x1000)
target_link_libraries(PowerMenuPlus
    taihen_stub
    SceLibKernel_stub
    SceIofilemgr_stub
    SceKernelModulemgr_stub
    SceKernelThreadMgr_stub
    SceRegistryMgr_stub
    SceVshBridge_stub
    gcc)
vita_create_self(PowerMenuPlus.suprx PowerMenuPlus
    CONFIG ${CMAKE_CURRENT_SOURCE_DIR}/exports.yml UNSAFE)

# Every make: everything the plugin reaches in Sony's code must be there on
# every firmware from 3.60 to 3.74, read from each firmware's own files. The
# plugin's own search for Sony's restart runs on each SceShell here (tests),
# and the shared firmware check does the rest. make fails if not.
# Without the firmware files: -DFIRMWARE_CHECK=OFF.
option(FIRMWARE_CHECK "Check against every firmware's own files" ON)
set(FIRMWARE_TOOLS "$ENV{HOME}/Downloads/vita-firmware/tools" CACHE PATH "The shared firmware check's folder")
if(FIRMWARE_CHECK)
    if(NOT EXISTS "${FIRMWARE_TOOLS}/check_firmwares.py")
        message(FATAL_ERROR "No firmware check in ${FIRMWARE_TOOLS}: set -DFIRMWARE_TOOLS=<folder>, or -DFIRMWARE_CHECK=OFF to build without it")
    endif()
    find_program(HOST_CC cc REQUIRED NO_CMAKE_FIND_ROOT_PATH)
    add_custom_target(check_sony_code ALL
        COMMAND ${HOST_CC} -Wall -Wextra -o ${CMAKE_CURRENT_BINARY_DIR}/check_sony_code_pc ${CMAKE_SOURCE_DIR}/tests/check_sony_code.c
        COMMAND ${CMAKE_CURRENT_BINARY_DIR}/check_sony_code_pc ${FIRMWARE_TOOLS}/..
        VERBATIM)
    add_custom_target(check_firmwares ALL
        COMMAND python3 -B ${FIRMWARE_TOOLS}/check_firmwares.py --project ${CMAKE_SOURCE_DIR}
                --elf ${CMAKE_CURRENT_BINARY_DIR}/PowerMenuPlus.velf --battery
        VERBATIM)
    add_dependencies(check_firmwares PowerMenuPlus-velf)
endif()

# Every make: Sony's functions take floats in the FPU's registers, and an SDK
# built for "softfp" passes them elsewhere, so every such call must say so
# (src/paf_call.h), and the ones that once didn't (tests/calls) must still be
# caught. make fails if not.
add_custom_target(check_calls ALL
    COMMAND python3 -B ${CMAKE_SOURCE_DIR}/tests/calls/check_calls.py ${CMAKE_SOURCE_DIR}/src ${CMAKE_CXX_COMPILER}
    VERBATIM)

# Every make: an update is only installed when it came down whole: the updater's
# own download code, built for this computer and given one cut at every length
# (tests/updates). make fails if one would be installed.
find_program(HOST_CXX NAMES c++ clang++ g++ NO_CMAKE_FIND_ROOT_PATH REQUIRED)
add_custom_target(check_updates ALL
    COMMAND python3 -B ${CMAKE_SOURCE_DIR}/tests/updates/check_download.py ${CMAKE_SOURCE_DIR}/src/updater.cpp ${HOST_CXX}
    VERBATIM)

# Every make: the check that the three buttons stand dead centre in a column
# must still catch what it once let through (tests/centring). make log runs it
# on each new screenshot of the screen.
add_custom_target(check_centring ALL
    COMMAND python3 -B ${CMAKE_SOURCE_DIR}/tools/check_centring.py --battery
    VERBATIM)

# make release: the plugin into release/, the copy the updater downloads
# (src/updater.cpp). Commit it, then make the GitHub release with its tag.
add_custom_target(release
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target all
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/release
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/PowerMenuPlus.suprx ${CMAKE_SOURCE_DIR}/release/PowerMenuPlus.suprx
    COMMAND ${CMAKE_COMMAND} -E echo "release/PowerMenuPlus.suprx is ${PROJECT_VERSION}.")

# make send: the plugin to the Vita's ur0:tai over VitaShell's FTP (SELECT in
# VitaShell), and its line in config.txt the first time (backed up in
# build/vita_backup). make log: its log into build/ over FTP; in VitaShell's USB
# mode, the new screenshots instead.
# Set once with: cmake -DVITA_IP=<the IP VitaShell shows> ..
set(VITA_IP "" CACHE STRING "The PS Vita's IP, as VitaShell's FTP screen shows it")
if(VITA_IP)
    add_custom_target(send
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target all
        COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send.sh ${VITA_IP} ${CMAKE_BINARY_DIR}
        COMMAND ${CMAKE_COMMAND} -E echo "Sent ${PROJECT_VERSION}. Restart the Vita to load it.")
    add_custom_target(log
        COMMAND sh ${CMAKE_SOURCE_DIR}/tools/fetch_log.sh ${VITA_IP} ${CMAKE_BINARY_DIR})
endif()
