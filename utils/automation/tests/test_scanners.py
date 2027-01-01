# SPDX-FileCopyrightText: © 2026 Smit Pathak <smitpathak999@gmail.com>
# SPDX-License-Identifier: GPL-2.0-only

import os
import tempfile
import unittest
from unittest.mock import patch

import fossologyscanner
from FoScanner.CliOptions import CliOptions
from FoScanner.FormatResults import FormatResult
from FoScanner.Packages import Packages
from FoScanner.Scanners import ScanResult, ScanResultList, Scanners


def make_scanner(diff_dir: str, *, keyword: bool = False,
                 copyright_scan: bool = False, nomos: bool = False,
                 repo: bool = True, exclude: list[str] | None = None):
  cli_options = CliOptions()
  cli_options.keyword = keyword
  cli_options.copyright = copyright_scan
  cli_options.nomos = nomos
  cli_options.ojo = False
  cli_options.repo = repo
  cli_options.scan_only_deps = False
  cli_options.scan_dir = False
  cli_options.diff_dir = diff_dir
  cli_options.allowlist = {'licenses': [], 'exclude': exclude or []}

  packages = Packages()
  packages.parent_package = {'name': 'demo', 'description': None,
                             'author': '', 'url': ''}
  packages.dependencies = {}
  packages.unscanned_dependencies = {}

  return cli_options, Scanners(cli_options, packages)


