<?php
/*
 SPDX-FileCopyrightText: © 2026 Ritik Ahirwar
 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\ReportImport\Test;

use Fossology\ReportImport\ReportImportHelper;
use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/../../agent/ReportImportHelper.php';

class ReportImportHelperTest extends TestCase
{
  /** @dataProvider filenameCases */
  public function testFilenameMatching($filename, $expected)
  {
    $files = [
      'update.c' => ['pfile_pk' => 1],
      'archive/src/README.md' => ['pfile_pk' => 2],
      'README.md' => ['pfile_pk' => 3],
      'archive/src/main.c' => ['pfile_pk' => 4]
    ];

    $this->assertSame($expected, ReportImportHelper::getEntriesForFilename($filename, $files));
  }

  public static function filenameCases()
  {
    return [
      'different initial character' => ['rate.c', []],
      'partial basename' => ['date.c', []],
      'partial directory' => ['rc/README.md', []],
      'unrelated file' => ['other.c', []],
      'exact path takes precedence' => ['README.md', [['pfile_pk' => 3]]],
      'leading slash' => ['/update.c', [['pfile_pk' => 1]]],
      'leading dot slash' => ['./update.c', [['pfile_pk' => 1]]],
      'root file before archive' => ['./README.md', [['pfile_pk' => 3]]],
      'basename in archive' => ['main.c', [['pfile_pk' => 4]]],
      'relative path in archive' => ['./src/README.md', [['pfile_pk' => 2]]],
      'plain path in archive' => ['src/README.md', [['pfile_pk' => 2]]]
    ];
  }
}
