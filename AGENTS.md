# AGENTS.md

Instructions for AI coding agents (Claude Code, Gemini CLI, Antigravity, Codex, Cursor, Copilot, ...)
working on this repository. They apply to every contributor. Personal preferences of a single
contributor do not belong here: see "Personal rules" at the end.

## Project

ESP32 firmware that bridges USB-HID (and some USB-serial) UPS units to the Network UPS Tools (NUT)
protocol, with a web UI. C++ on Arduino (pioarduino, precompiled ESP-IDF core) built with PlatformIO.

- `src/` firmware (board, core, network), `lib/` libraries (`USBHostUPS`, vendored `usb_host_hid`
  with marked deviations, see ADR 0007/0008), `data/www/` web UI, `test/` native unit tests,
  `e2e/` Playwright tests, `scripts/` build and release helpers.
- `docs/adr/` architecture decisions, `docs/concepts/` architecture and NUT compliance,
  `docs/releases/` release notes, `.archetipo/` backlog, specs and plans.

## Build and test

- Firmware: `pio run -e esp32-s3-standard` (other boards: `arduino-nano-esp32`, `esp32-p4-eth`,
  `esp32-p4-eth-v1`). If `pio` is not in the PATH, use `~/.platformio/penv/Scripts/pio`.
- Native unit tests: `pio test -e native`, with the host compiler in the PATH: GCC on Linux,
  Apple Clang on macOS, MSYS2 UCRT64 GCC on Windows (README, "Native unit tests"). On Windows,
  when `C:\msys64\ucrt64\bin` is not in the system PATH, the build fails with "g++ not
  recognized"; add it to the session first:
  - PowerShell: `$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH`
  - Bash: `export PATH="/c/msys64/ucrt64/bin:$PATH"`
- Python tests of the helper scripts: `python -m unittest discover -s scripts/tests`.
- E2E tests of the web UI: `npm run e2e` (Playwright).
- After changing anything in `data/www/`, run `python scripts/embed_web.py` by hand: the
  PlatformIO pre-script does not regenerate the embedded pages.
- `sdkconfig.defaults` has no effect with the Arduino framework (the core is precompiled).

## NUT reference sources

- The upstream NUT repository is the source of truth for drivers, tables and protocol behaviour
  (ADR 0003). Read it locally in `nut_repo/` instead of searching the web.
- `nut_repo/` is not versioned. When it is missing, the first `pio test -e native` downloads
  the commit pinned in the first line of `nut_repo.commit` (`scripts/native_nut_repo.py`); an
  existing `nut_repo/` is never modified. Several native tests (e.g. `test_nut_table`) fail
  without it or on another commit.
- Without network access, clone it by hand:
  `git clone https://github.com/networkupstools/nut nut_repo` then
  `git -C nut_repo checkout <hash from nut_repo.commit>`.
- In a git worktree, linking `nut_repo/` from the main checkout (on Windows a junction) is
  optional: without the link, the native tests download a copy.

## Architecture decisions (ADR)

- Read `docs/adr/index.md` before planning architectural or refactoring work.
- Accepted ADRs are constraints: do not add dependencies, patterns or architectural changes that
  contradict one without discussing it with the maintainer first.
- In implementation plans, state whether the work touches, respects or introduces an ADR.

## Design and tests

- Follow the SOLID principles, as ADR 0010 applies them to this firmware:
  - one responsibility per module and per class (ADR 0010 module map);
  - extend through the existing extension points (a driver subclass, a table row, a board
    profile) instead of adding special cases to shared code;
  - a subclass works wherever its base class is used: no caller checks the concrete type of
    an `IUPSDriver` or of a `GenericDriver` subclass;
  - small interfaces shaped on what the consumer needs (the consumer-facing UPS interface,
    the driver-facing transport interface);
  - depend on interfaces and inject them through the constructor or `begin()`; no new globals.
- Keep the code modular and maintainable: functions with one purpose, no duplicated logic,
  names that say what the code does, no dead or commented-out code. Choose the simplest
  design that meets the requirement; do not add abstractions for hypothetical needs.
- Put decision logic in hardware-free units with native tests; keep the ESP-IDF, Arduino and
  USB calls in thin adapters (ADR 0010).
