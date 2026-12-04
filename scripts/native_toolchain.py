"""PlatformIO extra script of the native test environment.

On Windows, installs the MinGW toolchain (toolchain-gccmingw32) and puts its
bin directory on PATH — the native platform needs it there. On Linux and macOS
the native platform uses the system compiler, so nothing is done.
"""
import os
import platform

from platformio.package.manager.platform import PlatformPackageManager

Import("env")  # noqa: F821 (SCons global)

if platform.system() == "Windows":
    toolchain = "toolchain-gccmingw32"
    pm = PlatformPackageManager()
    pkg = pm.get_package(toolchain)
    if not pkg:
        pkg = pm.install(spec=toolchain)
    env.PrependENVPath(  # noqa: F821
        "PATH", os.path.join(pkg.path, "bin")
    )