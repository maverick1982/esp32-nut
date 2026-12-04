"""PlatformIO extra script of the native test environment.

On Windows, adds the MinGW toolchain (toolchain-gccmingw32) that the native
platform needs there. On Linux (CI ubuntu runners and dev machines) the native
platform already uses the system GCC, so nothing is added and the tests build
and run as ordinary Linux binaries.
"""
import platform

Import("env")  # noqa: F821 (SCons global)

if platform.system() == "Windows":
    env.PackageToolchain("toolchain-gccmingw32")  # noqa: F821
