<?php
/*
 SPDX-FileCopyrightText: © 2026 Denish Shiroya <denishshiroya22@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
namespace Fossology\Lib\Dao;

use Fossology\Lib\Test\TestPgDb;
use Mockery as M;
use PHPUnit\Framework\TestCase;
use Monolog\Logger;

class CopyrightReportEntriesTest extends TestCase
{
  private $testDb;
  private $db;

  protected function setUp(): void
  {
    $this->testDb = new TestPgDb('copyrightreporttest');
    $this->db = $this->testDb->getDbManager();
    $this->db->queryOnce('CREATE TABLE uploadtree_a (uploadtree_pk bigint, upload_fk bigint,
      pfile_fk bigint, lft integer, rgt integer)');
    $this->db->queryOnce('INSERT INTO uploadtree_a VALUES (101, 7, 9, 1, 2), (102, 8, 9, 1, 2)');
  }

  protected function tearDown(): void
  {
    M::close();
    if ($this->testDb !== null) {
      $this->testDb->fullDestruct();
    }
  }

  /** @dataProvider copyrightTables */
  public function testReportFindingsRespectEditsDeactivationsAndLatestAgent($table, $type)
  {
    // Match the two agents' real key names; ScanCode has no copyright_pk column.
    $key = $table . '_pk';
    $this->db->queryOnce("CREATE TABLE $table ($key bigint, pfile_fk bigint,
      agent_fk bigint, content text, hash text, type text)");
    $this->db->queryOnce("CREATE TABLE {$table}_event ({$table}_fk bigint,
      upload_fk bigint, uploadtree_fk bigint, content text, hash text, is_enabled boolean)");
    $this->db->queryOnce("INSERT INTO $table VALUES
      (1, 9, 22, 'Original', 'original', '$type'),
      (2, 9, 11, 'Old revision', 'old', '$type'),
      (3, 9, 22, 'Disabled', 'disabled', '$type'),
      (4, 9, 22, 'Other finding type', 'other', 'email')");
    $this->db->queryOnce("INSERT INTO {$table}_event VALUES
      (1, 7, 101, 'Edited', 'edited', true),
      (3, 7, 101, NULL, NULL, false)");
    $dao = new CopyrightDao($this->db, M::mock(UploadDao::class));
    $rows = $dao->getScannerEntries($table, 'uploadtree_a', 7, $type, 'agent_fk IN (22)');
    $this->assertCount(1, $rows);
    $this->assertSame('Edited', $rows[0]['content']);
    $this->assertSame('edited', $rows[0]['hash']);
    $this->assertSame('101', $rows[0]['uploadtree_pk']);
  }

  public static function copyrightTables(): array
  {
    return [
      'built-in scanner' => ['copyright', 'statement'],
      'ScanCode scanner' => ['scancode_copyright', 'scancode_statement']
    ];
  }

  public function testSourceSettingPersistsAndIsCopiedWithReportConfiguration()
  {
    $this->testDb->createPlainTables(['report_info']);
    $this->db->queryOnce('INSERT INTO report_info (upload_fk) VALUES (7)');
    $dao = new UploadDao($this->db, M::mock(Logger::class), M::mock(UploadPermissionDao::class));
    $this->assertSame('fossology', $dao->getReportCopyrightSource(7));
    $this->assertTrue($dao->updateReportInfo(7, 'ri_copyright_source', 'scancode'));
    $this->assertSame('scancode', $dao->getReportCopyrightSource(7));
    $this->assertTrue($dao->insertReportConfReuse(8, 7));
    $this->assertSame('scancode', $dao->getReportCopyrightSource(8));
  }
}
