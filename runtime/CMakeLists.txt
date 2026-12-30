cmake_minimum_required(VERSION 3.24)
project(uc2rt LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
if(ANDROID)
  option(UC2_BUILD_TESTS "Build the Catch2 tests (fetches Catch2)" OFF)
else()
  option(UC2_BUILD_TESTS "Build the Catch2 tests (fetches Catch2)" ON)
endif()

# Build directories live outside the checkout (R11); cargo's target dirs sit
# inside this CMake build dir, one per feature set so they never clobber.
set(UC2_REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
find_program(UC2_CARGO cargo REQUIRED)

file(GLOB_RECURSE UC2_RUST_SOURCES CONFIGURE_DEPENDS
    ${UC2_REPO_ROOT}/crates/uc2fs-ffi/src/*.rs
    ${UC2_REPO_ROOT}/crates/xdvdfs/src/*.rs
    ${UC2_REPO_ROOT}/crates/xbe/src/*.rs)
set(UC2_RUST_MANIFESTS
    ${UC2_REPO_ROOT}/Cargo.toml ${UC2_REPO_ROOT}/Cargo.lock
    ${UC2_REPO_ROOT}/crates/uc2fs-ffi/Cargo.toml
    ${UC2_REPO_ROOT}/crates/xdvdfs/Cargo.toml
    ${UC2_REPO_ROOT}/crates/xbe/Cargo.toml)

# uc2_cargo_staticlib(<variant> [<cargo feature args>...]) defines the IMPORTED
# static library uc2fs_ffi_<variant>, built by cargo into its own target dir.
function(uc2_cargo_staticlib variant)
  set(tdir ${CMAKE_BINARY_DIR}/cargo-${variant})
  # Android: the Rust staticlib is compiled for the phone's ABI, and bionic
  # has no librt/libutil/libgcc_s to link against.
  if(ANDROID)
    if(CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
      set(rust_target aarch64-linux-android)
    elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "armeabi-v7a")
      set(rust_target armv7-linux-androideabi)
    elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "x86_64")
      set(rust_target x86_64-linux-android)
    else()
      message(FATAL_ERROR "no Rust target for Android ABI ${CMAKE_ANDROID_ARCH_ABI}")
    endif()
    set(cargo_target_args --target ${rust_target})
    set(lib ${tdir}/${rust_target}/release/libuc2fs_ffi.a)
    set(rust_link_libs "m;dl;c")
  else()
    set(cargo_target_args "")
    set(lib ${tdir}/release/libuc2fs_ffi.a)
    set(rust_link_libs "gcc_s;util;rt;pthread;m;dl;c")
  endif()
  add_custom_command(
    OUTPUT ${lib}
    COMMAND ${UC2_CARGO} build --release -p uc2fs-ffi ${cargo_target_args} ${ARGN}
            --manifest-path ${UC2_REPO_ROOT}/Cargo.toml --target-dir ${tdir}
    DEPENDS ${UC2_RUST_SOURCES} ${UC2_RUST_MANIFESTS}
    COMMENT "cargo build uc2fs-ffi (${variant})"
    VERBATIM)
  add_custom_target(uc2fs_ffi_${variant}_build DEPENDS ${lib})
  add_library(uc2fs_ffi_${variant} STATIC IMPORTED GLOBAL)
  set_target_properties(uc2fs_ffi_${variant} PROPERTIES
      IMPORTED_LOCATION ${lib}
      INTERFACE_INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/include
      INTERFACE_LINK_LIBRARIES "${rust_link_libs}")
  add_dependencies(uc2fs_ffi_${variant} uc2fs_ffi_${variant}_build)
endfunction()

uc2_cargo_staticlib(prod)
if(UC2_BUILD_TESTS)
  uc2_cargo_staticlib(test --features test-builders)
endif()

function(uc2_warnings target)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
endfunction()

# The runtime library the generated game links against. Everything is hidden
# except what carries UC2RT_API and the guest hooks (hooks.cpp, below).
set(UC2RT_SOURCES
    src/log.cpp src/config.cpp src/game.cpp src/hooks.cpp src/profiler.cpp
    src/mem/guest_memory.cpp src/mem/phys_alloc.cpp src/mem/xbe_loader.cpp
    src/kernel/dispatch.cpp src/kernel/data_exports.cpp src/kernel/objects.cpp src/kernel/wait.cpp
    src/kernel/dpc.cpp src/kernel/handles.cpp src/kernel/critsec.cpp src/cpu/indirect.cpp src/cpu/eh.cpp
    src/cpu/token.cpp src/cpu/thread.cpp src/cpu/irql.cpp src/cpu/time.cpp src/cpu/cpuid.cpp
    src/cpu/ports.cpp src/cpu/fpstate.cpp src/fs/paths.cpp src/fs/vfs.cpp src/fs/ini_tweaks.cpp src/kernel/file_io.cpp
    src/kernel/mm.cpp src/kernel/rtl.cpp src/kernel/hal.cpp src/kernel/xc_crypto.cpp src/kernel/des.cpp src/kernel/bignum.cpp src/boot.cpp src/hw/mmio.cpp src/hw/apu.cpp src/hw/ac97.cpp src/hle/registry.cpp
  src/hle/movies.cpp src/hle/xapi.cpp src/hle/dsound.cpp src/hle/xinput.cpp src/hle/widescreen.cpp src/hle/content.cpp src/input/input.cpp src/hw/nic.cpp src/net/relay.cpp
    src/gpu/display.cpp src/gpu/pfifo.cpp src/gpu/kelvin.cpp src/gpu/vsh.cpp src/gpu/psh.cpp
    src/gpu/texture.cpp src/gpu/texpack.cpp src/gpu/vk_render.cpp src/gpu/gfx_settings.cpp src/gpu/scaler.cpp src/gpu/ssao.cpp src/gpu/bloom.cpp)
set(UC2RT_SOURCES_ABS "")
foreach(f ${UC2RT_SOURCES})
  list(APPEND UC2RT_SOURCES_ABS ${CMAKE_CURRENT_SOURCE_DIR}/${f})
endforeach()
add_library(uc2rt SHARED ${UC2RT_SOURCES})
target_include_directories(uc2rt PUBLIC include PRIVATE src)
# The window and renderer (M3): SDL3 and the Vulkan loader. Tests that build
# the runtime sources directly link uc2rt_deps too.
find_package(SDL3 REQUIRED CONFIG)
find_package(Vulkan REQUIRED)
find_package(PkgConfig REQUIRED)
# On Android (cross-compiled) there is no shaderc .pc file: the ARM64 build
# of libshaderc_combined.a is found through CMAKE_PREFIX_PATH.
if(ANDROID)
  find_path(SHADERC_INCLUDE_DIR shaderc/shaderc.h REQUIRED)
  find_library(SHADERC_LIBRARY NAMES shaderc_combined REQUIRED)
  add_library(uc2_shaderc UNKNOWN IMPORTED)
  set_target_properties(uc2_shaderc PROPERTIES
      IMPORTED_LOCATION "${SHADERC_LIBRARY}"
      INTERFACE_INCLUDE_DIRECTORIES "${SHADERC_INCLUDE_DIR}")
else()
  pkg_check_modules(SHADERC REQUIRED IMPORTED_TARGET shaderc)
  add_library(uc2_shaderc ALIAS PkgConfig::SHADERC)
endif()
if(NOT TARGET Vulkan::Vulkan)
  # Android's NDK sysroot has libvulkan.so but no Vulkan-Config to find it.
  # The stub for the minSdk API level lacks Vulkan 1.3 entry points, so the
  # caller passes one from a newer API level through VULKAN_LIBRARY.
  if(NOT VULKAN_LIBRARY)
    set(VULKAN_LIBRARY vulkan)
  endif()
  add_library(Vulkan::Vulkan UNKNOWN IMPORTED)
  set_target_properties(Vulkan::Vulkan PROPERTIES IMPORTED_LOCATION "${VULKAN_LIBRARY}")
endif()
# Settings (the launcher's settings.toml), the same library the launcher uses.
include(FetchContent)
FetchContent_Declare(tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG v3.4.0)
FetchContent_MakeAvailable(tomlplusplus)
# AMD FidelityFX Super Resolution 1 (MIT): its GLSL headers are compiled by
# the runtime into the upscaling and sharpening passes (gpu/scaler.cpp).
FetchContent_Declare(fidelityfx_fsr
    GIT_REPOSITORY https://github.com/GPUOpen-Effects/FidelityFX-FSR.git
    GIT_TAG v1.0.2
    SOURCE_SUBDIR no-cmake)
FetchContent_MakeAvailable(fidelityfx_fsr)
file(READ ${fidelityfx_fsr_SOURCE_DIR}/ffx-fsr/ffx_a.h UC2_FFX_A)
file(READ ${fidelityfx_fsr_SOURCE_DIR}/ffx-fsr/ffx_fsr1.h UC2_FFX_FSR1)
configure_file(src/gpu/ffx_embed.h.in ${CMAKE_CURRENT_BINARY_DIR}/gen/ffx_embed.h @ONLY)
include_directories(${CMAKE_CURRENT_BINARY_DIR}/gen)  # the runtime and its tests
add_library(uc2rt_deps INTERFACE)
target_link_libraries(uc2rt_deps INTERFACE SDL3::SDL3 Vulkan::Vulkan uc2_shaderc tomlplusplus::tomlplusplus)
target_link_libraries(uc2rt PRIVATE uc2fs_ffi_prod uc2rt_deps ${CMAKE_DL_LIBS})
# Keep the Rust staticlib's symbols internal; only the hooks and UC2RT_API are exported.
target_link_options(uc2rt PRIVATE -Wl,--exclude-libs,ALL)
uc2_warnings(uc2rt)
# The hooks must be visible to the game library; keep C linkage from guest.h.
set_source_files_properties(src/hooks.cpp src/cpu/indirect.cpp src/cpu/eh.cpp PROPERTIES COMPILE_OPTIONS -fvisibility=default)

if(ANDROID)
  target_sources(uc2rt PRIVATE src/gpu/mobile.cpp)
  option(UC2_THIN_LTO "Use ThinLTO in optimized Android builds" OFF)
  option(UC2_TRAIN "Collect runtime profiles for llvm-profdata" OFF)
  set(UC2_PROFILE "" CACHE FILEPATH "Merged runtime profile for Clang PGO")
  if(UC2_TRAIN AND UC2_PROFILE)
    message(FATAL_ERROR "Select either training or profile use")
  endif()
  if(UC2_THIN_LTO)
    target_compile_options(uc2rt PRIVATE "$<$<CONFIG:Release,RelWithDebInfo>:-flto=thin>")
    target_link_options(uc2rt PRIVATE "$<$<CONFIG:Release,RelWithDebInfo>:-flto=thin>")
  endif()
  if(UC2_TRAIN)
    target_compile_definitions(uc2rt PRIVATE UC2_TRAIN)
    target_compile_options(uc2rt PRIVATE -fprofile-instr-generate)
    target_link_options(uc2rt PRIVATE -fprofile-instr-generate)
  elseif(UC2_PROFILE)
    if(NOT EXISTS "${UC2_PROFILE}")
      message(FATAL_ERROR "Missing profile ${UC2_PROFILE}")
    endif()
    target_compile_options(uc2rt PRIVATE "-fprofile-instr-use=${UC2_PROFILE}")
  endif()
  set_property(SOURCE src/gpu/texture.cpp src/gpu/vk_render.cpp src/gpu/texpack.cpp
               APPEND PROPERTY COMPILE_OPTIONS "$<$<CONFIG:Release,RelWithDebInfo>:-O3>")
  # libmain.so: SDLActivity's dlsym("SDL_main") entry; renames our main().
  add_library(uc2_main_obj OBJECT src/main.cpp)
  target_include_directories(uc2_main_obj PRIVATE include src)
  set_target_properties(uc2_main_obj PROPERTIES COMPILE_DEFINITIONS "main=uc2_main")
  uc2_warnings(uc2_main_obj)
  add_library(main SHARED android_main.cpp $<TARGET_OBJECTS:uc2_main_obj>)
  target_link_libraries(main PRIVATE uc2rt)
  uc2_warnings(main)
else()
  add_executable(uc2-run src/main.cpp)
  target_link_libraries(uc2-run PRIVATE uc2rt)
  target_include_directories(uc2-run PRIVATE src)
  uc2_warnings(uc2-run)
endif()

if(UC2_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
