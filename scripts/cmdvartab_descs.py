#!/usr/bin/env python3
"""Print the VARDESC lines of NUT's data/cmdvartab as the C++ rows of NutTable::describe().

The rows go to stdout, in the order of the file, one per line:
  { "ups.status", "UPS status" },
Paste them into the descs[] table of lib/USBHostUPS/src/UpsVariables.h after nut_repo
moves (US-071). test_rw_catalog checks the table against the same file.

Usage:
  python -I scripts/cmdvartab_descs.py [path/to/cmdvartab]

The default path is nut_repo/data/cmdvartab. A description holding a character that
needs escaping in C++ or in the NUT protocol (\\ or ") stops the script with an error.
"""

import re
import sys

VARDESC = re.compile(r'^VARDESC\s+(\S+)\s+"(.*)"\s*$')


def rows(lines):
    out = []
    for line in lines:
        if not line.startswith("VARDESC"):
            continue
        m = VARDESC.match(line.rstrip("\r\n"))
        if not m:
            raise ValueError(f"unexpected VARDESC line: {line.rstrip()}")
        name, text = m.group(1), m.group(2)
        if "\\" in text or '"' in text:
            raise ValueError(f"description needs escaping: {name}")
        out.append(f'        {{ "{name}", "{text}" }},')
    return out


def main(argv):
    path = argv[1] if len(argv) > 1 else "nut_repo/data/cmdvartab"
    with open(path, encoding="utf-8", newline="") as f:
        result = rows(f.read().split("\n"))
    # Bytes, so that Windows does not turn the LF line endings into CRLF
    sys.stdout.buffer.write(("\n".join(result) + "\n").encode("utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
