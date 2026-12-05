"""PlatformIO extra script of the native test environment (US-073).

Links the C++ runtime statically into the test programs. With the DLLs, the
std::string code runs inside libstdc++-6.dll and never calls the operator new a test
defines, so test_nut_table could not count String allocations. build_flags would only
reach the compiler: the flags go to LINKFLAGS here.

- Windows (MSYS2 UCRT64 GCC): -static, which also links libwinpthread, so the test
  programs need no MinGW DLL at run time and PATH does not matter.
- Linux (GCC): -static-libstdc++ -static-libgcc.
- macOS (Apple Clang): nothing, Clang rejects the GCC-only flags.
"""
import platform

Import("env")  # noqa: F821 (SCons global)

system = platform.system()
if system == "Windows":
    env.Append(LINKFLAGS=["-static"])  # noqa: F821
elif system == "Linux":
    env.Append(LINKFLAGS=["-static-libstdc++", "-static-libgcc"])  # noqa: F821
