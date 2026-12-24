cmake_minimum_required(VERSION 3.20)
project(nfspu VERSION 1.0.2 LANGUAGES C)      # the version: exe properties, About box, log
# The PC build is the arithmetic reference: a multiply and an add are never fused into one operation
# (the guest's x87 code has no such operation), whatever the host processor offers.
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -ffp-contract=off")
endif()
set(CMAKE_C_STANDARD 11)

# Lifted game code, generated locally by tools/lifter from the image tools/bake_patch.py makes.
set(NFS5_GEN_DIR "${CMAKE_SOURCE_DIR}/_work/gen" CACHE PATH "Directory with lifted C sources")
file(GLOB NFS5_GEN_SOURCES CONFIGURE_DEPENDS "${NFS5_GEN_DIR}/nfs5_*.c")
if(NOT NFS5_GEN_SOURCES)
    message(FATAL_ERROR "No lifted sources in ${NFS5_GEN_DIR}. Run tools/lifter/lift.py first.")
endif()

add_library(x86core STATIC src/x86/x86.c)
target_include_directories(x86core PUBLIC src/x86)

add_library(nfs5_lifted STATIC ${NFS5_GEN_SOURCES})
target_link_libraries(nfs5_lifted PUBLIC x86core)
# function entry hook: crash trace and guest thread scheduling point (required)
target_compile_options(nfs5_lifted PRIVATE -include ${CMAKE_SOURCE_DIR}/src/x86/x86_trace.h)
# deterministic mode (NFS5_DET=1): call sites tick a virtual clock (x86.h); PC only
target_compile_definitions(nfs5_lifted PRIVATE X86_DET_TICKS)
# check build: traps when a lifted function returns with a register changed that tools/lifter/preserve.py
# proved it gives back unchanged
option(NFS5_CHECK_PRESERVE "check the lifter's preserved-register proofs at run time" OFF)
if(NFS5_CHECK_PRESERVE)
    target_compile_definitions(nfs5_lifted PRIVATE X86_CHECK_PRESERVE)
endif()

add_library(nfs5_runtime STATIC
    src/runtime/core.c src/runtime/galloc.c src/runtime/sched.c src/runtime/win_kernel.c src/runtime/win_misc.c
    src/runtime/win_more.c src/runtime/win_reg.c src/runtime/win_sock.c src/runtime/win_user.c src/runtime/win_module.c
    src/runtime/dinput.c src/runtime/autopilot.c src/runtime/native.c src/runtime/native_fast.c src/platform/net_bsd.c
    src/thrash/thrash.c src/thrash/gfxcap.c src/sound/dsound.c)
target_compile_definitions(nfs5_runtime PRIVATE GFX_CAPTURE)      # PC only: the driver-command capture (gfxcap.c)
target_include_directories(nfs5_runtime PUBLIC src/runtime src/thrash src/platform)
set_source_files_properties(src/runtime/native.c PROPERTIES INCLUDE_DIRECTORIES "${NFS5_GEN_DIR}")
target_link_libraries(nfs5_runtime PUBLIC x86core)

# Build id (tools/buildid.py): logged at start; rewritten only when something changed
find_program(NFS5_PYTHON NAMES python python3 REQUIRED)
set(NFS5_BUILD_ID_C "${CMAKE_BINARY_DIR}/build_id.c")
add_custom_target(nfs5_build_id ALL
    COMMAND ${NFS5_PYTHON} -I ${CMAKE_SOURCE_DIR}/tools/buildid.py ${NFS5_BUILD_ID_C}
    BYPRODUCTS ${NFS5_BUILD_ID_C}
    COMMENT "build id"
    VERBATIM)
set_source_files_properties(${NFS5_BUILD_ID_C} PROPERTIES GENERATED TRUE)

add_executable(nfspu ${NFS5_BUILD_ID_C} src/platform/pc/main_pc.c src/platform/pc/plat_pc.c src/platform/pc/gfx_gl.c
    src/platform/pc/input_sdl.c src/platform/pc/audio_sdl.c src/platform/pc/host_win.c src/platform/keyq.c)
target_compile_definitions(nfspu PRIVATE NFSPU_VERSION="${PROJECT_VERSION}")
target_link_libraries(nfspu PRIVATE nfs5_runtime nfs5_lifted nfs5_runtime SDL2 epoxy m pthread ws2_32)
add_dependencies(nfspu nfs5_build_id)
# release builds: a windowed program without a console; the log goes to USER/nfspu.log
option(NFS5_GUI "Windows: build without a console window" OFF)
if(WIN32 AND NFS5_GUI)
    target_link_options(nfspu PRIVATE -mwindows)
    target_compile_definitions(nfspu PRIVATE NFS5_GUI)
endif()
if(WIN32)       # icon, manifest, version and the About box's texts
    enable_language(RC)
    configure_file(src/platform/pc/res/nfspu.rc.in "${CMAKE_BINARY_DIR}/nfspu.rc" @ONLY)
    target_sources(nfspu PRIVATE "${CMAKE_BINARY_DIR}/nfspu.rc")
    set_source_files_properties("${CMAKE_BINARY_DIR}/nfspu.rc" PROPERTIES OBJECT_DEPENDS
        "${CMAKE_SOURCE_DIR}/assets/nfspu.ico;${CMAKE_SOURCE_DIR}/src/platform/pc/res/nfspu.manifest;${CMAKE_SOURCE_DIR}/LICENSE;${CMAKE_SOURCE_DIR}/NOTICE.md;${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md")
    target_link_libraries(nfspu PRIVATE dwmapi uxtheme gdi32 shell32 advapi32)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    # the lifted code is machine-made: silence style warnings
    target_compile_options(nfs5_lifted PRIVATE -fno-strict-aliasing -fwrapv -w)
    target_compile_options(x86core PRIVATE -Wall -Wextra -fno-strict-aliasing)
    target_compile_options(nfs5_runtime PRIVATE -Wall -Wextra -Wno-unused-parameter -fno-strict-aliasing)
endif()
