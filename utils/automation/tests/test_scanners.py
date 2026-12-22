# SPDX-FileCopyrightText: 2026 Siemens AG
# SPDX-License-Identifier: GPL-2.0-only

import unittest
from types import SimpleNamespace

from FoScanner.Packages import Packages
from FoScanner.Scanners import ScanResultList, Scanners


class ScannerCopyrightTest(unittest.TestCase):

    def make_scanner(self, repo, excluded_paths=None):
        packages = Packages()
        packages.parent_package = {
            'COPYRIGHT_RESULT': [
                ScanResultList(
                    'included.c',
                    '/repo/included.c',
                    [{'content': 'Copyright A'}]
                ),
                ScanResultList(
                    'excluded.c',
                    '/repo/excluded.c',
                    [{'content': 'Copyright B'}]
                )
            ]
        }
        packages.dependencies = {}

        cli_options = SimpleNamespace(
            allowlist={
                'licenses': [],
                'exclude': excluded_paths or []
            },
            repo=repo
        )

        return Scanners(cli_options, packages)

    def test_copyrights_retained_when_repo_is_false(self):
        scanner = self.make_scanner(
            repo=False,
            excluded_paths=['excluded.c']
        )

        results = scanner.get_non_allow_listed_copyrights()

        self.assertEqual(
            [row.file for row in results],
            ['included.c', 'excluded.c']
        )

    def test_excluded_copyrights_filtered_when_repo_is_true(self):
        scanner = self.make_scanner(
            repo=True,
            excluded_paths=['excluded.c']
        )

        results = scanner.get_non_allow_listed_copyrights()

        self.assertEqual(
            [row.file for row in results],
            ['included.c']
        )


if __name__ == '__main__':
    unittest.main()
