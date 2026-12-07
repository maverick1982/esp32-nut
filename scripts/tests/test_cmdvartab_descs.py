"""Unit tests of scripts/cmdvartab_descs.py (US-071).

Run from the project root: python -m unittest discover -s scripts/tests -v
"""
import io
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import cmdvartab_descs  # noqa: E402

SAMPLE = (
    "# Network UPS Tools - command and variable description table\n"
    "VARDESC ups.status \"UPS status\"\n"
    "CMDDESC load.off \"Turn off the load immediately\"\n"
    "VARDESC\tbattery.charge\t\"Battery charge (percent of full)\"\r\n"
)


class RowsTest(unittest.TestCase):
    def test_only_vardesc_lines_in_file_order(self):
        self.assertEqual(cmdvartab_descs.rows(SAMPLE.split("\n")), [
            '        { "ups.status", "UPS status" },',
            '        { "battery.charge", "Battery charge (percent of full)" },',
        ])

    def test_description_needing_escape_is_refused(self):
        with self.assertRaises(ValueError):
            cmdvartab_descs.rows(['VARDESC x.y "a \\"quoted\\" text"'])

    def test_malformed_vardesc_is_refused(self):
        with self.assertRaises(ValueError):
            cmdvartab_descs.rows(["VARDESC ups.status UPS status"])


class MainTest(unittest.TestCase):
    def test_writes_lf_line_endings(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "cmdvartab")
            with open(path, "w", encoding="utf-8", newline="") as f:
                f.write(SAMPLE)
            out = io.BytesIO()
            fake_stdout = mock.Mock(buffer=out)
            with mock.patch.object(cmdvartab_descs.sys, "stdout", fake_stdout):
                self.assertEqual(cmdvartab_descs.main(["cmdvartab_descs.py", path]), 0)
        data = out.getvalue()
        self.assertNotIn(b"\r", data)
        self.assertEqual(data.count(b"\n"), 2)


if __name__ == "__main__":
    unittest.main()
