"""PlatformIO extra script of the native test environment.

On Windows, installs the MinGW toolchain (toolchain-gccmingw32) and puts its
bin directory on PATH — the native platform needs it there. On Linux and macOS
the native platform uses the system compiler, so nothing is done.
"""
import os
import platform

from platformio.platform.factory import PlatformFactory

Import("env")  # noqa: F821 (SCons global)

if platform.system() == "Windows":
    toolchain = "toolchain-gccmingw32"
    pio_platform = PlatformFactory.newPlatform(env.GetPioPlatform(), env.Board())  # noqa: F821
    if not pio_platform.get_package_dir(toolchain):
        pio_platform.install_package(toolchain)
    env.PrependENVPath(  # noqa: F821
        "PATH", os.path.join(pio_platform.get_package_dir(toolchain), "bin")
    )