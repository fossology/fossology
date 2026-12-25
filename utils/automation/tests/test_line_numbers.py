# SPDX-FileCopyrightText: © 2026 Sriram Abbaraju
# SPDX-License-Identifier: GPL-2.0-only

import io
import unittest

from FoScanner.Scanners import ScanResult
from fossologyscanner import print_results


class PrintResultsLineNumberTest(unittest.TestCase):

  def test_same_license_in_two_files_keeps_own_line_numbers(self):
    failed_results = [
      ScanResult('a.c', '/tmp/a.c', [{'license': 'MIT'}]),
      ScanResult('b.c', '/tmp/b.c', [{'license': 'MIT'}]),
    ]
    line_numbers = {
      '/tmp/a.c': {'MIT': {'2'}},
      '/tmp/b.c': {'MIT': {'5'}},
    }
    report = io.StringIO()

    print_results('License', failed_results, line_numbers, report)

    self.assertEqual(
      report.getvalue(),
      "File: a.c\nLicense:\n\tMIT at line 2\n"
      "File: b.c\nLicense:\n\tMIT at line 5\n"
    )

  def test_same_file_name_in_two_packages_keeps_own_line_numbers(self):
    failed_results = [
      ScanResult('LICENSE', '/tmp/pkg-a/LICENSE', [{'license': 'MIT'}]),
      ScanResult('LICENSE', '/tmp/pkg-b/LICENSE', [{'license': 'MIT'}]),
    ]
    line_numbers = {
      '/tmp/pkg-a/LICENSE': {'MIT': {'2'}},
      '/tmp/pkg-b/LICENSE': {'MIT': {'5'}},
    }
    report = io.StringIO()

    print_results('License', failed_results, line_numbers, report)

    self.assertEqual(
      report.getvalue(),
      "File: LICENSE\nLicense:\n\tMIT at line 2\n"
      "File: LICENSE\nLicense:\n\tMIT at line 5\n"
    )

  def test_file_without_line_numbers_prints_only_license(self):
    failed_results = [ScanResult('a.c', '/tmp/a.c', [{'license': 'MIT'}])]
    report = io.StringIO()

    print_results('License', failed_results, {}, report)

    self.assertEqual(report.getvalue(), "File: a.c\nLicense:\n\tMIT\n")


if __name__ == '__main__':
  unittest.main()
