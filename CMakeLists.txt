cmake_minimum_required(VERSION 3.28)
project(ps3base LANGUAGES C CXX)

# ps3base v2 -- a generic static-recompilation runtime for PS3 titles.
#
# This tree was forked from GoWA-pc and hollowed out: everything that was about
# God of War lives behind game/profile.* and is only compiled when a profile
# says so. What remains is the generic machine -- PPU/SPU execution, the LV2
# kernel, the VFS, the RSX front end -- and the generated code for whatever
# title you point it at.
#
# The two inputs are produced from your own files by tools/setup.py:
#   PS3BASE_GAME_DIR  the decrypted executable and its images
#   PS3BASE_FW_DIR    the decrypted firmware modules
# Neither is tracked. When they are absent configuration stops with a message
# that names what is missing, rather than failing later in the build.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
foreach(lang C CXX)
    string(REPLACE "/Ob1" "/Ob2" CMAKE_${lang}_FLAGS_RELWITHDEBINFO "${CMAKE_${lang}_FLAGS_RELWITHDEBINFO}")
endforeach()

set(PS3BASE_GENERATED_DIR "${CMAKE_SOURCE_DIR}/out/ppu" CACHE PATH "Directory with generated PPU sources")
set(PS3BASE_GENERATED_OPT "-O2" CACHE STRING "Optimization level for generated code")
set(PS3BASE_SPU_OPT "-O2" CACHE STRING "Optimization level for generated SPU code")
set(PS3BASE_BUILD_ID "" CACHE STRING "Build identity string; tools/gen_build_id.py prints one. Empty uses the header's 'unversioned'.")

if(MSVC)
    set(PS3BASE_CLANG /clang:)
    set(PS3BASE_EH /EHsc)
    set(PS3BASE_NOEH /GR- /EHs-c-)
else()
    set(PS3BASE_CLANG "")
    set(PS3BASE_EH "")
    set(PS3BASE_NOEH -fno-rtti -fno-exceptions)
endif()
set(PS3BASE_ARCH_FLAGS ${PS3BASE_CLANG}-march=x86-64-v3 ${PS3BASE_CLANG}-ffp-contract=off ${PS3BASE_CLANG}-fno-strict-aliasing)

# codewatch.cpp is the write-side guard that rsv::store_range calls into. It has
# to live in the same library: the small test binaries link reservation.cpp and
# would otherwise see an undefined reference to the guard's entry point.
# symbols.cpp is here for the same reason since the merge of gta-xbox-runtime:
# codewatch's report() names the guest address through symbols::of(), so every
# test that links codewatch.cpp needs the definition too. It was only in
# ps3base_platform before, which is the platform-only build.
add_library(ps3base_ppu_ops STATIC runtime/src/ppu_ops.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/log.cpp runtime/src/host.cpp)
target_include_directories(ps3base_ppu_ops PUBLIC runtime/include "${CMAKE_SOURCE_DIR}/out/include")
target_compile_options(ps3base_ppu_ops PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_EH})

# ---------------------------------------------------------------------------
# PS3BASE_PLATFORM_ONLY: the platform core alone, with the tests that pin it.
#
# The platform layer -- guest memory, host threads, guest fibres, the crash
# reporter, the clocks -- is what a new host has to port: Windows x64 today, an
# application package on a console tomorrow. It is also the only part of this
# tree that can be built and tested WITHOUT lifting a title, because a full
# configure refuses to run without the generated PPU sources (by design: the
# export gate is there so an incomplete lift cannot be mistaken for a working
# build).
#
#   cmake -B build-platform -DPS3BASE_PLATFORM_ONLY=ON
#   cmake --build build-platform -j 4
#   ctest --test-dir build-platform --output-on-failure
#
# The Windows cross-check uses the same option and a toolchain file:
#   cmake -B build-win -DPS3BASE_PLATFORM_ONLY=ON \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake
#
# It stops the configure here: everything below -- glslang, Vulkan, SDL, the
# lifted sources, the renderer, the launcher -- is not part of this surface.
# ---------------------------------------------------------------------------
option(PS3BASE_PLATFORM_ONLY "Build only the platform core (guest memory, threads, fibres, crash, clocks) and its tests" OFF)
if(PS3BASE_PLATFORM_ONLY)
    if(WIN32)
        # WaitOnAddress/WakeByAddress* (host::wait_on) are Windows 8 declarations
        # that the SDK hides behind the Windows version macro; winmm is
        # timeBeginPeriod (init_timers), dbghelp is the crash reporter's walker.
        target_compile_definitions(ps3base_ppu_ops PUBLIC _WIN32_WINNT=0x0A00)
        # synchronization is WaitOnAddress/WakeByAddress* (wait_on); the MSVC SDK
        # carries them in that library, and a mingw build needs it named.
        target_link_libraries(ps3base_ppu_ops PUBLIC winmm dbghelp synchronization)
    else()
        target_link_libraries(ps3base_ppu_ops PUBLIC pthread ${CMAKE_DL_LIBS})
    endif()
    enable_testing()

    # The memory core: exactly what the full build compiles into
    # ps3base_ppu_ops, plus the two files only some tests need. Kept explicit
    # rather than globbed, so the platform surface cannot grow by accident.
    set(PS3BASE_PLATFORM_SOURCES
        runtime/src/ppu_ops.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp
        runtime/src/backtrace_port.cpp runtime/src/symbols.cpp runtime/src/memory.cpp
        runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/log.cpp
        runtime/src/host.cpp runtime/src/hostsleep.cpp)
    add_library(ps3base_platform STATIC ${PS3BASE_PLATFORM_SOURCES})
    target_include_directories(ps3base_platform PUBLIC runtime/include)
    target_compile_options(ps3base_platform PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_EH})
    target_link_libraries(ps3base_platform PUBLIC ps3base_ppu_ops)

    if(WIN32)
        # PE/COFF has no weak data reference: see tests/platform_image_table.cpp.
        set(PS3BASE_PLATFORM_IMAGE_TABLE tests/platform_image_table.cpp)
    else()
        set(PS3BASE_PLATFORM_IMAGE_TABLE "")
    endif()

    # A game tree carried over from an older runtime may not have every test
    # below: the platform work adds them over time. A missing SOURCE is a
    # different thing from a failing test, so it is named and skipped -- a gate
    # that stops on a test it does not have teaches the reader nothing about the
    # platform. The skip is printed, never silent.
    function(ps3base_platform_test name)
        set(missing "")
        foreach(src ${ARGN})
            if(NOT EXISTS "${CMAKE_SOURCE_DIR}/${src}")
                list(APPEND missing ${src})
            endif()
        endforeach()
        if(missing)
            message(STATUS "platform: skip ${name} (missing ${missing})")
            return()
        endif()
        add_executable(${name} ${ARGN} ${PS3BASE_PLATFORM_IMAGE_TABLE})
        target_include_directories(${name} PRIVATE runtime/include runtime/src)
        target_compile_options(${name} PRIVATE ${PS3BASE_ARCH_FLAGS})
        target_link_libraries(${name} PRIVATE ps3base_platform)
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    ps3base_platform_test(platform_contract tests/platform_contract.cpp)
    ps3base_platform_test(memory_map tests/memory_map.cpp)
    ps3base_platform_test(memspace tests/memspace.cpp runtime/src/cycles.cpp)
    ps3base_platform_test(write_paths tests/write_paths.cpp)
    ps3base_platform_test(lock_counter tests/lock_counter.cpp)
    ps3base_platform_test(reservation_increment tests/reservation_increment.cpp)
    ps3base_platform_test(reservation_line tests/reservation_line.cpp)
    ps3base_platform_test(guest_spinlock tests/guest_spinlock.cpp)
    ps3base_platform_test(stack_budget tests/stack_budget.cpp)
    ps3base_platform_test(lv2_clock tests/lv2_clock.cpp)
    # hook_flags is NOT here on purpose: it builds its own image table to prove
    # the per-image arrays stay in bounds, so it must not be given the empty one.
    ps3base_platform_test(fiber_stack tests/fiber_stack.cpp)
    # cellFiber is the one HLE module the platform owns: it starts a guest fibre
    # on a host stack, and that is the part with no POSIX equivalent on Windows.
    ps3base_platform_test(cellfiber_contract tests/cellfiber_contract.cpp runtime/src/hle/cellFiber.cpp)
    # var_import: an export's kind decides whether opd is an OPD or the data
    # address. Self-contained: the entries are built in the test, no lift needed.
    ps3base_platform_test(var_import tests/var_import.cpp)

    message(STATUS "PS3BASE_PLATFORM_ONLY: platform core and ${CMAKE_SYSTEM_NAME} tests only")
    return()
endif()

