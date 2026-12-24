# SPDX-FileCopyrightText: 2026 Aishwarya Vardhan Singh <thakuraishwaryavardhansingh08@gmail.com>
# SPDX-License-Identifier: GPL-2.0-only

import types
import unittest

from FoScanner.FormatResults import FormatResult


class DiffFormattingTest(unittest.TestCase):
  def setUp(self):
    self.formatter = FormatResult(types.SimpleNamespace())

  def test_single_line_hunk_without_counts_keeps_line_numbers(self):
    diff = '@@ -1 +1 @@\n-old line\n+new line\n'
    self.assertEqual(
      self.formatter.format_diff(diff),
      '@@ -1 +1 @@\n'
      '-1  :old line\n'
      '+  1:new line'
    )

  def test_new_file_hunk_without_counts_numbers_added_lines(self):
    diff = '@@ -0,0 +1 @@\n+first line\n+second line\n'
    self.assertEqual(
      self.formatter.format_diff(diff),
      '@@ -0,0 +1 @@\n'
      '+  1:first line\n'
      '+  2:second line'
    )

  def test_omitted_counts_reset_line_numbers_for_next_hunk(self):
    diff = (
      '@@ -1,2 +1,2 @@\n'
      ' context\n'
      '-old\n'
      '+new\n'
      '@@ -10 +10 @@\n'
      '-old2\n'
      '+new2\n'
    )
    self.assertEqual(
      self.formatter.format_diff(diff),
      '@@ -1,2 +1,2 @@\n'
      ' 1 1:context\n'
      '-2  :old\n'
      '+  2:new\n'
      '@@ -10 +10 @@\n'
      '-10  :old2\n'
      '+  10:new2'
    )


if __name__ == '__main__':
  unittest.main()
