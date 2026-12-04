"""PlatformIO extra script of the native test environment.

On Windows, installs the MinGW toolchain (toolchain-gccmingw32) and puts its
bin directory on PATH — the native platform needs it there. On Linux and macOS
the native platform uses the system compiler, so nothing is done.
"""
import os
import platform

Import("env")  # noqa: F821 (SCons global)

if platform.system() == "Windows":
    toolchain = "toolchain-gccmingw32"
    pio_platform = PioPlatform()  # noqa: F821 (PlatformIO global)
    # Install the package if it is not present yet (like PackageToolchain did)
    if not pio_platform.get_package_dir(toolchain):
        pio_platform.install_package(toolchain)
    toolchain_bin = os.path.join(pio_platform.get_package_dir(toolchain), "bin")
    env.PrependENVPath("PATH", toolchain_bin)  # noqa: F821 (SCons global)