class KeywordScannerTest(unittest.TestCase):
  def test_keyword_scan_keeps_keyword_findings_whole_and_set(self):
    with tempfile.TemporaryDirectory() as directory:
      hit_path = os.path.join(directory, 'sample.c')
      clean_path = os.path.join(directory, 'clean.c')
      raw_output = [
        {
          'file': hit_path,
          'results': [
            {'start': 23, 'end': 31, 'type': 'keyword', 'content': 'patented'},
            {'start': 40, 'end': 43, 'type': 'keyword', 'content': '   '},
          ],
        },
        {'file': clean_path, 'results': []},
      ]

      _, scanner = make_scanner(directory, keyword=True)
      with patch.object(scanner, '_execute_scanner_command',
                        return_value=raw_output):
        scanner.set_keyword_list(whole=True)
        whole_results = scanner.get_keyword_results()
        self.assertEqual(len(whole_results), 1)
        self.assertIsInstance(whole_results[0], ScanResultList)
        self.assertEqual(whole_results[0].file, 'sample.c')
        self.assertEqual(
          whole_results[0].result,
          [{'start': 23, 'end': 31, 'type': 'keyword', 'content': 'patented'}],
        )

        scanner.set_keyword_list(whole=False)
        set_results = scanner.get_keyword_results()
        self.assertEqual(len(set_results), 1)
        self.assertIsInstance(set_results[0], ScanResult)
        self.assertEqual(set_results[0].file, 'sample.c')
        self.assertEqual(set_results[0].result, {'patented'})

  def test_keyword_scan_respects_excluded_paths_in_repo_mode(self):
    with tempfile.TemporaryDirectory() as directory:
      kept_path = os.path.join(directory, 'src', 'app.c')
      ignored_path = os.path.join(directory, 'tests', 'fixture.c')
      raw_output = [
        {
          'file': kept_path,
          'results': [
            {'start': 0, 'end': 6, 'type': 'keyword', 'content': 'patent'},
          ],
        },
        {
          'file': ignored_path,
          'results': [
            {'start': 0, 'end': 6, 'type': 'keyword', 'content': 'patent'},
          ],
        },
      ]

      _, scanner = make_scanner(directory, keyword=True, repo=True,
                                exclude=[os.path.join('tests', '*')])
      with patch.object(scanner, '_execute_scanner_command',
                        return_value=raw_output):
        scanner.set_keyword_list(whole=True)
      results = scanner.get_keyword_results()
      self.assertEqual([r.file for r in results],
                       [os.path.join('src', 'app.c')])

  def test_copyright_scan_still_filters_to_statements_only(self):
    with tempfile.TemporaryDirectory() as directory:
      stmt_path = os.path.join(directory, 'a.c')
      email_only_path = os.path.join(directory, 'b.c')
      raw_output = [
        {
          'file': stmt_path,
          'results': [
            {'start': 0, 'end': 24, 'type': 'statement',
             'content': 'Copyright 2026 Example'},
            {'start': 25, 'end': 41, 'type': 'email',
             'content': 'dev@example.com'},
          ],
        },
        {
          'file': email_only_path,
          'results': [
            {'start': 0, 'end': 16, 'type': 'url',
             'content': 'https://example.com'},
          ],
        },
      ]

      _, scanner = make_scanner(directory, copyright_scan=True)
      with patch.object(scanner, '_execute_scanner_command',
                        return_value=raw_output):
        scanner.set_copyright_list(all_results=True, whole=True)
        whole_results = scanner.get_copyright_results()
        self.assertEqual(len(whole_results), 1)
        self.assertEqual(whole_results[0].file, 'a.c')
        self.assertEqual(
          [item['content'] for item in whole_results[0].result],
          ['Copyright 2026 Example'],
        )

        scanner.set_copyright_list(all_results=True, whole=False)
        set_results = scanner.get_copyright_results()
        self.assertEqual(len(set_results), 1)
        self.assertEqual(set_results[0].result, {'Copyright 2026 Example'})

  def test_license_scan_keeps_empty_entries_for_dashboard(self):
    with tempfile.TemporaryDirectory() as directory:
      no_lic_path = os.path.join(directory, 'empty.c')
      raw_output = {
        'results': [
          {
            'file': no_lic_path,
            'licenses': [{'license': 'No_license_found', 'start': 0, 'end': 0}],
          },
        ]
      }

      _, scanner = make_scanner(directory, nomos=True)
      with patch.object(scanner, '_execute_scanner_command',
                        return_value=raw_output):
        scanner.set_scanner_results(whole=True)
      license_results = scanner.get_license_results()
      self.assertEqual(len(license_results), 1)
      self.assertEqual(license_results[0].file, 'empty.c')
      self.assertEqual(license_results[0].result, [])

  def test_perform_scans_reports_keyword_findings_and_sets_exit_bit(self):
    with tempfile.TemporaryDirectory() as directory:
      hit_path = os.path.join(directory, 'sample.c')
      clean_path = os.path.join(directory, 'clean.c')
      with open(hit_path, 'w', encoding='utf-8') as stream:
        stream.write('int x;\n/* This code is patented */\n')
      with open(clean_path, 'w', encoding='utf-8') as stream:
        stream.write('int y;\n')

      result_dir = os.path.join(directory, 'results')
      os.makedirs(result_dir, exist_ok=True)
      cli_options, scanner = make_scanner(directory, keyword=True, repo=True)
      format_results = FormatResult(cli_options)

      raw_output = [
        {
          'file': hit_path,
          'results': [
            {'start': 23, 'end': 31, 'type': 'keyword', 'content': 'patented'},
          ],
        },
        {'file': clean_path, 'results': []},
      ]

      with patch.object(scanner, '_execute_scanner_command',
                        return_value=raw_output):
        return_val = fossologyscanner.perform_scans(
          cli_options, format_results, result_dir, 0, scanner
        )

      self.assertEqual(return_val, 8)
      with open(os.path.join(result_dir, 'keywords.txt'),
                encoding='utf-8') as stream:
        report = stream.read()
      self.assertIn('Following keywords found:', report)
      self.assertIn('File: sample.c', report)
      self.assertIn('Keyword:', report)
      self.assertIn('\tpatented at line 2', report)
      self.assertNotIn('clean.c', report)

  def test_perform_scans_keyword_clean_repo_passes(self):
    with tempfile.TemporaryDirectory() as directory:
      clean_path = os.path.join(directory, 'clean.c')
      with open(clean_path, 'w', encoding='utf-8') as stream:
        stream.write('int y;\n')

      result_dir = os.path.join(directory, 'results')
      os.makedirs(result_dir, exist_ok=True)
      cli_options, scanner = make_scanner(directory, keyword=True, repo=True)
      format_results = FormatResult(cli_options)

      raw_output = [{'file': clean_path, 'results': []}]
      with patch.object(scanner, '_execute_scanner_command',
                        return_value=raw_output):
        return_val = fossologyscanner.perform_scans(
          cli_options, format_results, result_dir, 0, scanner
        )

      self.assertEqual(return_val, 0)
      with open(os.path.join(result_dir, 'keywords.txt'),
                encoding='utf-8') as stream:
        report = stream.read()
      self.assertEqual(report, 'No keyword violation found\n')


if __name__ == '__main__':
  unittest.main()