- Refactoring and behaviour changes go in separate commits (ADR 0010).
- Write the tests first (TDD), for features and bugs alike:
  1. write or extend a native unit test or a replay fixture that describes the expected
     behaviour;
  2. run it and check that it fails for the expected reason;
  3. write the minimum code that makes it pass, then refactor with the tests green;
  4. run the whole native suite before committing.
  Web UI changes get a new or extended Playwright test in `e2e/`.
- Where a test first is not practical (timing of the USB layer, ADR 0008; code that only runs
  on the board), say so in the plan or in the PR and state how the change is verified instead
  (test firmware for the testers, hardware test).

## Working on bugs

- Separate facts (backed by logs, specs, tests, upstream code) from hypotheses, and say which is
  which. Do not base a code change on an unverified hypothesis: confirm it first, or ask for more
  logs.
- Start from a test (unit test or replay fixture) that reproduces the bug and fails for the
  expected reason, then fix the code ("Design and tests").

## Code and files

- Code comments, commit messages, PRs and GitHub texts are in English.
- Line endings are LF (`.gitattributes`).
- Edit sources with your agent's file-editing tools. Do not rewrite sources with inline
  scripts (`python - <<EOF`, `sed -i`, `perl -pi`): on Windows they have turned `'\0'` into
  a raw NUL byte and rewritten files with CRLF.
- For mechanical changes across many files, write the script to a file first (open files with
  `newline=''` in Python) or use an existing one in `scripts/`.
- Before committing, `git diff --numstat` must not show `-	-` for a source file: that means it
  became binary (NUL byte).

## Documentation

- Formal, technical tone in `docs/` and in the README ("This document describes...", not
  "Welcome to your device...").
- `README.md` and `README.it.md` are parallel, section by section: every change to one goes,
  translated, into the other.

## Documentation format (OKF)

`docs/` is an [Open Knowledge Format](https://github.com/open-knowledge-format/open-knowledge-format/blob/main/SPEC.md)
bundle (v0.3).

- Every Markdown file in `docs/` starts with YAML frontmatter: `type` (required by OKF), plus
  `title`, `description` (one sentence) and `tags` (project convention).
- Types in use: `concept`, `decision` (ADR), `plan`, `reference`, `issue`, `template`.
  Reuse one of them; add a new type only when none fits.
- Each folder has an `index.md` listing its documents as `* [Title](relative/path.md) - description`.
  Update it when you add, rename or remove a document.
- `index.md` and `log.md` are reserved names: never use them for a document.
- Links are standard relative Markdown links `[text](path)`; no `[[wikilinks]]`.
- Dates in frontmatter are `YYYY-MM-DD` or RFC 3339 with an offset; quote values that look like
  numbers (`okf_version: "0.3"`).
- `docs/tracking/` holds local work notes (issues, PRs, releases, specs) and is not versioned.

## Git and GitHub

- Branches: `fix/issue-<N>-<slug>` for bugs, `feature/issue-<N>-<slug>` for features,
  `feature/us-<NNN>-<slug>` for backlog specs without an issue.
- Commits follow Conventional Commits with a scope: `fix(usb): ... (#163)`,
  `feat(US-156): ...`, `docs(release): ...`, `chore(backlog): ...`.
- Link issues with `Refs #N`, never `Closes #N` / `Fixes #N`: issues stay open until the release
  that ships the change, and the maintainer closes them.
- Exception: when an issue needs only a documentation change that is live once it is on `main`
  (for example a tested model added to the README), it does not wait for the release. The
  maintainer closes it when nothing else is pending, such as a test asked of the reporter.
  The release notes can still cite it.
- Release notes (`docs/releases/<tag>.md`) are written just before the release: do not add tasks
  for them in plans. Their text cites GitHub issues (`#N`) only, never backlog codes (`US-NNN`),
  which may appear only in the frontmatter.
- When closing an issue, write "just comment here and I'll reopen it", not "feel free to reopen":
  a reporter cannot reopen an issue closed by someone else.

## Personal rules

If `AGENTS.local.md` exists in the repository root, read it too: it holds the personal preferences
of the contributor working in this checkout and is not versioned.
