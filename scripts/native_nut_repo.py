"""PlatformIO pre: script of the native test environments (US-160).

Downloads the NUT sources into nut_repo/ at the commit of nut_repo.commit when they are
missing, so a fresh clone runs the whole native suite without a manual step. The logic
is in nut_repo_fetch.py; the result never stops the build.

Nothing happens with the clean target or while the IDE dumps the IntelliSense data
(__idedata): opening the project never goes to the network.
"""
import os
import sys

Import("env")  # noqa: F821 (SCons global)

if not (env.IsCleanTarget() or env.IsIntegrationDump()):  # noqa: F821
    project_dir = env.subst("$PROJECT_DIR")  # noqa: F821
    sys.dont_write_bytecode = True
    sys.path.insert(0, os.path.join(project_dir, "scripts"))
    from nut_repo_fetch import ensure_nut_repo

    ensure_nut_repo(project_dir)
