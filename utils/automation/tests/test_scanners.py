# SPDX-FileCopyrightText: 2026 Aishwarya Vardhan Singh <thakuraishwaryavardhansingh08@gmail.com>
# SPDX-License-Identifier: GPL-2.0-only

import os
import unittest
from unittest.mock import patch

from FoScanner.CliOptions import CliOptions
from FoScanner.Packages import Packages
from FoScanner.Scanners import Scanners


COPYRIGHT = 'Copyright (c) 2024 Example Corp'


def make_scanner(repo, exclude):
  options = CliOptions()
  options.repo = repo
  options.diff_dir = os.path.join(os.sep, 'tmp', 'change')
  options.allowlist = {'licenses': [], 'exclude': exclude}
  packages = Packages()
  packages.parent_package = {}
  packages.dependencies = {}
  packages.unscanned_dependencies = {}
  return Scanners(options, packages)


def copyright_output(*files):
  directory = os.path.join(os.sep, 'tmp', 'change')
  return {
    'results': [
      {
        'file': os.path.join(directory, file_name),
        'results': [{'type': 'statement', 'content': COPYRIGHT}],
      }
      for file_name in files
    ]
  }


class CopyrightAllowlistTest(unittest.TestCase):
  def scan_copyrights(self, repo, exclude, *files):
    scanner = make_scanner(repo, exclude)
    with patch.object(
        Scanners, '_execute_scanner_command',
        return_value=copyright_output(*files)):
      scanner.set_copyright_list(all_results=True, whole=True)
    return scanner.get_non_allow_listed_copyrights()

  def test_changes_only_scan_reports_copyright_findings(self):
    results = self.scan_copyrights(False, [], 'main.c')
    self.assertEqual([result.file for result in results], ['main.c'])
    self.assertEqual(
      [finding['content'] for finding in results[0].result], [COPYRIGHT])

  def test_changes_only_scan_ignores_exclude_patterns(self):
    results = self.scan_copyrights(False, ['vendor/*'], 'vendor/lib.c')
    self.assertEqual([result.file for result in results], ['vendor/lib.c'])

  def test_repo_scan_filters_excluded_copyright_paths(self):
    results = self.scan_copyrights(
      True, ['vendor/*'], 'main.c', 'vendor/lib.c')
    self.assertEqual([result.file for result in results], ['main.c'])

  def test_repo_scan_reports_copyrights_without_exclude_patterns(self):
    results = self.scan_copyrights(True, [], 'main.c')
    self.assertEqual([result.file for result in results], ['main.c'])


if __name__ == '__main__':
  unittest.main()
