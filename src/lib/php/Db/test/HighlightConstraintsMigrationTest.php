<?php
/*
 SPDX-FileCopyrightText: © 2026 Shaheem Azmal M MD

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Db;

use Fossology\Lib\Test\TestPgDb;

require_once dirname(__DIR__, 5) . '/install/db/dbmigrate_highlight-constraints.php';

/**
 * @class HighlightConstraintsMigrationTest
 * @brief Orphan cleanup before the highlight foreign keys, and their cascades.
 */
class HighlightConstraintsMigrationTest extends \PHPUnit\Framework\TestCase
{
  const NEW_CONSTRAINTS = ['highlight_fl_fk_fkey', 'highlight_bulk_clearing_event_fk_fkey',
    'highlight_bulk_lrb_fk_fkey', 'highlight_kotoba_clearing_event_fk_fkey'];

  /** @var TestPgDb */
  private $testDb;
  /** @var DbManager */
  private $dbManager;
  /** @var mixed */
  private $savedDbName;

  protected function setUp() : void
  {
    $this->testDb = new TestPgDb("highlightmigration");
    $this->dbManager = $this->testDb->getDbManager();
    $this->testDb->createPlainTables(['pfile', 'license_file', 'highlight', 'clearing_event',
      'license_ref_bulk', 'highlight_bulk', 'highlight_kotoba']);
    $this->testDb->createConstraints(['pfile_pkey', 'license_file_pkey', 'clearing_event_pkey',
      'license_ref_bulk_pkey']);
    $this->testDb->createConstraints(['license_file_pfile_fk_fkey']);
    $this->savedDbName = $GLOBALS['SysConf']['DBCONF']['dbname'] ?? null;
    $GLOBALS['SysConf']['DBCONF']['dbname'] =
      $this->dbManager->getSingleRow("SELECT current_database() AS db")['db'];

    $this->dbManager->queryOnce("
      INSERT INTO pfile (pfile_pk, pfile_sha1, pfile_md5, pfile_size) VALUES (1, 'a', 'a', 1);
      INSERT INTO license_file (fl_pk, agent_fk, pfile_fk) VALUES (1, 1, 1);
      INSERT INTO license_ref_bulk (lrb_pk, user_fk, rf_text, uploadtree_fk) VALUES (1, 1, 'x', 1);
      INSERT INTO clearing_event (clearing_event_pk, uploadtree_fk, rf_fk, user_fk, group_fk, type_fk)
        VALUES (1, 1, 1, 1, 1, 1)");
  }

  protected function tearDown() : void
  {
    $GLOBALS['SysConf']['DBCONF']['dbname'] = $this->savedDbName;
    $this->testDb = null;
    $this->dbManager = null;
  }

  private function column($sql)
  {
    return array_column($this->dbManager->getRows($sql, [], __METHOD__ . md5($sql)), 'v');
  }

  private function rowCount($table)
  {
    return $this->dbManager->getSingleRow("SELECT count(*) AS n FROM $table", [],
      __METHOD__ . $table)['n'];
  }

  private function migrate()
  {
    ob_start();
    Migrate_Highlight_Constraints($this->dbManager, false);
    return ob_get_clean();
  }

  public function testRemovesOnlyOrphansThenConstraintsApply()
  {
    $this->dbManager->queryOnce("
      INSERT INTO highlight (fl_fk, type, start, len) VALUES (1,'L',0,1), (99,'L',0,1), (NULL,'L',0,1);
      INSERT INTO highlight_bulk (clearing_event_fk, lrb_fk, start, len)
        VALUES (1,1,0,1), (99,1,0,1), (1,99,0,1), (NULL,NULL,0,1);
      INSERT INTO highlight_kotoba (clearing_event_fk, start, len) VALUES (1,0,1), (99,0,1), (NULL,0,1)");

    $this->assertStringContainsString("Removed 4 orphaned highlight rows", $this->migrate());

    $this->assertEquals(['1', null], $this->column(
      "SELECT fl_fk AS v FROM highlight ORDER BY fl_fk"));
    $this->assertEquals(['1/1', '-/-'], $this->column(
      "SELECT coalesce(clearing_event_fk::text, '-') || '/' || coalesce(lrb_fk::text, '-') AS v
       FROM highlight_bulk ORDER BY clearing_event_fk"));
    $this->assertEquals(['1', null], $this->column(
      "SELECT clearing_event_fk AS v FROM highlight_kotoba ORDER BY clearing_event_fk"));

    $this->testDb->createConstraints(self::NEW_CONSTRAINTS);
    $this->assertEquals(4, $this->dbManager->getSingleRow(
      "SELECT count(*) AS n FROM pg_constraint WHERE conname = ANY($1) AND confdeltype = 'c'",
      ['{' . implode(',', self::NEW_CONSTRAINTS) . '}'])['n']);
  }

  public function testParentDeletesCascadeToHighlights()
  {
    $this->testDb->createConstraints(self::NEW_CONSTRAINTS);
    $this->dbManager->queryOnce("
      INSERT INTO highlight (fl_fk, type, start, len) VALUES (1,'L',0,1);
      INSERT INTO highlight_bulk (clearing_event_fk, lrb_fk, start, len) VALUES (1,1,0,1);
      INSERT INTO highlight_kotoba (clearing_event_fk, start, len) VALUES (1,0,1)");

    $this->dbManager->queryOnce("DELETE FROM clearing_event WHERE clearing_event_pk = 1");
    $this->assertEquals(0, $this->rowCount('highlight_bulk'));
    $this->assertEquals(0, $this->rowCount('highlight_kotoba'));

    $this->dbManager->queryOnce("DELETE FROM pfile WHERE pfile_pk = 1");
    $this->assertEquals(0, $this->rowCount('license_file'));
    $this->assertEquals(0, $this->rowCount('highlight'));
  }
}
