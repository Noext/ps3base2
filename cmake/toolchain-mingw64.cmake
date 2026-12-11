# mingw-w64 cross toolchain for the Windows x64 platform check.
#
#   cmake -B build-win -DPS3BASE_PLATFORM_ONLY=ON \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake
#
# This is a GATE, not the shipping toolchain: it compiles the platform layer
# against the Windows API and its executables run under Wine, which is how the
# port learns today whether it still builds and behaves for Windows. The
# console build is MSVC (UWP needs the MSVC ABI and C++/WinRT, which mingw
# cannot produce) and is run on a Windows machine.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)

# Link the mingw runtime statically (-static covers libstdc++, libgcc and
# winpthread). A Windows build that needs libstdc++-6.dll, libgcc_s_seh-1.dll
# and libwinpthread-1.dll next to it does not run in a bare Wine prefix, and a
# console package cannot carry DLLs the loader will not find:
#   err:module:import_dll Library libwinpthread-1.dll ... not found
#   status c0000135
# Measured both ways. The cost is binary size, paid once.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")

# Programs come from the host; headers and libraries from the target prefix.
set(CMAKE_FIND_ROOT_PATH /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
