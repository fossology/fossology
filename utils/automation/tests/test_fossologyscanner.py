# SPDX-FileCopyrightText: 2026 Aishwarya Vardhan Singh <thakuraishwaryavardhansingh08@gmail.com>
# SPDX-License-Identifier: GPL-2.0-only

import os
import tempfile
import types
import unittest

from FoScanner.Scanners import ScanResultList
import fossologyscanner


class FakeFormatResult:
  def find_word_line_numbers(self, file_path, words, key):
    return {word[key]: {'1'} for word in words if word.get(key)}


class FakeScanner:
  def __init__(self, keyword_results):
    self.keyword_results = keyword_results
    self.requested_whole = None

  def set_keyword_list(self, whole=False):
    self.requested_whole = whole

  def get_keyword_results(self):
    return self.keyword_results


class KeywordScanTest(unittest.TestCase):
  def run_keyword_scan(self, keyword_results):
    cli_options = types.SimpleNamespace(
      nomos=False, ojo=False, copyright=False, keyword=True)
    scanner = FakeScanner(keyword_results)
    with tempfile.TemporaryDirectory() as result_dir:
      return_val = fossologyscanner.perform_scans(
        cli_options, FakeFormatResult(), result_dir, 0, scanner
      )
      with open(os.path.join(result_dir, 'keywords.txt'),
                encoding='utf-8') as report:
        report_content = report.read()
    return return_val, scanner.requested_whole, report_content

  def test_prints_keyword_findings_per_file(self):
    findings = ScanResultList('src/main.c', '/tmp/src/main.c', [{
      'type': 'statement', 'content': 'secret keyword',
      'start': 0, 'end': 14
    }])
    empty = ScanResultList('src/other.c', '/tmp/src/other.c', [])
    return_val, requested_whole, report = self.run_keyword_scan(
      [findings, empty])
    self.assertTrue(requested_whole)
    self.assertEqual(return_val, 8)
    self.assertEqual(
      report,
      'Following keywords found:\n'
      'File: src/main.c\n'
      'Keyword:\n'
      '\tsecret keyword at line 1\n'
    )

  def test_accepts_scan_without_keyword_findings(self):
    return_val, requested_whole, report = self.run_keyword_scan([])
    self.assertTrue(requested_whole)
    self.assertEqual(return_val, 0)
    self.assertEqual(report, 'No keyword violation found\n')


if __name__ == '__main__':
  unittest.main()