file(GLOB GOWA_RUNTIME_SOURCES CONFIGURE_DEPENDS runtime/src/*.cpp runtime/src/lv2/*.cpp runtime/src/hle/*.cpp runtime/src/media/*.cpp runtime/src/spu/*.cpp runtime/src/spu/edge/*.cpp runtime/src/spu/renjob/*.cpp runtime/src/spu/scream/*.cpp runtime/src/spu/cloth/*.cpp runtime/src/spu/shadows/*.cpp runtime/src/spu/meshprep/*.cpp runtime/src/spu/pm/*.cpp runtime/src/spu/edgejob/*.cpp runtime/src/spu/meshhier/*.cpp runtime/src/spu/anim/*.cpp runtime/src/spu/tasks/*.cpp runtime/src/spu/mpjob/*.cpp runtime/src/jobsys/*.cpp runtime/src/rsx/*.cpp runtime/src/gpu/*.cpp runtime/src/platform/*.cpp runtime/src/crypto/*.cpp runtime/src/game/*.cpp)

# The God of War SPU job rewrites. They are registered only by
# spu::install_gowa_natives(), whose whole body is inside
# `#ifdef PS3BASE_PROFILE_GOWA` -- and no build defines that macro, so on every
# configuration in this tree the function is empty and none of these files is
# ever reached. They still compiled and linked on every build, 5.8k lines of
# them. OFF measures what they cost; ON is the default because turning code off
# by default is a decision for whoever ships the other title, not for this
# build. Files with an external reference (edge_gpu, renjob, pm, the
# adapters) are always kept: the renderer and the job system call into them.
option(PS3BASE_GOWA_SPU_NATIVES "Compile the God of War SPU job rewrites" ON)
if(NOT PS3BASE_GOWA_SPU_NATIVES)
    list(REMOVE_ITEM GOWA_RUNTIME_SOURCES
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/cloth/cloth_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/scream/scj_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/scream/scream_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/shadows/shadows_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/meshprep/meshprep_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/tasks/tk_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/mpjob/mpj_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/meshhier/mh_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/anim/an_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edgejob/ej_adapters.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_cull.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_index_fast.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_native.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_ovl.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_ovl_probe.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_skin.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_softbody.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_vcomp.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_vdecomp.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_xform.cpp"
        "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_adapters.cpp")
endif()
# small test binaries link memory.cpp and reservation.cpp directly, and
# pgw::write would otherwise be an undefined reference there. It is removed from
# the GLOB for the same reason codewatch.cpp is -- defining it twice breaks every
# link.
list(REMOVE_ITEM GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/ppu_ops.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/main.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/reservation.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/log.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/host.cpp")

# The GTA profile is compiled only into the one build that IS GTA, the UWP DLL,
# and not into the shared runtime object library. Two reasons, and the second is
# the one that cost a boot: (1) the object library is also linked by the plain
# `ps3base` executable and by `spu_live`, so a definition applied there would
# give them a profile they are not; (2) without this removal the file is always
# in the glob and registers its profile on every build, main.cpp then sees
# exactly one profile, auto-selects it, find_image("gta") fails on any other
# title's manifest and main returns 1 before loading liblv2. It is added back
# explicitly, with PS3BASE_PROFILE_GTA, by the UWP target below.
# profile_gowa.cpp keeps its own #ifdef because GoWA is the reference profile.
list(REMOVE_ITEM GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/game/profile_gta.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/game/profile_lego.cpp")


set(PS3BASE_SPU_NATIVE_GEN_DIR "${CMAKE_SOURCE_DIR}/out/gen/spu" CACHE PATH "Directory with generated native SPU sources (tools/setup.py)")
set(GOWA_SPU_ROUNDING_SUBDIRS edge renjob scream cloth shadows meshprep jwhole)
# The generated code and the game's own images are produced from the user's
# files and are never tracked, so their absence is a configuration error that
# has to name what is missing. A GLOB over an empty directory would otherwise
# yield a library with no sources and a link error hundreds of lines later.
if(NOT EXISTS "${PS3BASE_GENERATED_DIR}/table.cpp")
    message(FATAL_ERROR
        "No generated PPU code in ${PS3BASE_GENERATED_DIR}.\n"
        "These sources come from your own disc and are never tracked:\n"
        "  python3 tools/setup.py --steps ppu --elf <decrypted title.elf>\n"
        "See docs/setup.md for the full sequence.")
endif()
# Say WHICH seeds the generated code was lifted from, and warn when an input is
# newer than the lift. A lift is a pure function of (ELF, seeds, switch tables,
# images.json); if one of those changed and the generated code did not, the
# binary describes a different title than the one on disk. That happened on
# 2026-11-13: out-rdr/ppu had no f_00b58430 (the cellFiber entry the title calls)
# and nothing in the build said so.
execute_process(
    COMMAND python3 "${CMAKE_SOURCE_DIR}/tools/lift_stamp.py" "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE PS3BASE_LIFT_STAMP
    ERROR_QUIET)
if(PS3BASE_LIFT_STAMP)
    string(STRIP "${PS3BASE_LIFT_STAMP}" PS3BASE_LIFT_STAMP)
    message(STATUS "${PS3BASE_LIFT_STAMP}")
endif()
if(NOT EXISTS "${PS3BASE_SPU_NATIVE_GEN_DIR}/generated.txt")
    message(FATAL_ERROR
        "No generated SPU natives in ${PS3BASE_SPU_NATIVE_GEN_DIR}.\n"
        "They come from your own SPU blocks:\n"
        "  python3 tools/setup.py --steps spu --elf <decrypted title.elf>\n"
        "A title with no SPU natives can still build: create this stamp as an\n"
        "empty file to say so explicitly:\n"
        "  mkdir -p ${PS3BASE_SPU_NATIVE_GEN_DIR} && : > ${PS3BASE_SPU_NATIVE_GEN_DIR}/generated.txt")
endif()
file(GLOB GOWA_SPU_GEN_SUBDIRS LIST_DIRECTORIES true RELATIVE "${PS3BASE_SPU_NATIVE_GEN_DIR}" "${PS3BASE_SPU_NATIVE_GEN_DIR}/*")
set(GOWA_SPU_GEN_SOURCES)
foreach(sub ${GOWA_SPU_GEN_SUBDIRS})
    if(NOT IS_DIRECTORY "${PS3BASE_SPU_NATIVE_GEN_DIR}/${sub}")
        continue()
    endif()
    file(GLOB gen_srcs CONFIGURE_DEPENDS "${PS3BASE_SPU_NATIVE_GEN_DIR}/${sub}/*.cpp")
    file(GLOB own_srcs CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/spu/${sub}/*.cpp")
    set_source_files_properties(${gen_srcs} PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/runtime/src/spu/${sub}")
    set_source_files_properties(${own_srcs} PROPERTIES INCLUDE_DIRECTORIES "${PS3BASE_SPU_NATIVE_GEN_DIR}/${sub};${CMAKE_SOURCE_DIR}/runtime/src/spu/${sub}")
    if(sub IN_LIST GOWA_SPU_ROUNDING_SUBDIRS)
        set_source_files_properties(${gen_srcs} PROPERTIES COMPILE_OPTIONS "${PS3BASE_CLANG}-frounding-math")
    endif()
    list(APPEND GOWA_SPU_GEN_SOURCES ${gen_srcs})
endforeach()
file(GLOB GOWA_JWHOLE_GEN CONFIGURE_DEPENDS "${PS3BASE_SPU_NATIVE_GEN_DIR}/jwhole/*.cpp")
if(GOWA_JWHOLE_GEN)
    set_source_files_properties(${GOWA_JWHOLE_GEN} PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/runtime/src/spu/renjob;${CMAKE_SOURCE_DIR}/runtime/src/jobsys")
endif()
file(GLOB GOWA_JOBSYS_OWN CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/jobsys/*.cpp")
set_source_files_properties(${GOWA_JOBSYS_OWN} PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/runtime/src;${CMAKE_SOURCE_DIR}/runtime/src/jobsys;${CMAKE_SOURCE_DIR}/runtime/src/spu/renjob;${PS3BASE_SPU_NATIVE_GEN_DIR}/jwhole")
# The GoWA SPU natives are handwritten rewrites of THIS title's jobs and need
# headers generated from its own SPU blocks. For a different disc they do not
# exist, so only the files that actually include a generated header are dropped;
# their SPU work then falls back to the AOT lifter. Everything else in those
# directories (the job syscall plumbing) stays, because the runtime links it.
# Only files whose #include names a generated header (_gen.h / _gen.inc) are
# dropped. A plain substring scan also matched files that merely mention the
# word in a comment and whose symbols the runtime needs, which broke the link.
# The check runs in Python: the CMake regex engine cannot express the character
# class for an include directive cleanly (it errors out on "[<").
execute_process(
    COMMAND python3 "${CMAKE_SOURCE_DIR}/tools/gen_dep_filter.py" "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE GOWA_GEN_DEP_FILES)
string(REPLACE "
" ";" GOWA_GEN_DEP_FILES "${GOWA_GEN_DEP_FILES}")
foreach(f ${GOWA_GEN_DEP_FILES})
    if(f)
        list(REMOVE_ITEM GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/${f}")
    endif()
endforeach()
# The job registry registers this title's own SPU modules, keyed by its block
# table. For a different disc that table has no meaning, so the registrar goes
# too -- its static initialisers would otherwise run against nothing at startup
# and fault before main().
list(REMOVE_ITEM GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/jobsys/jobs_modules.cpp")
# The generated table predates some optional tables (landmarks, function spans,
# inline hook sites). ELF resolved those weak references to null; PE/COFF cannot
# (see image.h), so the runtime supplies empty ones when the lift has none. The
# detection is a text search of the generated table, so a fresh lift that carries
# them gets its own definitions and this fallback is not compiled at all.
file(READ "${PS3BASE_GENERATED_DIR}/table.cpp" PS3BASE_TABLE_TEXT)
# One flag per optional table, set only when the lift actually carries it: a
# lift may have some and not the others, and defining a table twice is a link
# error under COFF (measured on Minecraft: landmarks + spans present, inline
# hook sites absent).
set(PS3BASE_IMAGE_OPT_DEFS "")
foreach(pair "landmarks=PS3BASE_HAS_LANDMARKS"
             "function_spans=PS3BASE_HAS_FUNCTION_SPANS"
             "inline_hook_sites=PS3BASE_HAS_INLINE_HOOK_SITES"
             "import_var_count=PS3BASE_HAS_IMPORT_VARS")
    string(REPLACE "=" ";" _pair "${pair}")
    list(GET _pair 0 _sym)
    list(GET _pair 1 _def)
    string(FIND "${PS3BASE_TABLE_TEXT}" "${_sym}" _pos)
    if(_pos EQUAL -1)
        message(STATUS "table.cpp has no ${_sym}: empty table supplied by the runtime")
    else()
        list(APPEND PS3BASE_IMAGE_OPT_DEFS ${_def}=1)
    endif()
endforeach()
list(APPEND GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/image_fallback.cpp")
if(PS3BASE_IMAGE_OPT_DEFS)
    set_source_files_properties("${CMAKE_SOURCE_DIR}/runtime/src/image_fallback.cpp"
        PROPERTIES COMPILE_DEFINITIONS "${PS3BASE_IMAGE_OPT_DEFS}")
endif()
list(APPEND GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/window_title.cpp")
list(APPEND GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/rdcapture.cpp")
list(APPEND GOWA_RUNTIME_SOURCES ${GOWA_SPU_GEN_SOURCES})
set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glslang EXCLUDE_FROM_ALL)

add_library(ps3base_volk OBJECT third_party/volk/volk.c)
target_include_directories(ps3base_volk PUBLIC third_party/volk third_party/Vulkan-Headers/include)
if(WIN32)
    target_compile_definitions(ps3base_volk PUBLIC VK_USE_PLATFORM_WIN32_KHR VK_NO_PROTOTYPES)
    # The full Windows build needs more than the platform gate: the crash
    # reporter (dbghelp), timers (winmm), WaitOnAddress (synchronization), the
    # shader compiler (d3dcompiler), the launcher's DWM calls (dwmapi), cellVdec's
    # Media Foundation decoder (mfplat mfreadwrite mfuuid), the audio GUIDs
    # (ksuser) and the COM entry points those use (ole32 oleaut32).
    set(PS3BASE_SYS_LIBS dbghelp winmm synchronization d3dcompiler dwmapi mfplat
        mfreadwrite mfuuid ksuser ole32 oleaut32)
else()
    target_compile_definitions(ps3base_volk PUBLIC VK_NO_PROTOTYPES)
    find_package(SDL3 REQUIRED CONFIG)
    find_package(PkgConfig)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(GOWA_AVCODEC IMPORTED_TARGET libavcodec libavutil)
    endif()
    set(PS3BASE_SYS_LIBS SDL3::SDL3 ${CMAKE_DL_LIBS} pthread)
    if(GOWA_AVCODEC_FOUND)
        message(STATUS "libavcodec found, cellVdec HLE enabled")
        list(APPEND PS3BASE_SYS_LIBS PkgConfig::GOWA_AVCODEC)
    else()
        message(STATUS "libavcodec not found, cellVdec falls back to LLE")
    endif()
endif()

# The HLE image decoders call stb_image, whose implementation must exist
# exactly once in the binary. The launcher already provides it when enabled; when
# it is not, the runtime provides it itself.
if(EXISTS "${CMAKE_SOURCE_DIR}/third_party/stb/stb_image.h" AND NOT EXISTS "${CMAKE_SOURCE_DIR}/runtime/src/launcher/stb_image_impl.cpp")
    list(APPEND GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/launcher/stb_image_impl.cpp")
endif()


# WebGPU backend, for the D3D12 path the console requires (taken from the
# explore/rR2 branch of this repository, which measured it on the web build).
#
# It compiles BESIDE the Vulkan renderer and stays inert until PS3BASE_WGPU=1, so
# a build that has it behaves exactly like one that does not on the Vulkan path --
# that is what makes an A/B comparison of the two images honest.
set(WGPU_DIR "${CMAKE_SOURCE_DIR}/third_party/wgpu-native" CACHE PATH "wgpu-native prefix")

# Resolve the wgpu-native library once. ps3base and spu_live both link the
# ps3base_runtime objects, which include wgpu_backend.cpp whenever the header
# above is present, so both binaries need the same library. Prefer the import
# library when there is one: it comes from the same wgpu build as the DLL that
# ships beside the binary, so a newer entry point (measured:
# wgpuRenderPassEncoderDrawIndexed) cannot go missing, and the link stays
# dynamic the way the console requires.
set(PS3BASE_WGPU_LIB "")
if(EXISTS "${WGPU_DIR}/include/webgpu/webgpu.h")
    if(EXISTS "${WGPU_DIR}/lib/libwgpu_native.dll.a")
        set(PS3BASE_WGPU_LIB "${WGPU_DIR}/lib/libwgpu_native.dll.a")
    elseif(EXISTS "${WGPU_DIR}/lib/libwgpu_native.a")
        set(PS3BASE_WGPU_LIB "${WGPU_DIR}/lib/libwgpu_native.a")
    elseif(EXISTS "${WGPU_DIR}/lib/libwgpu_native.so")
        set(PS3BASE_WGPU_LIB "${WGPU_DIR}/lib/libwgpu_native.so")
    endif()
endif()

add_library(ps3base_runtime OBJECT ${GOWA_RUNTIME_SOURCES})

if(EXISTS "${WGPU_DIR}/include/webgpu/webgpu.h")
    target_include_directories(ps3base_runtime PRIVATE "${WGPU_DIR}/include")
    target_compile_definitions(ps3base_runtime PRIVATE PS3BASE_HAVE_WGPU=1)
    message(STATUS "WebGPU backend: wgpu-native at ${WGPU_DIR}")
else()
    message(STATUS "WebGPU backend disabled: ${WGPU_DIR}/include/webgpu/webgpu.h missing (stub)")
endif()
file(GLOB GOWA_EDGE_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/*.cpp")
file(GLOB GOWA_RENJOB_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/spu/renjob/*.cpp")
file(GLOB GOWA_SCREAM_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/spu/scream/*.cpp")
file(GLOB GOWA_CLOTH_SHADOWS_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/spu/cloth/*.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/spu/shadows/*.cpp")
file(GLOB GOWA_MESHPREP_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/spu/meshprep/*.cpp")
file(GLOB GOWA_PM_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/spu/pm/*.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/spu/edgejob/*.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/spu/meshhier/*.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/spu/anim/*.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/spu/tasks/*.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/spu/mpjob/*.cpp")
set_source_files_properties("${CMAKE_SOURCE_DIR}/runtime/src/spu/texcreator_native.cpp" ${GOWA_EDGE_SOURCES} ${GOWA_RENJOB_SOURCES} ${GOWA_SCREAM_SOURCES} ${GOWA_CLOTH_SHADOWS_SOURCES} ${GOWA_MESHPREP_SOURCES} PROPERTIES COMPILE_OPTIONS "${PS3BASE_CLANG}-frounding-math")
# third_party/stb is on the runtime's include path for the image decoders:
# cellPngDec and cellJpgDec are real, and stb_image is what decodes the pixels.
# runtime/src/lv2 is on the include path for the generated LV2 syscall table,
# which is a checked-in artefact of tools/lv2/gen_syscall_table.py.
target_include_directories(ps3base_runtime PRIVATE third_party/renderdoc third_party/volk third_party/Vulkan-Headers/include third_party/glslang third_party/stb "${CMAKE_SOURCE_DIR}/runtime/src/lv2" "${CMAKE_BINARY_DIR}/include")
target_compile_definitions(ps3base_runtime PRIVATE VK_NO_PROTOTYPES)
# PS3BASE_USLEEP_CALLER: name the guest sites that call sys_timer_usleep, with
# their caller lr. The code was in process.cpp but no build defined the macro, so
# the probe could not be switched on -- the same dead-check shape as the tests.
option(PS3BASE_USLEEP_CALLER "log which guest site calls sys_timer_usleep" OFF)
if(PS3BASE_USLEEP_CALLER)
    target_compile_definitions(ps3base_runtime PRIVATE PS3BASE_USLEEP_CALLER=1)
endif()
if(PS3BASE_BUILD_ID)
    target_compile_definitions(ps3base_runtime PRIVATE "PS3BASE_BUILD_ID=\"${PS3BASE_BUILD_ID}\"")
endif()
target_link_libraries(ps3base_runtime PUBLIC ps3base_ppu_ops)
target_compile_options(ps3base_runtime PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_EH})
if(NOT WIN32)
    target_link_libraries(ps3base_runtime PRIVATE SDL3::SDL3)
    if(GOWA_AVCODEC_FOUND)
        target_link_libraries(ps3base_runtime PRIVATE PkgConfig::GOWA_AVCODEC)
        target_compile_definitions(ps3base_runtime PRIVATE GOWA_HAVE_FFMPEG)
    endif()
endif()

# The export coverage gate.
#
# A module can be in the image table -- loaded, its exports in exports[] -- and
# still be useless, because the lifter never produced the function its export
# descriptor points at. resolve() finds the export, the runtime loads the
# descriptor, and the call lands on a null dispatch slot with no log line
# connecting it to the missing lift. That is exactly how the RDR fibre crash
# happened: cellFiber was "fully served LLE, 47/47 exports verified" while the
# lift was incomplete.
#
# So the check runs at CONFIGURE time, before a single object is compiled, and
# it FAILS the configure listing every missing export. Set
# -DPS3BASE_EXPORT_GATE=OFF only to diagnose a tree that cannot pass it.
option(PS3BASE_EXPORT_GATE "Fail configuration when an LLE export has no lifted function" ON)
if(PS3BASE_EXPORT_GATE)
    execute_process(
        COMMAND python3 "${CMAKE_SOURCE_DIR}/tools/check_export_coverage.py"
                "${PS3BASE_GENERATED_DIR}/table.cpp" --root "${CMAKE_SOURCE_DIR}"
        RESULT_VARIABLE PS3BASE_EXPORT_GATE_RC
        OUTPUT_VARIABLE PS3BASE_EXPORT_GATE_OUT
        ERROR_VARIABLE PS3BASE_EXPORT_GATE_OUT)
    if(NOT PS3BASE_EXPORT_GATE_RC EQUAL 0)
        message(FATAL_ERROR
            "Export coverage gate FAILED (tools/check_export_coverage.py).
"
            "Every exported function of every LLE module must have a lifted
"
            "function; these do not:

${PS3BASE_EXPORT_GATE_OUT}
"
            "Re-lift with the missing addresses as seeds, or remove the module
"
            "from the image table. Do not silence the gate.")
    endif()
    # Re-run the gate when the table or the gate itself changes, not only on a
    # fresh configure: a re-lift writes table.cpp in place, and a gate that only
    # runs once is a gate that is stale exactly when it matters.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${PS3BASE_GENERATED_DIR}/table.cpp"
                 "${CMAKE_SOURCE_DIR}/tools/check_export_coverage.py")
    message(STATUS "Export coverage gate: PASS")
endif()

file(GLOB PS3BASE_GENERATED_SOURCES CONFIGURE_DEPENDS "${PS3BASE_GENERATED_DIR}/*_[0-9][0-9][0-9].cpp")
add_library(ps3base_ppu STATIC ${PS3BASE_GENERATED_SOURCES} "${PS3BASE_GENERATED_DIR}/table.cpp")
target_include_directories(ps3base_ppu PRIVATE "${PS3BASE_GENERATED_DIR}")
target_link_libraries(ps3base_ppu PUBLIC ps3base_ppu_ops)
target_compile_options(ps3base_ppu PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_CLANG}${PS3BASE_GENERATED_OPT} ${PS3BASE_NOEH} ${PS3BASE_CLANG}-Wno-unused-label ${PS3BASE_CLANG}-Wno-unused-variable)
set_source_files_properties(${PS3BASE_GENERATED_SOURCES} PROPERTIES SKIP_PRECOMPILE_HEADERS ON)

set(GOWA_SPU_GENERATED_DIR "${CMAKE_SOURCE_DIR}/out/spu" CACHE PATH "Directory with generated SPU sources")
if(NOT EXISTS "${GOWA_SPU_GENERATED_DIR}/spu_registry.cpp")
    message(FATAL_ERROR
        "No SPU AOT sources in ${GOWA_SPU_GENERATED_DIR}: expected ${GOWA_SPU_GENERATED_DIR}/spu_registry.cpp.\n"
        "A title with no SPU code generates an EMPTY registry rather than none:\n"
        "  python3 tools/lift.sh (from the port) writes it, or make one by hand:\n"
        "  mkdir -p ${GOWA_SPU_GENERATED_DIR} && : > ${GOWA_SPU_GENERATED_DIR}/spu_registry.cpp")
endif()
file(GLOB GOWA_SPU_SOURCES CONFIGURE_DEPENDS "${GOWA_SPU_GENERATED_DIR}/spu_*.cpp")
add_library(ps3base_spu STATIC ${GOWA_SPU_SOURCES})
target_include_directories(ps3base_spu PRIVATE runtime/include runtime/src/spu)
target_link_libraries(ps3base_spu PUBLIC ps3base_ppu_ops)
target_compile_options(ps3base_spu PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_CLANG}${PS3BASE_SPU_OPT} ${PS3BASE_CLANG}-frounding-math ${PS3BASE_NOEH})

# No-op stubs for the SPU natives that exist only for this title's own jobs.
# A different disc has no such rewrites, so their symbols are absent; defining
# them as no-ops lets the CPU/kernel boot be measured, and the SPU work they
# would do is simply not done. Remove this file once a real port wants them.
list(APPEND GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/gowa_stubs.cpp")

add_executable(ps3base runtime/src/main.cpp
                "${PS3BASE_GENERATED_DIR}/table.cpp"
                $<TARGET_OBJECTS:ps3base_runtime> $<TARGET_OBJECTS:ps3base_volk>)
# table.cpp is compiled into the binary, not only into libps3base_ppu. The
# image table now DEFINES ppu::hook_flags, which hooks.cpp and ppu_ops.cpp
# reference; a static library does not resolve a symbol for an object that was
# already pulled in from an earlier archive, so leaving it to the archive
# produced undefined references in the final link.
# The binary is named after the runtime, not a title: this tree boots whatever
# profile it is given, and the earlier name was the fork's own.
set_target_properties(ps3base PROPERTIES OUTPUT_NAME "ps3base")
if(NOT WIN32)
    target_link_options(ps3base PRIVATE -rdynamic)
endif()
set(GOWA_IMGUI_DIR "${CMAKE_SOURCE_DIR}/third_party/imgui")
if(EXISTS "${GOWA_IMGUI_DIR}/imgui.h" AND EXISTS "${CMAKE_SOURCE_DIR}/third_party/stb/stb_image.h")
    set(GOWA_LAUNCHER_SOURCES runtime/src/launcher/launcher_ui.cpp runtime/src/launcher/stb_image_impl.cpp
        ${GOWA_IMGUI_DIR}/imgui.cpp ${GOWA_IMGUI_DIR}/imgui_draw.cpp ${GOWA_IMGUI_DIR}/imgui_tables.cpp ${GOWA_IMGUI_DIR}/imgui_widgets.cpp)
    if(WIN32)
        list(APPEND GOWA_LAUNCHER_SOURCES runtime/src/launcher/launcher_win32.cpp ${GOWA_IMGUI_DIR}/backends/imgui_impl_win32.cpp ${GOWA_IMGUI_DIR}/backends/imgui_impl_dx11.cpp)
    else()
        list(APPEND GOWA_LAUNCHER_SOURCES runtime/src/launcher/launcher_sdl.cpp ${GOWA_IMGUI_DIR}/backends/imgui_impl_sdl3.cpp ${GOWA_IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
    endif()
    target_sources(ps3base PRIVATE ${GOWA_LAUNCHER_SOURCES})
    target_include_directories(ps3base PRIVATE ${GOWA_IMGUI_DIR} ${GOWA_IMGUI_DIR}/backends "${CMAKE_SOURCE_DIR}/third_party/stb")
    target_compile_definitions(ps3base PRIVATE GOWA_HAVE_LAUNCHER)
    if(WIN32)
        target_link_libraries(ps3base PRIVATE d3d11 dxgi)
    endif()
    message(STATUS "Launcher: Dear ImGui at ${GOWA_IMGUI_DIR}")
else()
    message(STATUS "Launcher disabled: third_party/imgui or third_party/stb missing")
endif()
target_link_libraries(ps3base PRIVATE ps3base_ppu ps3base_spu ps3base_ppu_ops ${PS3BASE_SYS_LIBS} glslang SPIRV glslang-default-resource-limits)

# The WebGPU backend is optional: link the release drop only when it is present,
# so a checkout without it still builds and runs the Vulkan path.
if(EXISTS "${WGPU_DIR}/include/webgpu/webgpu.h")
    # main.cpp asks the backend to come up when PS3BASE_WGPU=1, and that file
    # belongs to the executable target, not to ps3base_runtime: both need the
    # define and the include directory, or the call is compiled out silently.
    target_include_directories(ps3base PRIVATE "${WGPU_DIR}/include")
    target_compile_definitions(ps3base PRIVATE PS3BASE_HAVE_WGPU=1)
    if(PS3BASE_WGPU_LIB)
        target_link_libraries(ps3base PRIVATE "${PS3BASE_WGPU_LIB}")
    endif()
    if(WIN32)
        target_link_libraries(ps3base PRIVATE ws2_32 userenv bcrypt ntdll ole32 oleaut32)
    endif()
endif()
target_include_directories(ps3base PRIVATE runtime/include)
target_compile_options(ps3base PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_EH})

# The LV2 table is generated from the specification and checked in, so the
# build has no Python dependency. Regenerate with tools/lv2/gen_syscall_table.py.
enable_testing()
add_executable(lv2_enosys tests/lv2_enosys.cpp)
target_include_directories(lv2_enosys PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src/lv2")
target_compile_options(lv2_enosys PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME lv2_enosys COMMAND lv2_enosys)

# The PS3 memory map. Every other subsystem stands on it and its failures are
# silent, so the guarantees are checked rather than assumed.
# memory_map calls vm::write32, which goes through rsv::store_range, so it has to
# link reservation.cpp. It was missing, and the target did not build on main
# either -- found while checking this branch's own tests.
# hook_flags: one array per image, so a module placed above 0x2000000 stays in
# bounds. Self-contained: it builds its own image table at a high address rather
# than linking the generated table, which would drag in every lifted function.
add_executable(hook_flags tests/hook_flags.cpp)
target_include_directories(hook_flags PRIVATE runtime/include)
target_compile_options(hook_flags PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME hook_flags COMMAND hook_flags)

# var_import: a function export's opd is an OPD descriptor, a variable export's
# opd is the address of the data, and an unclassified kind is a named ENOSYS.
# The entries are built in the test, so it needs no generated table.
add_executable(var_import tests/var_import.cpp)
target_include_directories(var_import PRIVATE runtime/include)
target_compile_options(var_import PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(var_import PRIVATE ps3base_ppu_ops)
add_test(NAME var_import COMMAND var_import)
# index_parity: the fused index/attribute kernels in rsx_index_bench.h vs the
# pre-fusion build_indices/expand/decode code at 04734e67, copied verbatim
# into the header. Self-contained: kernels only, no renderer link.
add_executable(index_parity tests/index_parity.cpp)
target_include_directories(index_parity PRIVATE runtime/include runtime/src)
target_compile_options(index_parity PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME index_parity COMMAND index_parity)
# index_bench: micro-banc CPU des memes kernels (old/new interleaves, aucun
# device). Enregistre (combine-v3/audit faible): avant, le fichier existait
# sans cible -- impossible a construire par ninja.
add_executable(index_bench tests/index_bench.cpp)
target_include_directories(index_bench PRIVATE runtime/include runtime/src)
target_compile_options(index_bench PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME index_bench COMMAND index_bench)
# pipekey_roundtrip: padding PipeKey (perf/pipekeyfix 1d9befb6). Aucun GPU :
# reproduit l'ancien == memcmp (100/100 rates avec padding sale) et prouve
# l'egalite champ par champ + canon_padding + dedup du plan. Self-contained.
add_executable(pipekey_roundtrip tests/pipekey_roundtrip.cpp)
target_compile_options(pipekey_roundtrip PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME pipekey_roundtrip COMMAND pipekey_roundtrip)
# var_link: the write half of link_variable_imports, driven directly (that
# function lives in ppu_runtime.cpp, which a test cannot link alone). Pins the
# measured type 1 (32-bit big-endian), the 16-bit halves of 4/6, the 14-bit
# TOC displacement of 57 with the field's two low bits kept, and the refusals:
# an unknown type and an unmapped ref are never written best-effort.
add_executable(var_link tests/var_link.cpp runtime/src/var_link.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(var_link PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(var_link PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(var_link PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME var_link COMMAND var_link)

# celluserinfo_bounds: the two cellUserInfo constants were far larger than the
# console values, so the handler wrote 64 and 192 bytes past the caller buffer.
# cellUserInfo is cited zero times in the lifted tree, so it stayed latent.
add_executable(celluserinfo_bounds tests/celluserinfo_bounds.cpp)
target_include_directories(celluserinfo_bounds PRIVATE runtime/include runtime/src)
# Only the three symbols it uses: hle::find, vm::g_base, and the reservation
# path that vm::write32 goes through. Linking ps3base_runtime would drag in
# Vulkan and fail to link.
target_link_libraries(celluserinfo_bounds PRIVATE ps3base_ppu_ops)
# The handler source is included directly: the registry is 15 lines in
# ppu_runtime.cpp and linking that TU drags in the dispatch table and the
# world. cellfiber_contract does the same.
add_test(NAME celluserinfo_bounds COMMAND celluserinfo_bounds)

# build_id: the binary carries the commit it was built from, and the accessor
# returns the macro the packaging build injected. A known identity is passed so
# the test checks the wiring rather than whatever checkout it happens to be in.
add_executable(build_id tests/build_id.cpp runtime/src/build_id.cpp runtime/src/log.cpp runtime/src/host.cpp)
target_include_directories(build_id PRIVATE runtime/include)
target_compile_options(build_id PRIVATE ${PS3BASE_ARCH_FLAGS})
target_compile_definitions(build_id PRIVATE "PS3BASE_BUILD_ID=\"0123abcd-dirty+4567ef89-dirty-2026-12-11\"")
target_link_libraries(build_id PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME build_id COMMAND build_id)

# The generator itself: two throwaway repositories prove the commit, port and
# dirty parts, without touching a game, firmware or key.
add_test(NAME build_id_generator
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/build_id.py")

# cellfiber_contract: the cellFiber HLE against the REAL library's behaviour,
# read from the lifted firmware code. Pins three things that were wrong and are
# each a silent false report rather than an error:
#   - Yield returned PERM where the real code returns NOSYSINIT (no scheduler);
#   - JoinFiber returned CELL_OK with a status for a fibre that never ran, where
#     the real code waits on the fibre's state word at +772;
#   - four unimplemented exports returned a bare CELL_OK, which AGENTS.md
#     forbids.
# It drives the handlers through hle::find, so it cannot drift from the code.
add_executable(cellfiber_contract tests/cellfiber_contract.cpp
               runtime/src/hle/cellFiber.cpp runtime/src/log.cpp runtime/src/host.cpp
               runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
               runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp
               runtime/src/backtrace_port.cpp)
target_include_directories(cellfiber_contract PRIVATE runtime/include runtime/src)
target_compile_options(cellfiber_contract PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME cellfiber_contract COMMAND cellfiber_contract)
# cellfiber_handlers: every cellFiber handler and the 19 named refusals, exercised.
# The refusal block is only reachable through the registry, so this is the only
# thing that runs it. Also pins the four initialisers' 256/256/128/384-byte writes,
# the ALIGN/PERM/NULL order, and a real fibre cycle with a guest thread.
add_executable(cellfiber_handlers tests/cellfiber_handlers.cpp
               runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
               runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp
               runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(cellfiber_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(cellfiber_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(cellfiber_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME cellfiber_handlers COMMAND cellfiber_handlers)

# lift_stamp: the lift's staleness check and seed fingerprint, on a synthetic
# tree. A lift is a pure function of (ELF, seeds, switch tables, images.json); if
# an input is newer than table.cpp the generated code describes a different
# binary than the one on disk, and nothing in the build said so until this.
add_test(NAME lift_stamp
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/lift_stamp.py")

# crash_stack: stack_from() must keep the host stack when rip is 0. RDR's rare
# crash is a NULL HOST CODE POINTER; the old code searched backtrace() for a
# frame equal to rip, which with rip = 0 can never match, so it printed the single
# frame "#0 ?" and threw the stack away. Red on the old code (2 frames), green now
# (4: the faulting pc plus the three captured frames).
add_test(NAME crash_stack
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/crash_stack.py")

# ppu_dispatch_table: the lifter's shared-table bctr detector, on synthetic
# words. Pins the two shape rules that cost a session on Red Dead Redemption:
# mtctr is not always at bctr-4 (26 of f_00d19208's 163 are at -2, 3 at -3 and
# 4 at -4), and the feeding lwzx is the one whose RT is the mtctr source. It
# FAILED on both before the fix, so it is a regression test and not a
# description: reverting either rule stops it at the first check.
add_test(NAME ppu_dispatch_table
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/ppu_dispatch_table.py")

# inline_hook_codegen: the emitter can place a hook before one instruction, not
# only at a function entry. Without this the flag was set and no generated code
# ever read that index, which is how four game patches and all 23 add_guard
# sites came to be dead. Verified by disarming the emit: 3 of 7 checks fail.
# check_hle_read_guards_selftest: the read-guard detector must FIRE on an unguarded
# fixture and stay quiet on a guarded one. Both detectors were untested, and a
# detector that silently reports 0 looks exactly like clean code -- the one failure
# mode a detector must not have. Verified by neutralising the detector: 2 of 4 checks
# fail.
# check_hle_write_guards_selftest: the write twin, for the same reason. Both detectors
# found dozens of defect classes and neither was tested. Verified by neutralising the
# detector: 2 of 4 checks fail.
# check_hle_guard_budget: the unguarded counts may not go UP. Removing a guard is a
# one-line edit and was measured to be invisible: with the read_src_bytes guard deleted,
# ctest was still 69/69. A number that can silently regress is a snapshot, not a
# measurement. Verified by deleting that guard: reads go 46 -> 52 and this fails.
# pngdec_src: CellPngDecSrc's extent as a decision, not a number spelled at the call
# site. read_src_bytes read up to +24 with no guard at all; the size written inline
# afterwards could not be tested. Verified by widening the structure or by pointing a
# field offset past kSrcBytes: the boundary and containment checks fail.
# osk_dialog_info: CellOskDialogInputFieldInfo extent as a decision. The handler read
# three words after a null check; the size was implicit, so nothing could be tested.
# Verified by shrinking the structure: the coverage check fails.
# np_presence: the presence-details extent as a decision. The handler read pres + 0x208
# after a null check -- a 520-byte overrun. Verified by shrinking the structure.
# vdec_open_params: the two caller extents cellVdecOpen reads, as decisions. open()
# checked both for null then read 12 and 8 bytes. Verified by shrinking either.
# rtc_datetime: CellRtcDateTime extent, and the guard moved INTO the function that
# writes. Two callers guarded p with a magic 18 while fill_now writes 16; a third
# caller would have had no guard at all. Verified by shrinking the structure.
# check_guard_headers_used: an extracted extent must be USED by its handler. The budget
# catches a removed guard (the count goes up); it cannot catch the size being spelled as
# a literal instead of the constant. Verified by replacing kSrcBytes with 28: 2 checks
# fail. Scoped per function, because `p` in cellRtc is a date in one handler and a u64
# tick in another.
add_test(NAME check_guard_headers_used
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/check_guard_headers_used.py"
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# check_stub_success: a handler must not answer success without doing anything (D-002).
# 18 handlers still do: an empty body that returns 0 tells the caller the work ran, and
# the failure then surfaces far from its cause. The port answers ENOSYS *by name* when it
# has no handler at all, so an empty OK is strictly worse than no handler.
# The count may not go up: removing a stub lowers it, adding one fails the test with its
# file and line. Verified detecting by appending one `HLE_FUNC(x, y) { ret(ctx, 0); }` to
# cellRtc.cpp: the count went 18 -> 19 and the test failed; the file was restored.
# One handler is exempt because zero IS its answer: cellFiberPpuSelf returns the fiber id
# of the calling PPU thread, which is 0 when that thread is not a fiber (RPCS3
# cellFiber.cpp:221). The first version of the script counted it and was wrong.
add_test(NAME check_stub_success
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/check_stub_success.py"
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

add_executable(lv2_clock tests/lv2_clock.cpp)
target_compile_options(lv2_clock PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(lv2_clock PRIVATE runtime/include)
add_test(NAME lv2_clock COMMAND lv2_clock)
# fs_access: what cellFsAccess answers. It returned CELL_OK unconditionally, telling a
# caller that a file it cannot see exists and is readable. The decision is a header: a
# missing path is ENOENT, a write bit is EACCES because the VFS is read-only.
add_executable(fs_access tests/fs_access.cpp)
target_compile_options(fs_access PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(fs_access PRIVATE runtime/include)
add_test(NAME fs_access COMMAND fs_access)
# np_basic: the ORDER of sceNpBasicSetPresenceDetails2's checks, separated from the
# handler because np.cpp pulls in sysutil and cbwatch and cannot be called from a unit
# test. The defect was an order: the extent was checked after reads had already run past
# the caller pointer.
# stack_budget: the guest stack push budget, extracted because an unbounded push
# walked the pointer into the guard page and faulted far from its cause.
add_executable(stack_budget tests/stack_budget.cpp)
target_compile_options(stack_budget PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(stack_budget PRIVATE runtime/include)
add_test(NAME stack_budget COMMAND stack_budget)
add_executable(np_basic tests/np_basic.cpp)
target_compile_options(np_basic PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(np_basic PRIVATE runtime/include)
add_test(NAME np_basic COMMAND np_basic)

add_executable(spurs_ef tests/spurs_ef.cpp)
target_compile_options(spurs_ef PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(spurs_ef PRIVATE runtime/include)
add_test(NAME spurs_ef COMMAND spurs_ef)

add_executable(fiber_stack tests/fiber_stack.cpp)
target_compile_options(fiber_stack PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(fiber_stack PRIVATE runtime/include)
add_test(NAME fiber_stack COMMAND fiber_stack)

add_executable(vdec_slots tests/vdec_slots.cpp)
target_compile_options(vdec_slots PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(vdec_slots PRIVATE runtime/include)
add_test(NAME vdec_slots COMMAND vdec_slots)

add_executable(savedata_scratch tests/savedata_scratch.cpp)
target_compile_options(savedata_scratch PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(savedata_scratch PRIVATE runtime/include)
add_test(NAME savedata_scratch COMMAND savedata_scratch)

add_executable(savedata_guards tests/savedata_guards.cpp)
target_compile_options(savedata_guards PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(savedata_guards PRIVATE runtime/include)
add_test(NAME savedata_guards COMMAND savedata_guards ${CMAKE_SOURCE_DIR})

# cellSync2 had no test, and 13 of its 14 handlers are imported by this title.
# Static, like savedata_guards: the handlers take a ppu::Context& and block on
# host primitives, so driving them would mostly test the harness.
# The TROPHY.TRP parser behind sceNpTrophyGetRequiredDiskSpace, which this title
# imports and which once produced the "Not enough free space" dialogue.
# The three defects that had drifted into cellJpgDec's tail: a neighbour module's
# error code, a fake success, and a leaked handle.
# Two HLE_FUNC macros on one registry key compile and run, with the winner
# decided by link order. np.cpp and sceNpTrophy.cpp had eight such pairs.
add_executable(hle_unique tests/hle_unique.cpp)
target_compile_options(hle_unique PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(hle_unique PRIVATE runtime/include)
add_test(NAME hle_unique COMMAND hle_unique ${CMAKE_SOURCE_DIR})

add_executable(jpgdec_tail tests/jpgdec_tail.cpp)
target_compile_options(jpgdec_tail PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(jpgdec_tail PRIVATE runtime/include)
add_test(NAME jpgdec_tail COMMAND jpgdec_tail ${CMAKE_SOURCE_DIR})

add_executable(trp_parser tests/trp_parser.cpp)
target_compile_options(trp_parser PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(trp_parser PRIVATE runtime/include runtime/src)
add_test(NAME trp_parser COMMAND trp_parser)

add_executable(sync2_contract tests/sync2_contract.cpp)
target_compile_options(sync2_contract PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(sync2_contract PRIVATE runtime/include)
add_test(NAME sync2_contract COMMAND sync2_contract ${CMAKE_SOURCE_DIR})
add_executable(savedata_sfo tests/savedata_sfo.cpp runtime/src/hle/savedata_sfo.cpp)
target_compile_options(savedata_sfo PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(savedata_sfo PRIVATE runtime/include runtime/src)
target_link_libraries(savedata_sfo PRIVATE ps3base_ppu_ops)
add_test(NAME savedata_sfo COMMAND savedata_sfo)
add_executable(savedata_encrypted tests/savedata_encrypted.cpp runtime/src/hle/savedata_sfo.cpp)
target_compile_options(savedata_encrypted PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(savedata_encrypted PRIVATE runtime/include runtime/src)
target_link_libraries(savedata_encrypted PRIVATE ps3base_ppu_ops)
add_test(NAME savedata_encrypted COMMAND savedata_encrypted)
add_executable(crash_registers tests/crash_registers.cpp)
target_compile_options(crash_registers PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME crash_registers COMMAND crash_registers ${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crash.cpp)
add_executable(savedata_userdata tests/savedata_userdata.cpp)
target_compile_options(savedata_userdata PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(savedata_userdata PRIVATE runtime/include runtime/src)
add_test(NAME savedata_userdata COMMAND savedata_userdata)
add_executable(l10n_codes tests/l10n_codes.cpp)
target_compile_options(l10n_codes PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(l10n_codes PRIVATE runtime/include)
add_test(NAME l10n_codes COMMAND l10n_codes)
add_executable(savedata_guest tests/savedata_guest.cpp runtime/src/hle/savedata_sfo.cpp)
target_compile_options(savedata_guest PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(savedata_guest PRIVATE runtime/include runtime/src)
target_link_libraries(savedata_guest PRIVATE ps3base_ppu_ops)
add_test(NAME savedata_guest COMMAND savedata_guest)

add_executable(rtc_datetime tests/rtc_datetime.cpp)
target_compile_options(rtc_datetime PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(rtc_datetime PRIVATE runtime/include)
add_test(NAME rtc_datetime COMMAND rtc_datetime)

add_executable(vdec_open_params tests/vdec_open_params.cpp)
target_compile_options(vdec_open_params PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(vdec_open_params PRIVATE runtime/include)
add_test(NAME vdec_open_params COMMAND vdec_open_params)

add_executable(np_presence tests/np_presence.cpp)
target_compile_options(np_presence PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(np_presence PRIVATE runtime/include)
add_test(NAME np_presence COMMAND np_presence)

add_executable(osk_dialog_info tests/osk_dialog_info.cpp)
target_compile_options(osk_dialog_info PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(osk_dialog_info PRIVATE runtime/include)
add_test(NAME osk_dialog_info COMMAND osk_dialog_info)

add_executable(pngdec_src tests/pngdec_src.cpp)
target_compile_options(pngdec_src PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(pngdec_src PRIVATE runtime/include)
add_test(NAME pngdec_src COMMAND pngdec_src)

add_test(NAME check_hle_guard_budget
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/check_hle_guard_budget.py"
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

add_test(NAME check_hle_write_guards_selftest
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/check_hle_write_guards_selftest.py"
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

add_test(NAME check_hle_read_guards_selftest
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/check_hle_read_guards_selftest.py"
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

add_test(NAME inline_hook_codegen
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/test_inline_hook_codegen.py"
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# ppu_seed_forms: the two seed forms, and why the named one exists. An absolute
# seed is only valid for the layout it was recorded in; layout_for.py recomputes
# every module base from the title's text extent, so an absolute seed silently
# names the wrong byte after a relayout. "liblv2+0xc7e8" is resolved at lift time
# and cannot go stale. The test pins the parse, the per-image resolution, and the
# refusal of an absolute landmark.
add_test(NAME ppu_seed_forms
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/ppu_seed_forms.py")

# ppu_run_extent_table: jump_table's run-extent rule and table_dispatch_bctr's
# setter rule, on synthetic words. Pins the fix for the stop at rdr+0xad5618:
# a dispatch table whose base is an absolute lis/addi pair and which has NO
# bound compare (the caller validates the index) was rejected, the lift emitted
# a switch with no cases, and the run stopped on 0x00ae5818 -- entry 13 of the
# 17-entry table at 0x013e5c8c. It FAILED on the old detector at the first
# check, so it is a regression test and not a description.
add_test(NAME ppu_run_extent_table
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/ppu_run_extent_table.py")

# export_coverage: the same gate that runs at configure time, as a test, so a
# generated tree copied in after configuration is still checked. It is the
# regression test for the class of bug that produced the RDR fibre crash: a
# module reported "fully served LLE, 47/47 exports verified" while the lift was
# incomplete. The gate is deliberately NOT a test-only check -- configure fails
# on it -- but a test makes it visible in ctest output beside everything else.
add_test(NAME export_coverage
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tools/check_export_coverage.py"
                 "${PS3BASE_GENERATED_DIR}/table.cpp" --root "${CMAKE_SOURCE_DIR}")

# export_coverage_gate: the gate's own regression test, on a synthetic PRX. It
# needs no disc, so it runs everywhere, and it pins the six cases that matter --
# including the two the old check missed (an unnamed export row, and a
# descriptor whose code word is outside the image text) and the zero-size libent
# link that once made this gate allocate 24 GB.
add_test(NAME export_coverage_gate
         COMMAND python3 "${CMAKE_SOURCE_DIR}/tests/export_coverage.py")

add_executable(memory_map tests/memory_map.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(memory_map PRIVATE runtime/include)
target_compile_options(memory_map PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(memory_map PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME memory_map COMMAND memory_map)

# Two different blocks at the same LSA: SPU tasks overlay their own code at the
# same address, so the AOT table must keep both and pick by content.
add_executable(spu_aot_variants tests/spu_aot_variants.cpp runtime/src/spu/aot.cpp runtime/src/log.cpp runtime/src/host.cpp)
target_include_directories(spu_aot_variants PRIVATE runtime/include)
target_compile_options(spu_aot_variants PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(spu_aot_variants PRIVATE pthread)
add_test(NAME spu_aot_variants COMMAND spu_aot_variants)

# SPU channel state machines and the control instructions that carry them, one
# check per deviation from RPCS3. Links the interpreter, so the op_* handlers
# under test are the ones the AOT blocks dispatch to.
add_executable(spu_channel_conformance tests/spu_channel_conformance.cpp runtime/src/spu/interpreter.cpp runtime/src/log.cpp runtime/src/host.cpp)
target_include_directories(spu_channel_conformance PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src/spu")
target_link_libraries(spu_channel_conformance PRIVATE ps3base_ppu_ops pthread)
target_compile_options(spu_channel_conformance PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_EH})
add_test(NAME spu_channel_conformance COMMAND spu_channel_conformance)

# The DMA list walker: PUTL/PUTLB/PUTLF and GETL/GETLB/GETLF, driven through
# runtime/include/spu/dma_list.h -- the same header SpuThread::run_list calls.
# The decisive case is a list whose second element is only filled after the
# stall-and-notify event.
add_executable(spu_dma_list tests/spu_dma_list.cpp)
target_include_directories(spu_dma_list PRIVATE runtime/include)
target_compile_options(spu_dma_list PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME spu_dma_list COMMAND spu_dma_list)



# Every Vulkan format and blend factor the renderer uses must have a WebGPU
# decision, with the inexpressible ones classified rather than omitted.
add_library(wgpu_map_obj OBJECT runtime/src/gpu/wgpu_map.cpp)
target_include_directories(wgpu_map_obj PRIVATE runtime/include)
target_compile_options(wgpu_map_obj PRIVATE ${PS3BASE_ARCH_FLAGS})

add_executable(wgpu_map tests/wgpu_map.cpp $<TARGET_OBJECTS:wgpu_map_obj>)
add_executable(pipeline_key tests/pipeline_key.cpp)
target_include_directories(pipeline_key PRIVATE runtime/include)
add_test(NAME pipeline_key COMMAND pipeline_key)
add_executable(pipeline_cache tests/pipeline_cache.cpp runtime/src/gpu/pipeline_cache.cpp)
target_include_directories(pipeline_cache PRIVATE runtime/include)
add_test(NAME pipeline_cache COMMAND pipeline_cache)
add_executable(pipeline_cost tests/pipeline_cost.cpp runtime/src/gpu/pipeline_cache.cpp)
target_include_directories(pipeline_cost PRIVATE runtime/include)
add_executable(pipeline_bench tests/pipeline_bench.cpp runtime/src/gpu/pipeline_cache.cpp)
target_include_directories(pipeline_bench PRIVATE runtime/include)
target_compile_options(pipeline_bench PRIVATE -O3)
add_test(NAME pipeline_bench COMMAND pipeline_bench 2224 5 1)
add_executable(wgsl_map tests/wgsl_map.cpp runtime/src/gpu/wgsl_map.cpp)
target_include_directories(wgsl_map PRIVATE runtime/include)
add_test(NAME wgsl_map COMMAND wgsl_map)
add_executable(command_ring tests/command_ring.cpp runtime/src/gpu/command_ring.cpp)
target_include_directories(command_ring PRIVATE runtime/include)
add_test(NAME command_ring COMMAND command_ring)
add_executable(audio_ring tests/audio_ring.cpp runtime/src/gpu/audio_ring.cpp)
target_include_directories(audio_ring PRIVATE runtime/include)
add_test(NAME audio_ring COMMAND audio_ring)
target_include_directories(wgpu_map PRIVATE runtime/include)
target_compile_options(wgpu_map PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME wgpu_map COMMAND wgpu_map)

# The opt-in bench event stream: one JSON object per line, sampled present
# records and a monotonic ordinal, checked without a GPU.
add_executable(bench_events tests/bench_events.cpp runtime/src/bench_events.cpp)
target_include_directories(bench_events PRIVATE runtime/include)
target_compile_options(bench_events PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME bench_events COMMAND bench_events)

# pad_commands: the bench input queue is append-only, read with a persistent
# offset, and only consumes complete lines. The old reader truncated the file
# after reading and only took the first line, so a scenario that appends a press
# per observed trigger could lose one to the read/truncate race. hold_ms/gap_ms
# are milliseconds converted to 60 Hz pad polls; axes are kept, not dropped.
add_executable(pad_commands tests/pad_commands.cpp runtime/src/pad_commands.cpp)
target_include_directories(pad_commands PRIVATE runtime/include)
target_compile_options(pad_commands PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME pad_commands COMMAND pad_commands)

# How much guest address space a real session needs: the number that decides
# whether wasm32 can hold the map or wasm64 is required.
add_executable(memspace tests/memspace.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp runtime/src/cycles.cpp)
target_include_directories(memspace PRIVATE runtime/include)
target_compile_options(memspace PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(memspace PRIVATE pthread)
add_test(NAME memspace COMMAND memspace)

# SPURS event flag: the struct is written in the guest's real big-endian layout,
# so the field offsets are asserted rather than assumed.
add_executable(spurs tests/spurs.cpp
    runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
    runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp
    runtime/src/host.cpp runtime/src/log.cpp runtime/src/cycles.cpp)
target_include_directories(spurs PRIVATE runtime/include runtime/src runtime/src/hle runtime/src/lv2 out/ppu)
target_compile_options(spurs PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(spurs PRIVATE pthread)
add_test(NAME spurs COMMAND spurs)

# sys_mmapper against RPCS3, one check per deviation. The handlers are static in
# the module, so the test includes it and drives the logic functions directly;
# the address allocator is the real one, because the deviation that matters most
# -- an area handed out over a guest image -- lives in their interaction.
add_executable(mmapper_conformance tests/mmapper_conformance.cpp
    runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
    runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp
    runtime/src/host.cpp runtime/src/log.cpp runtime/src/lv2/object.cpp
    # lv2/memory.cpp defines lv2::container_exists, which lv2/mmapper.cpp calls;
    # object.h declares it. Without this the test fails to LINK rather than to
    # pass, so the conformance check was never running.
    runtime/src/lv2/memory.cpp)
target_include_directories(mmapper_conformance PRIVATE runtime/include runtime/src runtime/src/lv2)
target_compile_options(mmapper_conformance PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(mmapper_conformance PRIVATE pthread)
add_test(NAME mmapper_conformance COMMAND mmapper_conformance)

# Proves wgpu-native works here and measures the pipeline-cache cost that decides
# whether the WebGPU port is cheap or expensive. Optional: only built when the
# library is present, so a machine without it still configures.
# Point this at a wgpu-native prefix to build the smoke test:
#   cmake -DWGPU_DIR=/path/to/wgpu-native ...
# The cache entry is declared once, at line 355, and defaults to
# third_party/wgpu-native (absent from a clean checkout, so the stub is used).
# This used to be a second `set(WGPU_DIR "" CACHE ...)`: a cache `set` is a
# no-op once the entry exists, so the "empty by default" comment was false and
# dropping a wgpu-native tree there would have enabled wgpu_smoke (which needs
# a GPU) without anybody asking.
if(EXISTS "${WGPU_DIR}/lib/libwgpu_native.so")
    # A/B avant/apres de l'entrelacement des vertex buffers (perf/vslots):
    # meme sequence que wgpu_backend.cpp::draw(), N SetVertexBuffer contre 1,
    # preuve readback FNV. Voir tests/rsx_vslotsbench.cpp.
    add_executable(rsx_vslotsbench tests/rsx_vslotsbench.cpp)
    target_include_directories(rsx_vslotsbench PRIVATE "${WGPU_DIR}/include" runtime/include)
    target_link_directories(rsx_vslotsbench PRIVATE "${WGPU_DIR}/lib")
    target_link_libraries(rsx_vslotsbench PRIVATE wgpu_native pthread)
    set_target_properties(rsx_vslotsbench PROPERTIES BUILD_RPATH "${WGPU_DIR}/lib")
    target_compile_options(rsx_vslotsbench PRIVATE ${PS3BASE_ARCH_FLAGS})
    add_test(NAME rsx_vslotsbench COMMAND rsx_vslotsbench 64 1 12 8)
    # Bancs GPU du chemin draw (combine-v3/audit faible): avant, ces trois
    # fichiers existaient sans cible CMake. perf_mirror_bench rejoue le VRAI
    # gpu::wgpu::draw (audit-uaf + audit-stageu integres, lectures FNV) ;
    # perf_bind_bench mesure le bind group isole (44 entrees, variantes A-D).
    # Ils tournent sur le device RADV comme rsx_vslotsbench/wgpu_smoke.
    add_executable(perf_mirror_bench tests/perf_mirror_bench.cpp $<TARGET_OBJECTS:ps3base_runtime> $<TARGET_OBJECTS:ps3base_volk>)
    # stb_image est appele par les decodeurs HLE du runtime (meme garde que spu_live) :
    if(EXISTS "${CMAKE_SOURCE_DIR}/third_party/stb/stb_image.h" AND EXISTS "${CMAKE_SOURCE_DIR}/runtime/src/launcher/stb_image_impl.cpp")
        target_sources(perf_mirror_bench PRIVATE "${CMAKE_SOURCE_DIR}/runtime/src/launcher/stb_image_impl.cpp")
    endif()
    target_include_directories(perf_mirror_bench PRIVATE "${WGPU_DIR}/include" runtime/include "${CMAKE_SOURCE_DIR}/third_party/stb")
    target_compile_definitions(perf_mirror_bench PRIVATE PS3BASE_HAVE_WGPU=1)
    target_link_directories(perf_mirror_bench PRIVATE "${WGPU_DIR}/lib")
    target_link_libraries(perf_mirror_bench PRIVATE ps3base_ppu ps3base_spu ps3base_ppu_ops ${PS3BASE_SYS_LIBS} glslang SPIRV glslang-default-resource-limits wgpu_native pthread)
    target_link_options(perf_mirror_bench PRIVATE -rdynamic)
    set_target_properties(perf_mirror_bench PROPERTIES BUILD_RPATH "${WGPU_DIR}/lib")
    target_compile_options(perf_mirror_bench PRIVATE ${PS3BASE_ARCH_FLAGS})
    add_test(NAME perf_mirror_bench COMMAND perf_mirror_bench 1)
    add_executable(perf_bind_bench tools/perf-bind/perf_bind_bench.cpp)
    target_include_directories(perf_bind_bench PRIVATE "${WGPU_DIR}/include")
    target_link_directories(perf_bind_bench PRIVATE "${WGPU_DIR}/lib")
    target_link_libraries(perf_bind_bench PRIVATE wgpu_native pthread)
    set_target_properties(perf_bind_bench PROPERTIES BUILD_RPATH "${WGPU_DIR}/lib")
    target_compile_options(perf_bind_bench PRIVATE ${PS3BASE_ARCH_FLAGS})
    add_test(NAME perf_bind_bench COMMAND perf_bind_bench)
    add_executable(wgpu_smoke tests/wgpu_smoke.cpp)
    target_include_directories(wgpu_smoke PRIVATE "${WGPU_DIR}/include" runtime/include)
    target_link_libraries(wgpu_smoke PRIVATE wgpu_map_obj)
    target_link_directories(wgpu_smoke PRIVATE "${WGPU_DIR}/lib")
    target_link_libraries(wgpu_smoke PRIVATE wgpu_native pthread)
    set_target_properties(wgpu_smoke PROPERTIES BUILD_RPATH "${WGPU_DIR}/lib")
    target_compile_options(wgpu_smoke PRIVATE ${PS3BASE_ARCH_FLAGS})
    add_test(NAME wgpu_smoke COMMAND wgpu_smoke)
endif()
# Cross-processor reservation invalidation: an SPU write must invalidate an
# active PPU reservation on the same line, or stcx. commits unseen data.
add_executable(reservation_xproc tests/reservation_xproc.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(reservation_xproc PRIVATE runtime/include)
target_compile_options(reservation_xproc PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(reservation_xproc PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME reservation_xproc COMMAND reservation_xproc)

# Every guest write path reaches the block watch, measured rather than argued:
# one line armed, one store through each of the seven paths, then the log is
# read back and each path's label must be present. A path that stops calling
# cw::block_store fails here instead of silently widening a watch.
add_executable(write_paths tests/write_paths.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(write_paths PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(write_paths PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(write_paths PRIVATE ${CMAKE_DL_LIBS} pthread)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/write_paths.run")
add_test(NAME write_paths COMMAND write_paths)
set_tests_properties(write_paths PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/write_paths.run")

# Two guest threads, one shared counter, one million increments each. A lost
# update proves the reservation fast path is broken.
add_executable(lock_counter tests/lock_counter.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(lock_counter PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(lock_counter PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(lock_counter PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME lock_counter COMMAND lock_counter)

# The title's OWN spinlock (lwarx/stwcx in lifted code), through the same
# ppu::lwarx / ppu::stwcx entry points the guest calls. A lost update here is
# two threads inside one critical section -- the shape of the 0x64c044 crash.
add_executable(guest_spinlock tests/guest_spinlock.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(guest_spinlock PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(guest_spinlock PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(guest_spinlock PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME guest_spinlock COMMAND guest_spinlock)

add_executable(reservation_increment tests/reservation_increment.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(reservation_increment PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(reservation_increment PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(reservation_increment PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME reservation_increment COMMAND reservation_increment)

# A reservation is the 128-byte line, not the 8 bytes lwarx loaded: a write by
# another agent to any word of the line cancels it, and stwcx. may target any
# word of the line. The write in the failing case is a plain memcpy into
# vm::ptr, the shape of the 81 write sites that never reach rsv::.
add_executable(reservation_line tests/reservation_line.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(reservation_line PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(reservation_line PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(reservation_line PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME reservation_line COMMAND reservation_line)

# pgw::fill aligns its store_range chunks to 128 B lines: prove the guest bytes
# stay identical to a plain memset and every touched line's version advances.
add_executable(store_fill_invalidation tests/store_fill_invalidation.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(store_fill_invalidation PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(store_fill_invalidation PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(store_fill_invalidation PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME store_fill_invalidation COMMAND store_fill_invalidation)

add_executable(lwmutex_contention tests/lwmutex_contention.cpp runtime/src/lv2/lwmutex.cpp runtime/src/lv2/object.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(lwmutex_contention PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(lwmutex_contention PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(lwmutex_contention PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME lwmutex_contention COMMAND lwmutex_contention)

add_executable(lwmutex_create tests/lwmutex_create.cpp runtime/src/lv2/lwmutex.cpp runtime/src/lv2/object.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(lwmutex_create PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(lwmutex_create PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(lwmutex_create PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME lwmutex_create COMMAND lwmutex_create)

# start_gate: the console's start rule (a higher-priority child runs until it
# blocks, bounded) and PT_PROC_PARAM, the only place a title states its main
# thread's priority. Both are pure functions, so this links no guest memory, no
# PPU runtime and no VFS -- the same property the other header-driven suites
# keep, and the reason it can run on a machine with no game.
add_executable(start_gate tests/start_gate.cpp runtime/src/start_gate.cpp runtime/src/proc_param.cpp runtime/src/log.cpp runtime/src/host.cpp)
target_include_directories(start_gate PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(start_gate PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(start_gate PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME start_gate COMMAND start_gate)

add_executable(lwmutex_hle tests/lwmutex_hle.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(lwmutex_hle PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(lwmutex_hle PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(lwmutex_hle PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME lwmutex_hle COMMAND lwmutex_hle)

# A host memcpy into guest memory bypassed reservation invalidation entirely: the
# line version never moved, so a PPU thread holding lwarx on that line committed a
# value it never observed. This test measures both spellings -- the raw memcpy and
# the pgw funnel -- and the diagnostic page guard's read watch.
add_executable(host_write_invalidation tests/host_write_invalidation.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(host_write_invalidation PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(host_write_invalidation PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(host_write_invalidation PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME host_write_invalidation COMMAND host_write_invalidation)

# Concurrent reservation race: a fast rsv::store_range must not let a PUTLLC
# lose an update. See tests/reservation_race.cpp for the three invariants.
add_executable(reservation_race tests/reservation_race.cpp runtime/src/ppu_ops.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(reservation_race PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(reservation_race PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(reservation_race PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME reservation_race COMMAND reservation_race)

add_executable(list_walk_guard tests/list_walk_guard.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(list_walk_guard PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(list_walk_guard PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(list_walk_guard PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME list_walk_guard COMMAND list_walk_guard)

# --- the cellGame / cellGameExec / cellSaveData / cellSysutilAvconfExt HLE ----
# Each target links ONLY what its subject needs: the three header-driven suites
# are pure host logic (no guest memory, no PPU runtime), and the one that does
# touch guest memory links the memory map and nothing else. That is what keeps
# them runnable on a machine with no game, no GPU and no network.
#
# cellgame: the PARAM.SFO CATEGORY rules, the parameter-id table and its
# per-mode permissions, the content-error dialog type set, and the SFO writer
# round-tripping through a parser. Same header the imports use.
add_executable(cellgame tests/cellgame.cpp)
target_include_directories(cellgame PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(cellgame PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME cellgame COMMAND cellgame)

# cellgameexec: the module's single import must NEVER return CELL_OK, and must
# leave the caller's buffer alone. Includes the module and calls the handler.
add_executable(cellgameexec tests/cellgameexec.cpp
    runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
    runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp
    runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(cellgameexec PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(cellgameexec PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(cellgameexec PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME cellgameexec COMMAND cellgameexec)

# savedata: the delete-list argument checks (including the fileListMax == 0
# rule that exists ONLY for delete lists), the prefix and asterisk rules, the
# listing counts, the sort, and the per-file KiB rounding delete_save does.
add_executable(savedata tests/savedata.cpp)
target_include_directories(savedata PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(savedata PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME savedata COMMAND savedata)

# savedata_sd4: the four cellSaveData gaps of fiches/ecarts-1-2.md section 1 --
# the overlay flag the setter now stores, the free-space value StatGet and
# DoneGet share, the 200/80 ms and 630 ms lower bounds, and the recorded
# decision not to answer NOSPACE/SIZEOVER/NOTSUPPORTED (the reference does not).
# Static on the handler bodies, like savedata_guards: they need a ppu::Context&.
add_executable(savedata_sd4 tests/savedata_sd4.cpp)
target_include_directories(savedata_sd4 PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(savedata_sd4 PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME savedata_sd4 COMMAND savedata_sd4 ${CMAKE_SOURCE_DIR})

# savedata_sd19: the three section-1 gaps fiches/correspondance-finale.md still
# listed as OUVERT -- NOTSUPPORTED declared and still never answered (1.8),
# hddFreeSizeKB measured through the handler (1.9), and the delays measured on a
# real clock: 200/80 ms before funcStat, 630 ms before the return, and the
# 100/500 ms rule for the NON-AUTO variants that was missing (1.10).
# Static on the handler bodies, like savedata_sd4: they need a ppu::Context&.
add_executable(savedata_sd19 tests/savedata_sd19.cpp runtime/src/hle/savedata_sfo.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp runtime/src/vfs.cpp)
target_include_directories(savedata_sd19 PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(savedata_sd19 PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(savedata_sd19 PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME savedata_sd19 COMMAND savedata_sd19 ${CMAKE_SOURCE_DIR})

# rsx_method_audit: the RSX FIFO walker now audits every method id against the
# 2762 ids the PS3 actually declares (generated table, regenerable from
# gcm_enums.h + rsx_methods.cpp). An undeclared id used to be latched silently on
# the fast path, which shifts the whole packet into registers draw() reads.
add_executable(rsx_method_audit tests/rsx_method_audit.cpp runtime/src/gpu/rsx_method.cpp runtime/src/log.cpp runtime/src/host.cpp)
target_include_directories(rsx_method_audit PRIVATE runtime/include runtime/src)
target_compile_options(rsx_method_audit PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(rsx_method_audit PRIVATE pthread)
add_test(NAME rsx_method_audit COMMAND rsx_method_audit "${CMAKE_SOURCE_DIR}")
# sysio: sys_io's keyboard and pad rules (hle/sysio_hle.h), driven through the
# same header the imports use. Pure host logic -- no guest memory, no PPU runtime
# -- because the subject is the return codes and the argument-check ORDER, which
# is where the previous handlers were wrong (cellKbInit AFTER the range test,
# cellPadInit clamped at 7, cellPadEnd and cellPadClearBuf answering CELL_OK
# unconditionally).
add_executable(sysio tests/sysio.cpp)
target_include_directories(sysio PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(sysio PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME sysio COMMAND sysio)

# commerce2: sceNpCommerce2's decision logic (hle/commerce2_hle.h), driven
# through the same header the handlers use. Pure host logic -- no guest memory,
# no network -- because the subject is the return codes, their ORDER, and the
# one thing this module must get right offline: the store is unavailable, so
# GETTING DATA fails with RPCS3's codes while CREATING a context and a session
# succeeds. Both halves are asserted, since a session that failed made this
# title abandon a save load (docs/loading-43/REPORT.md).
# error_codes: every code in runtime/kernel.h against RPCS3 ErrorCodes.h. A
# wrong code does not crash -- it makes the title take a branch meant for a
# different failure, which is how ENOTSUP became ENOLICDISC.
# fs_fcntl_e0000017: the lv2_file_e0000017 layout, built the way a title sends it.
# The first implementation read _x4 at +0x10 and _x8 at +0x20 (treating the values
# 0x10/0x20 as offsets), so its own validation failed and the guest got EINVAL.
add_executable(fs_fcntl_e0000017 tests/fs_fcntl_e0000017.cpp)
target_include_directories(fs_fcntl_e0000017 PRIVATE runtime/include)
target_compile_options(fs_fcntl_e0000017 PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME fs_fcntl_e0000017 COMMAND fs_fcntl_e0000017)

add_executable(error_codes tests/error_codes.cpp)
target_include_directories(error_codes PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(error_codes PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME error_codes COMMAND error_codes)

# unresolved_import: the import dispatcher's last branch (no lifted export, no
# handler) through the function it calls, hle::unresolved_import. Pins the code
# -- CELL_ENOSYS 0x80010003, not the predecessor's 0x8001003F sentinel -- the
# once-per-slot naming with its module::name, NID and lr, and the count, which
# must equal the number of log lines. Takes no guest memory on purpose: this
# branch must not be able to write into a caller structure.
add_executable(unresolved_import tests/unresolved_import.cpp runtime/src/hle_unresolved.cpp
               runtime/src/log.cpp runtime/src/host.cpp)
target_include_directories(unresolved_import PRIVATE runtime/include)
target_compile_options(unresolved_import PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME unresolved_import COMMAND unresolved_import)
# spu91_test: an unknown MFC command, an unknown channel, WrTagUpdate > 2 and an
# out-of-range WrOutIntrMbox code leave an OBSERVABLE state (a per-reason counter
# with the first operands) instead of a swallowed log line; RCHCNT stays quiet as
# the console does. PS3BASE_SPU_STRICT_CHANNELS=1 reproduces the reference's halt.
add_executable(spu91_test tests/spu91_test.cpp)
target_include_directories(spu91_test PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(spu91_test PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME spu91_test COMMAND spu91_test)
# reasons_test: an unresolved import says WHICH module is missing and why, from a
# static table (libhttp not in files.firmware, cxml has no parser, ...). The code
# returned is unchanged (CELL_ENOSYS); the reason is a diagnostic string, never a
# branch, and the exit summary groups the count per module.
add_executable(reasons_test tests/reasons_test.cpp runtime/src/hle_unresolved.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(reasons_test PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(reasons_test PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(reasons_test PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME reasons_test COMMAND reasons_test)

# error_codes_ref: the same name-to-value comparison as the table above, run
# against refs/rpcs3 instead of a frozen copy, and extended to the constants that
# live in a .cpp anonymous namespace (runtime/src/lv2/fs.cpp, prx.cpp) which a
# unit test cannot reach. It is the check that finds a code whose number EXISTS
# in the reference but belongs to another name -- CELL_EROFS at 0x80010036
# (CELL_ENOTEMPTY), CELL_PRX_ERROR_NOT_STARTED at 0x8001112E (UNKNOWN_MODULE).
# Exit 77 when the reference tree is absent: a skip, not a green.
find_package(Python3 COMPONENTS Interpreter QUIET)
if (Python3_Interpreter_FOUND)
    add_test(NAME error_codes_ref
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/check-error-codes.py)
    set_tests_properties(error_codes_ref PROPERTIES SKIP_RETURN_CODE 77)
endif()

add_executable(commerce2 tests/commerce2.cpp)
target_include_directories(commerce2 PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(commerce2 PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME commerce2 COMMAND commerce2)

# commerce2_hle: the 26 HANDLERS included whole, called the way the import
# dispatcher calls them, with a real guest context and real guest memory. It
# checks the registration set (the 26 imported names, and NOT the 26 that would
# otherwise fabricate answers), the values that land in r3 and in the caller's
# structures, and the five arguments of the session-done callback. Nothing here
# executes guest code.
# The module source is compiled INTO the test: the 26 HLE_FUNC registrations only
# exist if sceNpCommerce2.cpp is part of the executable, and the test's first
# assertion is that all 26 imported names are registered. Without it the registry
# is empty and the two registration checks fail while everything else passes --
# which reads like a module defect and is a missing translation unit.
# sceNpCommerce2.cpp is NOT listed here: the test includes it whole so that
# every HLE_FUNC in it registers through the test's own hle::Reg constructor,
# which records the handler in a local map. Naming it a second time compiled a
# second copy whose registrations went to the real table, so the test's lookups
# missed and eighteen checks failed while the handlers themselves were correct.
add_executable(commerce2_hle tests/commerce2_hle.cpp
    runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
    runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp
    runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(commerce2_hle PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(commerce2_hle PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(commerce2_hle PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME commerce2_hle COMMAND commerce2_hle)

# netctl: the cellNetCtl decision table (hle/netctl_hle.h) plus the ten handlers,
# called with a real guest context and real guest memory through the same header
# the imports use. Every answer is the console's OFFLINE answer, which is the
# point: RPCS3 answers ETHER_ADDR and the whole of GetNatInfo without a network,
# and refuses the rest with CELL_NET_CTL_ERROR_NOT_CONNECTED. Links the memory
# map and nothing else, so it runs with no game, no GPU and no network.
add_executable(netctl tests/cellNetCtl.cpp
    runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
    runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp
    runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(netctl PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(netctl PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(netctl PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME netctl COMMAND netctl)
# osk_event: the cellSysutil callback contract as cellOskDialog raises it --
# func(status, param, userdata), with the title's pointer in the THIRD slot, and
# the slot resolved when the queue drains rather than when the event is posted.
# The module is included and called with a real ppu::Context; the queue and the
# guest trampoline are local and record their arguments.
add_executable(osk_event tests/osk_event.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(osk_event PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(osk_event PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(osk_event PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME osk_event COMMAND osk_event)
# cellstorage: the three cellStorage exports, called through the handler. They
# answer CELL_OK at once and arm ONE funcFinish through the sysutil queue; a
# null callback is PARAM and arms nothing. Module is cellSysutil, where the
# exports live.
add_executable(cellstorage tests/cellstorage.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(cellstorage PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(cellstorage PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(cellstorage PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME cellstorage COMMAND cellstorage)
# listsave2: cellSaveDataListSave2 through the handler -- funcList, the default
# pick (most recent usable save), then run_op's funcStat/file/done sequence. The
# VFS root is a temporary directory; guest descriptors come from vm::alloc.
add_executable(listsave2 tests/listsave2.cpp runtime/src/hle/savedata_sfo.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp runtime/src/vfs.cpp)
target_include_directories(listsave2 PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(listsave2 PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(listsave2 PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME listsave2 COMMAND listsave2)
# sync2_deadlk: cellSync2MutexLock on a NON-recursive mutex relocked by its owner
# is CELL_SYNC2_ERROR_DEADLK (0x80410c08), not a wait that never ends.
add_executable(sync2_deadlk tests/sync2_deadlk.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(sync2_deadlk PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(sync2_deadlk PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(sync2_deadlk PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME sync2_deadlk COMMAND sync2_deadlk)
# sync_handlers: cellSyncMutexInitialize, the one cellSync export ssx imports
# (NID A9072DEE). RPCS3 cellSync.cpp:41-58: null -> NULL_POINTER (0x80410111),
# unaligned -> ALIGN (0x80410110), else the 4-byte ctrl word is zeroed.
add_executable(sync_handlers tests/sync_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(sync_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(sync_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(sync_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME sync_handlers COMMAND sync_handlers)
# savedata_arity: the STACK arguments of cellSaveData. sp+0x70 carries the 9th
# argument as a big-endian doubleword (low half at +0x74), sp+0x78 the 10th
# (low half at +0x7c). Three handlers used to read the wrong half or the wrong
# slot, and no test filled a stack slot.
add_executable(savedata_arity tests/savedata_arity.cpp runtime/src/hle/savedata_sfo.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp runtime/src/vfs.cpp)
target_include_directories(savedata_arity PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(savedata_arity PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(savedata_arity PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME savedata_arity COMMAND savedata_arity)
# pad_handlers: cellPadGetInfo (648 bytes, raw max_connect, real now_connect),
# GetCapabilityInfo (mask in info[0] only) and the two Info*Mode answers, through
# the handler with real guest memory. The header-level sysio test cannot see any
# of that.
add_executable(pad_handlers tests/pad_handlers.cpp runtime/src/pad_commands.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(pad_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(pad_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(pad_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME pad_handlers COMMAND pad_handlers)
# game_handlers: cellGameGetSizeKB's two measured rules -- each file rounds up to
# a whole KiB before summing (100 one-byte files + PARAM.SFO = 101 KB, not 0),
# and the lock it tests is perm.init, so GetSizeKB after Check -> Permit is
# CELL_OK even though ContentPermit resets the mode.
add_executable(game_handlers tests/game_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp runtime/src/vfs.cpp)
target_include_directories(game_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(game_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(game_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME game_handlers COMMAND game_handlers)
# pamf_handlers: cellPamfGetHeaderSize against a synthetic PAMF header -- the
# magic/version refusals, header_size*0x800, the sizes-add-up check and the
# fileSize == 0 case that skips it.
add_executable(pamf_handlers tests/pamf_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(pamf_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(pamf_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(pamf_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME pamf_handlers COMMAND pamf_handlers)
# mouse_handlers: the five cellMouse exports ssx imports, option (A) of
# scan/mouse-impl.md -- no device: Init/End OK, GetInfo 648 zeroed bytes with
# max_connect capped at 7, and the buffer calls NO_DEVICE before any memset.
add_executable(mouse_handlers tests/mouse_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(mouse_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(mouse_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(mouse_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME mouse_handlers COMMAND mouse_handlers)
# search_handlers: the ten cellSearchUtility exports, registered under that exact
# module name. No media database: Start* hands out an id and CELL_OK, Get* answer
# OUT_OF_RANGE / CONTENT_NOT_FOUND, and never CELL_OK with an unfilled buffer.
add_executable(search_handlers tests/search_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(search_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(search_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(search_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME search_handlers COMMAND search_handlers)
# rtc_handlers: cellRtc's tick arithmetic -- 1970-01-01 is MAGIC, a day is 86400 s
# in microseconds, GetTime_t/SetTime_t round-trip and clamp before the epoch, and
# ConvertUtcToLocalTime treats its argument as MINUTES (rollover included).
add_executable(rtc_handlers tests/rtc_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(rtc_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(rtc_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(rtc_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME rtc_handlers COMMAND rtc_handlers)
# musicdecode_handlers: the seven cellMusicDecodeUtility imports of ssx. Checks the
# callback events (2, 4, 5), the Read2 argument SLOTS (reqSize is a u64 in r5, so
# readSize is r7 and position r8), and that NO_MATCH_FOUND / NO_LPCM_DATA leave the
# caller's buffer alone.
add_executable(musicdecode_handlers tests/musicdecode_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(musicdecode_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(musicdecode_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(musicdecode_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME musicdecode_handlers COMMAND musicdecode_handlers)
# refusal_handlers: the 19 named refusals of cellUsbd and cellAdec, which had
# none. Pins the code (CELL_ENOSYS, never a member of the module's own error
# space), the registration name, and that a refusal writes nothing.
add_executable(refusal_handlers tests/refusal_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(refusal_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(refusal_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(refusal_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME refusal_handlers COMMAND refusal_handlers)
# mic_handlers: the nine cellMic exports ssx imports. A console with no
# microphone still has the library: Init/End answer CELL_OK and every device call
# answers DEVICE_NOT_FOUND (0x8014010e) -- never CELL_OK with a slot that does not
# exist. IsAttached is the one deliberate divergence (the reference returns the
# constant 1 with a TODO).
add_executable(mic_handlers tests/mic_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(mic_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(mic_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(mic_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME mic_handlers COMMAND mic_handlers)
# l10n_convert: cellL10n::L10nConvertStr (NID 931FF25A), the converter rc2
# imports -- the module used to register only l10n_convert_str, so the handler was
# dead code for that title. Pins the BYTE-count meaning of *dst_len in and out,
# the four conversion codes, both UTF-16<->UTF-8 directions, and the size query.
add_executable(l10n_convert tests/l10n_convert.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(l10n_convert PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(l10n_convert PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(l10n_convert PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME l10n_convert COMMAND l10n_convert)
# msgdialog_policy: a dialog with no interface must still answer, and the answer
# must be configurable and logged (decisions/ui-systeme.md). PS3BASE_UI unset or
# "default" answers the affirmative button after 33 ms, "cancel" answers the
# negative one, "wait" leaves it open (the behaviour before the policy).
add_executable(msgdialog_policy tests/msgdialog_policy.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(msgdialog_policy PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(msgdialog_policy PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(msgdialog_policy PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME msgdialog_policy COMMAND msgdialog_policy)
# np: sceNp's decision rules (hle/np_hle.h), driven through the same header the
# 47 imports in runtime/src/hle/np.cpp run. Pure host logic -- the header has no
# guest memory and no PPU context, so this target links nothing at all and runs
# with no game, no GPU and no network. The subject is the ORDER of the checks
# and the codes RPCS3 returns offline, which is where the previous handlers were
# wrong: GetChatRestrictionFlag answering 1, BasicGetEvent answering EXCEEDS_MAX
# instead of NO_EVENT, LookupInit answering 0 without a state, and ScoreInit
# writing through an argument it never had.
add_executable(np tests/np.cpp)
target_include_directories(np PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(np PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME np COMMAND np)
# np_restants: the eleven remaining sceNp imports that have a complete offline
# contract (friend presence, DRM availability, lookup abort/small storage,
# entitlements, signin id, sub-signout, profile GUI, score ctx/term). Each answers
# what an offline console answers, with the code the reference returns.
add_executable(np_restants tests/np_restants.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp runtime/src/vfs.cpp)
target_include_directories(np_restants PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(np_restants PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(np_restants PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME np_restants COMMAND np_restants)
# np3_handlers: the last three sceNp imports (RequestTicket2, LookupUserProfile-
# WithAvatarSizeAsync, ManagerSubSignin). All three answer what an offline console
# answers, write nothing, and SubSignin is honest that its callback never fires.
add_executable(np3_handlers tests/np3_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp runtime/src/vfs.cpp)
target_include_directories(np3_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(np3_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(np3_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME np3_handlers COMMAND np3_handlers)
# osk2_handlers: the two codes cellOskDialogLoadAsync can answer, in the order the
# console checks them: PARAM (0x8002b504) before BUSY (0x8002b105). The handler used
# to answer GET_SIZE_ERROR (0x8002b502) for a dialog already open -- a code the
# reference never returns -- and accepted a null message.
add_executable(osk2_handlers tests/osk2_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(osk2_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_definitions(osk2_handlers PRIVATE OSK2_MODULE="${CMAKE_SOURCE_DIR}/runtime/src/hle/cellOskDialog.cpp")
target_compile_options(osk2_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(osk2_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME osk2_handlers COMMAND osk2_handlers)
# fs4_handlers: four sys_fs contracts that were wrong, exercised through the
# handlers themselves (the test includes lv2/fs.cpp): utime applies BOTH fields,
# chmod answers CELL_OK like the console (it does not chmod), fsync is a real
# fsync with EBADF for a read-only fd, and 821/822 report the mount's block size.
add_executable(fs4_handlers tests/fs4_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp runtime/src/vfs.cpp runtime/src/trace.cpp runtime/src/hostsleep.cpp)
target_include_directories(fs4_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(fs4_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(fs4_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME fs4_handlers COMMAND fs4_handlers)
# clans_handlers: sceNpClansInit/Term, the two sceNpClans imports rc2 uses. The
# reference validates a flag, then the two pointers, then flags != 0, and needs no
# sceNpInit: conditioning it on our NP state would invent a failure.
add_executable(clans_handlers tests/clans_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(clans_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(clans_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(clans_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME clans_handlers COMMAND clans_handlers)
# tus_handlers: sceNpTusInit/Term/CreateTitleCtx, the three sceNpTus imports rc2
# uses. Offline the title context is still allocated locally (the reference does
# not touch the network there), so the answer is a real id, not a refusal.
add_executable(tus_handlers tests/tus_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(tus_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(tus_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(tus_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME tus_handlers COMMAND tus_handlers)
# celp_handlers: the eight cellCelpEnc exports ssx imports, all NAMED refusals.
# The encoder lives in libcelpdec.sprx, which fw/4.91 holds only encrypted: no
# decrypted module exports the core-ops pointer libadec imports, so a refusal is
# the honest answer and a CELL_OK would claim audio was encoded.
add_executable(celp_handlers tests/celp_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(celp_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(celp_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(celp_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME celp_handlers COMMAND celp_handlers)
# bgdl_handlers: cellBGDLGetInfo2, the one cellBGDLUtility import of the four
# games. The reference body is a todo and cellBgdl.h has no CHECK_SIZE, so the
# layout of the CellBGDLInfo array it would write is unproven: a named refusal,
# never a CELL_OK with an unwritten structure.
add_executable(bgdl_handlers tests/bgdl_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(bgdl_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(bgdl_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(bgdl_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME bgdl_handlers COMMAND bgdl_handlers)

# nptrophy: sceNpTrophy, the twelve functions Red Dead Redemption imports. The
# suite includes the module and drives the real handlers with a real ppu::Context
# and real guest memory; hle::Reg, hle::call_guest and hle::sysutil_post are the
# only seams stubbed (no import table, no PPU scheduler, no callback-queue
# thread), and the test asserts what the module HANDS them. The trophy files are
# built by the test -- a synthetic TROPHY.TRP -- so it needs no game data, no GPU
# and no network.
add_executable(nptrophy tests/nptrophy.cpp
    runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
    runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp
    runtime/src/host.cpp runtime/src/log.cpp runtime/src/vfs.cpp)
target_include_directories(nptrophy PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(nptrophy PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(nptrophy PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME nptrophy COMMAND nptrophy)

# avconf: cellVideoOutSetGamma's argument order and its three return codes.
# The identity case is a true CELL_OK; every other in-range gamma is refused
# with NOT_IMPLEMENTED rather than a success that changed no pixel.
add_executable(avconf tests/avconf.cpp)
target_include_directories(avconf PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src")
target_compile_options(avconf PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME avconf COMMAND avconf)

# sysutil: cellSysutil's audio-out, video-out, system-parameter, BGM, cache, OSK
# and progress-bar surface. Pure host logic plus guest memory: the header the
# imports use (runtime/src/hle/sysutil_hle.h) is compiled into the test and its
# return codes and structure offsets are read back out of guest memory. Runs on
# a machine with no game, no GPU and no network.
add_executable(sysutil tests/sysutil.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
# "runtime/include" is relative to the build directory, which works for targets
# built in-tree but not for one configured out of tree: sysutil failed with
# "runtime/regions.h file not found". Use the absolute path, as every other
# target here does.
target_include_directories(sysutil PRIVATE "${CMAKE_SOURCE_DIR}/runtime/include" "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_BINARY_DIR}/include")
target_compile_options(sysutil PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(sysutil PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME sysutil COMMAND sysutil)

# sysutil_handlers: the SAME handlers the imports run (cellSysutil.cpp is
# included), called with a real ppu::Context, so the argument order and the
# value that lands in r3 are checked -- not only the rules in the header. The
# services it calls (msgdialog, osk, vfs, cbwatch) are stubbed, so this runs with
# no game, no GPU and no threads.
add_executable(sysutil_handlers tests/sysutil_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(sysutil_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(sysutil_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(sysutil_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME sysutil_handlers COMMAND sysutil_handlers)

# syscb: the cellSysutil event QUEUE itself, through cellSysutilCheckCallback.
# Order, the read counter taken before each callback, CELL_OK on an empty queue,
# the bound (SYSUTIL_QUEUE_MAX) and the stop are properties of the queue, not of
# any one handler, so they are driven here rather than through sysutil_hle.h.
# cellSysutil.cpp is included and its services are stubbed: no game, no threads.
add_executable(syscb tests/syscb.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(syscb PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(syscb PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(syscb PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME syscb COMMAND syscb)



# voice: cellVoice (libvoice), the module Red Dead Redemption imports 13
# functions from. The suite includes the module and drives the real handlers
# with a real ppu::Context and real guest memory; LV2's queue create/send are
# the only thing stubbed, so the service's events are checked without a
# scheduler. No game, no GPU, no network.
add_executable(voice tests/voice.cpp
    runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
    runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp
    runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(voice PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(voice PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(voice PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME voice COMMAND voice)

# cellAudio: libaudio against refs/.../Modules/cellAudio.cpp. Drives the state
# machine (runtime/src/hle/audio_hle.h) with real guest memory and a stub queue,
# so the layout of CellAudioPortConfig, the exact portSize, the advancing read
# index and the per-period CELL_AUDIO_EVENT_MIX events are all measured, without
# a game, a GPU or an audio device.
add_executable(cellAudio tests/cellAudio.cpp
    runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp
    runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp
    runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(cellAudio PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(cellAudio PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(cellAudio PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME cellAudio COMMAND cellAudio)
# --- Tests that existed as files but were never built -----------------------
# A test that is not a CMake target is a test that silently rots: ppu_op_fuzz
# sat unbuilt while its 4,000,296 checks passed, and nothing would have noticed
# if they had not. These three are wired so `ninja` builds them and ctest runs
# them.
add_executable(ppu_op_fuzz tests/ppu_op_fuzz.cpp)
target_link_libraries(ppu_op_fuzz PRIVATE ps3base_ppu_ops)
target_compile_options(ppu_op_fuzz PRIVATE ${PS3BASE_ARCH_FLAGS} -std=c++20)
add_test(NAME ppu_op_fuzz COMMAND ppu_op_fuzz)

add_executable(pngdec_convert tests/pngdec_convert.cpp)
target_link_libraries(pngdec_convert PRIVATE ps3base_ppu_ops)
target_compile_options(pngdec_convert PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME pngdec_convert COMMAND pngdec_convert)

# cellNetCtl.cpp is already built by the `netctl` target above, with a much
# lighter link set. An earlier change here added a second target for the same
# source; it was redundant and is gone. `netctl` is the registered test.
add_executable(commit_if_merge tests/commit_if_merge.cpp)
target_compile_options(commit_if_merge PRIVATE ${PS3BASE_ARCH_FLAGS})
# The merge drives the REAL loop from runtime/merge_bytes.h. The buffers in the
# test are exactly `size` bytes with no slack, so an overread must be caught by
# the sanitizer rather than silently staying inside an allocation. Could not
# fail without this: the failure mode this test exists for is a read one past
# the end. 
target_include_directories(commit_if_merge PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/runtime/include)
target_compile_options(commit_if_merge PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
target_link_options(commit_if_merge PRIVATE -fsanitize=address,undefined)
add_test(NAME commit_if_merge COMMAND commit_if_merge)
add_executable(guest_index_overflow tests/guest_index_overflow.cpp)
target_compile_options(guest_index_overflow PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME guest_index_overflow COMMAND guest_index_overflow)
add_executable(prx_load_list tests/prx_load_list.cpp)
target_compile_options(prx_load_list PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(prx_load_list PRIVATE "${CMAKE_SOURCE_DIR}/runtime/src")
add_test(NAME prx_load_list COMMAND prx_load_list)

# _sys_prx_get_module_id_by_name used to answer "not found" unconditionally,
# without consulting the registry it already maintains. This pins the real
# lookup: a registered name is found and the id is the registry key, an
# unregistered name is not, and the match is exact, not a prefix. object.h
# pulls in ppu/ops.h, which lives in the generated out/include, so link the
# ops library rather than hand-listing its include dir.
add_executable(prx_get_module_id tests/prx_get_module_id.cpp runtime/src/lv2/object.cpp)
target_compile_options(prx_get_module_id PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(prx_get_module_id PRIVATE ps3base_ppu_ops)
target_include_directories(prx_get_module_id PRIVATE "${CMAKE_SOURCE_DIR}/runtime/src" runtime/include "${CMAKE_SOURCE_DIR}/out/include")
add_test(NAME prx_get_module_id COMMAND prx_get_module_id)

# sys_event_queue_tryreceive had three guest-index defects: a negative size
# returned CELL_OK having received nothing, `arr + n*32` wrapped in uint32_t,
# and neither `arr` nor `number` was validated.
add_executable(event_tryreceive tests/event_tryreceive.cpp)
target_compile_options(event_tryreceive PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(event_tryreceive PRIVATE "${CMAKE_SOURCE_DIR}/runtime/src" runtime/include "${CMAKE_SOURCE_DIR}/out/include")
add_test(NAME event_tryreceive COMMAND event_tryreceive)

# A failed event-flag wait must not write the caller's output: both trywait and
# the blocking wait wrote it before taking the EBUSY/ECANCELED/ETIMEDOUT path.
add_executable(event_flag_output tests/event_flag_output.cpp)
target_compile_options(event_flag_output PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(event_flag_output PRIVATE "${CMAKE_SOURCE_DIR}/runtime/src")
add_test(NAME event_flag_output COMMAND event_flag_output)

# sys_semaphore_post computed `value + n` in int32_t. max may be INT32_MAX, so
# a post at a full semaphore overflowed negative, slipped past the EBUSY guard,
# and left the count negative -- every later wait would block forever.
add_executable(semaphore_post tests/semaphore_post.cpp)
target_compile_options(semaphore_post PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(semaphore_post PRIVATE "${CMAKE_SOURCE_DIR}/runtime/src")
add_test(NAME semaphore_post COMMAND semaphore_post)

# The one range check four handlers share. The per-handler tests used to restate
# this arithmetic locally and passed with the bug reintroduced in the handler.
add_executable(guest_range tests/guest_range.cpp)
target_compile_options(guest_range PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(guest_range PRIVATE runtime/include)
add_test(NAME guest_range COMMAND guest_range)

# The overlay's level scale: seed table, cycle (including 3 -> 0) and the
# pre-levels API. overlay.cpp is the only runtime TU it needs, and the four
# counters draw_frame() references are stubbed in the test itself, so this stays
# a device-free test.
add_executable(overlay_levels tests/overlay_levels.cpp runtime/src/gpu/overlay.cpp)
target_compile_options(overlay_levels PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(overlay_levels PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src")
add_test(NAME overlay_levels COMMAND overlay_levels)

# Le rasteriseur de l'overlay : le niveau 0 n'ecrit pas un octet, le niveau 1
# reste dans son panneau en haut a gauche, et aucun niveau n'ecrit au-dela de
# w*h*4 (64 octets canaris apres le tampon, a 240x80 ou le panneau depasse la
# trame). Meme TU que overlay_levels, memes stubs, executable separe pour ne pas
# les dupliquer.
add_executable(fps_overlay tests/fps_overlay.cpp runtime/src/gpu/overlay.cpp)
target_compile_options(fps_overlay PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(fps_overlay PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src")
add_test(NAME fps_overlay COMMAND fps_overlay)

# The SPU segment table: `base + i * 0x18` in uint32_t wrapped to low, mapped
# guest memory. Latent for this title (it never calls the SPU), not for the other
# title that shares this runtime.
add_executable(spu_segments tests/spu_segments.cpp)
target_compile_options(spu_segments PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(spu_segments PRIVATE "${CMAKE_SOURCE_DIR}/runtime/src")
add_test(NAME spu_segments COMMAND spu_segments)

# cellVdecGetPicture's destination decision: null, past 4 GiB, and a length that
# does not fit pgw::write's uint32_t. Calls the real function the handler uses.
add_executable(vdec_dest tests/vdec_dest.cpp)
target_compile_options(vdec_dest PRIVATE ${PS3BASE_ARCH_FLAGS})
target_include_directories(vdec_dest PRIVATE runtime/include)
add_test(NAME vdec_dest COMMAND vdec_dest)

# cellVdecGetPicture: a null destination returned CELL_OK having delivered
# nothing, the destination range was unchecked, and a size_t length was
# truncated into pgw::write's uint32_t parameter.
add_executable(vdec_get_picture tests/vdec_get_picture.cpp)
target_compile_options(vdec_get_picture PRIVATE ${PS3BASE_ARCH_FLAGS})
add_test(NAME vdec_get_picture COMMAND vdec_get_picture)

# The dead-test gap hid three times in this tree (tests never compiled, targets
# never linked, tests built but never registered), and each time the suite looked
# green because the missing check was not in the list. This test runs
# tools/check-tests.sh, which fails when a built executable is not registered, so
# the gap is a red test instead of a prose note. See docs/dev/test-runner-gaps.md.
add_test(NAME check_tests COMMAND ${CMAKE_SOURCE_DIR}/tools/check-tests.sh ${CMAKE_BINARY_DIR})

# The range-extent detector found two guards that stopped short of what they protected --
# 0x1100 against 0x1200, 4 bytes against 0xa2c. It returns 0 with the count printed, so it
# fails only when a guard is provably shorter than a read inside its scope. A review aid that
# runs nowhere is a file; this makes it a test.
find_package(Python3 COMPONENTS Interpreter QUIET)
if (Python3_Interpreter_FOUND)
    add_test(NAME check_range_extents
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/check-range-extents.py
                     ${CMAKE_SOURCE_DIR}/runtime/src)
    set_tests_properties(check_range_extents PROPERTIES
                         FAIL_REGULAR_EXPRESSION "[1-9][0-9]* guard\(s\) too short")

    # A profile carries IDENTITY only. The common runtime must treat every title
    # the same, like the console does, so no game name, title id, profile macro
    # or hard-coded image may appear in runtime/src outside runtime/src/game/.
    # This is a rule that decays in review -- "gowa.log", L"GOWA" and
    # PS3BASE_PROFILE_GOWA all passed unnoticed -- so it is checked here.
    add_test(NAME check_no_game_conditions
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/check_no_game_conditions.py
             WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/out/conformance/tests.cpp")
    add_executable(ppu_conformance tests/ppu_conformance/harness.cpp "${CMAKE_SOURCE_DIR}/out/conformance/tests.cpp")
    target_include_directories(ppu_conformance PRIVATE tests/ppu_conformance)
    target_link_libraries(ppu_conformance PRIVATE ps3base_ppu_ops)
    target_compile_options(ppu_conformance PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_CLANG}${PS3BASE_GENERATED_OPT})
endif()

set(GOWA_JOBS_OWN "${CMAKE_SOURCE_DIR}/runtime/src/jobsys/jobs_whole.cpp" "${CMAKE_SOURCE_DIR}/runtime/src/jobsys/jobs_inplace.cpp")
set(GOWA_BENCH_GEN ${GOWA_SPU_GEN_SOURCES})
list(FILTER GOWA_BENCH_GEN EXCLUDE REGEX "/jwhole/w_[0-9a-f]+_gen[.]cpp$")

# spu_bench compiles edge_ovl.cpp, which #includes edge_ovl_gen.h. That header is
# generated by tests/edge/ovl_cgen.py from a *different title's* ELF
# (bin/01.12/GOWA.patched.elf), which a clean checkout must not contain: game
# material stays out of git by rule. Without it spu_bench cannot compile, so a
# full `ninja` fails even though the game itself builds and runs -- the game only
# compiles edge_ovl_probe.cpp, which has its own no-codegen stub.
#
# Build spu_bench only when the generated header is present; otherwise it is
# skipped with a note instead of breaking the whole build.
if(EXISTS "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_ovl_gen.h")
    add_executable(spu_bench tests/spu_bench/bench.cpp runtime/src/spu/interpreter.cpp runtime/src/spu/aot.cpp runtime/src/spu/hle.cpp runtime/src/spu/hle_builtin.cpp runtime/src/spu/texcreator_native.cpp ${GOWA_EDGE_SOURCES} ${GOWA_RENJOB_SOURCES} ${GOWA_SCREAM_SOURCES} ${GOWA_CLOTH_SHADOWS_SOURCES} ${GOWA_MESHPREP_SOURCES} ${GOWA_PM_SOURCES} ${GOWA_BENCH_GEN} ${GOWA_JOBS_OWN} runtime/src/log.cpp)
    target_include_directories(spu_bench PRIVATE runtime/include runtime/src/spu)
    target_link_libraries(spu_bench PRIVATE ps3base_spu ps3base_ppu_ops $<$<BOOL:${WIN32}>:dbghelp>)
    target_compile_options(spu_bench PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_CLANG}-frounding-math ${PS3BASE_EH})
else()
    message(STATUS "spu_bench skipped: edge_ovl_gen.h not generated (run tools/setup.py edge_ovl with the title ELF)")
endif()

# spu_live links the whole runtime object set, which contains the HLE image
# decoders and therefore calls stb_image. stb_image_impl.cpp is only added to
# GOWA_RUNTIME_SOURCES when third_party/stb is present, so spu_live failed to
# link with undefined stbi_load_from_memory. Give it the same implementation
# the runtime gets, under the same condition.
set(SPU_LIVE_STB)
if(EXISTS "${CMAKE_SOURCE_DIR}/third_party/stb/stb_image.h" AND EXISTS "${CMAKE_SOURCE_DIR}/runtime/src/launcher/stb_image_impl.cpp")
    set(SPU_LIVE_STB "${CMAKE_SOURCE_DIR}/runtime/src/launcher/stb_image_impl.cpp")
endif()
add_executable(spu_live tests/spu_bench/bench.cpp $<TARGET_OBJECTS:ps3base_runtime> $<TARGET_OBJECTS:ps3base_volk> ${SPU_LIVE_STB})
target_include_directories(spu_live PRIVATE runtime/include runtime/src/spu "${CMAKE_SOURCE_DIR}/third_party/stb")
target_compile_definitions(spu_live PRIVATE SPU_BENCH_LIVE)
target_link_libraries(spu_live PRIVATE ps3base_ppu ps3base_spu ps3base_ppu_ops ${PS3BASE_SYS_LIBS} glslang SPIRV glslang-default-resource-limits)
# spu_live links the ps3base_runtime objects, wgpu_backend.cpp included. Without
# the wgpu-native library every wgpu* call in that object is undefined at link
# time, which is what the full test build hit (217 undefined references, 50
# distinct symbols, at 14cb550a).
if(PS3BASE_WGPU_LIB)
    target_link_libraries(spu_live PRIVATE "${PS3BASE_WGPU_LIB}")
endif()
target_compile_options(spu_live PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_CLANG}-frounding-math ${PS3BASE_EH})

set(GOWA_STREAMLINE_DIR "${CMAKE_SOURCE_DIR}/third_party/streamline" CACHE PATH "Extracted NVIDIA Streamline SDK (optional, enables GOWA_DLSSG)")
if(WIN32 AND EXISTS "${GOWA_STREAMLINE_DIR}/include/sl.h" AND EXISTS "${GOWA_STREAMLINE_DIR}/lib/x64/sl.interposer.lib")
    message(STATUS "Streamline SDK: ${GOWA_STREAMLINE_DIR}")
    target_compile_definitions(ps3base_runtime PRIVATE GOWA_HAVE_STREAMLINE)
    if(NOT EXISTS "${GOWA_STREAMLINE_DIR}/external/ngx-sdk/include/nvsdk_ngx_params.h")
        target_compile_definitions(ps3base_runtime PRIVATE GOWA_DLSS_DEFAULT_DIR="${CMAKE_SOURCE_DIR}/dlss")
    endif()
    target_include_directories(ps3base_runtime PRIVATE third_party/renderdoc "${GOWA_STREAMLINE_DIR}/include")
    foreach(t ps3base spu_live)
        target_link_libraries(${t} PRIVATE "${GOWA_STREAMLINE_DIR}/lib/x64/sl.interposer.lib" delayimp)
        target_link_options(${t} PRIVATE /DELAYLOAD:sl.interposer.dll)
    endforeach()
    set(GOWA_SL_DLLS sl.interposer.dll sl.common.dll sl.dlss_g.dll sl.reflex.dll sl.pcl.dll NvLowLatencyVk.dll)
    foreach(dll ${GOWA_SL_DLLS})
        add_custom_command(TARGET ps3base POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${GOWA_STREAMLINE_DIR}/bin/x64/${dll}" "$<TARGET_FILE_DIR:ps3base>/${dll}")
    endforeach()
else()
    message(STATUS "Streamline SDK not found, DLSS frame generation disabled")
endif()

set(GOWA_NGX_INCLUDE "${GOWA_STREAMLINE_DIR}/external/ngx-sdk/include")
if(WIN32 AND EXISTS "${GOWA_NGX_INCLUDE}/nvsdk_ngx_params.h" AND EXISTS "${GOWA_NGX_INCLUDE}/nvsdk_ngx_defs_vk.h")
    message(STATUS "NGX SDK headers: ${GOWA_NGX_INCLUDE}")
    target_compile_definitions(ps3base_runtime PRIVATE GOWA_HAVE_NGX GOWA_DLSS_DEFAULT_DIR="${CMAKE_SOURCE_DIR}/dlss")
    target_include_directories(ps3base_runtime PRIVATE third_party/renderdoc "${GOWA_NGX_INCLUDE}")
    add_library(gowa_nvngx SHARED runtime/ngx_bridge/bridge.c)
    set_target_properties(gowa_nvngx PROPERTIES OUTPUT_NAME gowa_nvngx)
    foreach(t ps3base spu_live)
        add_dependencies(${t} gowa_nvngx)
        target_link_libraries(${t} PRIVATE version)
    endforeach()
else()
    message(STATUS "NGX SDK headers not found, DLSS neural rendering disabled")
endif()

file(GLOB GOWA_MEDIA_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/runtime/src/media/*.cpp")
add_executable(vdec_test tests/vdec_test/main.cpp ${GOWA_MEDIA_SOURCES} runtime/src/log.cpp)
target_include_directories(vdec_test PRIVATE runtime/include)
if(NOT WIN32)
    target_link_libraries(vdec_test PRIVATE ps3base_ppu_ops ${PS3BASE_SYS_LIBS})
    if(GOWA_AVCODEC_FOUND)
        target_compile_definitions(vdec_test PRIVATE GOWA_HAVE_FFMPEG)
    endif()
endif()
target_compile_options(vdec_test PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_EH})

# vdec_codec: cellVdec's codec contract, driven through the handlers themselves.
# MPEG-2 is the one codec this runtime decodes; every other codec type the console
# accepts is a NAMED refusal (CELL_ENOSYS, nothing written into CellVdecAttr) instead of
# the CELL_VDEC_ERROR_ARG that blamed the caller for a limit of ours. It also pins O3:
# libsmvd2.sprx is no longer forced to HLE, because no libsmvd2 export is registered to
# serve it -- the override only suppressed the lifted PRX and sent its imports to
# r3 = 0x8001003F. GOWA_MEDIA_SOURCES is here because the file probes for a native
# decoder at load time.
add_executable(vdec_codec tests/vdec_codec.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/symbols.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp ${GOWA_MEDIA_SOURCES})
target_include_directories(vdec_codec PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(vdec_codec PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(vdec_codec PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME vdec_codec COMMAND vdec_codec)

add_executable(spu_conformance tests/spu_conformance/harness.cpp runtime/src/spu/interpreter.cpp)
target_include_directories(spu_conformance PRIVATE runtime/include)
target_link_libraries(spu_conformance PRIVATE ps3base_ppu_ops)
target_compile_options(spu_conformance PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_EH})
# NOT registered with ctest: the harness takes <dir> <rpcs3 output> and needs
# conformance vectors generated from RPCS3, which this checkout does not carry.
# Registering it without them makes ctest red on a test that cannot run, which
# is the opposite failure from the one this round is fixing.

# --- UWP host -------------------------------------------------------------
# A DLL the UWP shell loads: see runtime/src/platform/uwp_entry.cpp for why the
# boundary is a C symbol, and the guide (5.16) for the shell side.
option(PS3BASE_BUILD_UWP_DLL "Build the runtime as a DLL the UWP shell loads" OFF)
if(PS3BASE_BUILD_UWP_DLL)
    # vk_nop.cpp is part of the runtime object library (runtime/src/gpu/*.cpp):
    # it fills every Vulkan entry point with a no-op, because an app container has
    # no Vulkan but the RSX decoder still records commands on its way to wgpu.
    add_library(ps3base_uwp SHARED runtime/src/platform/uwp_entry.cpp runtime/src/main.cpp
                runtime/src/launcher/stb_image_impl.cpp
                "${PS3BASE_GENERATED_DIR}/table.cpp"
                $<TARGET_OBJECTS:ps3base_runtime> $<TARGET_OBJECTS:ps3base_volk>)
    set_target_properties(ps3base_uwp PROPERTIES OUTPUT_NAME "ps3base_uwp" PREFIX "")
    # IDENTITY, not a game condition. These two values say WHICH image the
    # package boots and under which id its data lives; they cannot change how
    # the runtime behaves, and no source file is selected by them. Every
    # identity in runtime/src/game/ is compiled in, so a build cannot silently
    # lose one and no `if(game)` appears at configure time -- the runtime picks
    # the identity by name, exactly as a console reads the disc it was given.
    set(PS3BASE_UWP_PROFILE "" CACHE STRING "Guest image the UWP package boots (identity only)")
    set(PS3BASE_UWP_TITLE_ID "" CACHE STRING "Title id of the packaged game (identity only)")
    target_compile_definitions(ps3base_uwp PRIVATE PS3BASE_UWP=1
        PS3BASE_UWP_PROFILE="${PS3BASE_UWP_PROFILE}"
        PS3BASE_UWP_TITLE_ID="${PS3BASE_UWP_TITLE_ID}")
    # profile_gta.cpp and profile_lego.cpp are excluded from the shared object
    # library (see GOWA_RUNTIME_SOURCES above), so the UWP target compiles them
    # itself. profile_gowa.cpp stays in the library and arrives through
    # $<TARGET_OBJECTS:ps3base_runtime>; adding it here would define it twice.
    target_sources(ps3base_uwp PRIVATE
        runtime/src/game/profile_gta.cpp
        runtime/src/game/profile_lego.cpp)
    # A profile is identity. tools/check_no_game_conditions.py also rejects a
    # behaviour override inside runtime/src/game/ (ctest check_no_game_conditions).
    target_include_directories(ps3base_uwp PRIVATE runtime/include third_party/volk third_party/stb)
    target_compile_options(ps3base_uwp PRIVATE ${PS3BASE_ARCH_FLAGS} ${PS3BASE_EH})
    target_link_libraries(ps3base_uwp PRIVATE ps3base_ppu ps3base_spu ps3base_ppu_ops
                          ${PS3BASE_SYS_LIBS} glslang SPIRV glslang-default-resource-limits)
    # main.cpp is compiled HERE, not in the object library, so it needs the same
    # WebGPU define: without it the wgpu device was never brought up and the
    # console ran with no renderer at all (measured: no "device ready" line).
    if(EXISTS "${WGPU_DIR}/include/webgpu/webgpu.h")
        target_compile_definitions(ps3base_uwp PRIVATE PS3BASE_HAVE_WGPU=1)
        target_include_directories(ps3base_uwp PRIVATE "${WGPU_DIR}/include")
    endif()
    if(EXISTS "${WGPU_DIR}/lib/libwgpu_native.dll.a")
        target_link_libraries(ps3base_uwp PRIVATE "${WGPU_DIR}/lib/libwgpu_native.dll.a")
    endif()
    # The DLL keeps wgpu dynamic: linking the STATIC archive pulls Rust's std in
    # and drags ws2_32/ntdll along, which the app container refuses. The import
    # library must come from the same wgpu build as the DLL it will load, or a
    # newer entry point (measured: wgpuRenderPassEncoderDrawIndexed) is missing.
    # The runtime's entry is main(); the DLL calls it under a C name.
    target_compile_definitions(ps3base_uwp PRIVATE main=ps3base_main)
endif()

