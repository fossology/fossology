<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Test;

/**
 * Covers renameOrMergeLicense() from install/db/dbmigrate_legacy-license-names.php:
 * collision drop on custom_phrase_license_map, backfill of empty columns from
 * the dropped row, the kept removing flag, non-collision move, rerun, and
 * rename.
 */
class LegacyLicenseNamesMigrationTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb */
  private $testDb;

  /** @var \Fossology\Lib\Db\DbManager */
  private $dbManager;

  protected function setUp(): void
  {
    require_once dirname(__DIR__, 5) . '/install/db/dbmigrate_legacy-license-names.php';
    $this->testDb = new TestPgDb('legacylic' . time());
    $this->testDb->createPlainTables(array(
      'license_ref',
      'custom_phrase',
      'custom_phrase_license_map',
    ));
    $this->testDb->createSequences(array(
      'license_ref_rf_pk_seq',
      'custom_phrase_cp_pk_seq',
    ));
    $this->testDb->createConstraints(array(
      'rf_pkpk',
      'custom_phrase_pkey',
      'custom_phrase_license_map_cp_fk_fkey',
      'custom_phrase_license_map_pk',
    ));
    $this->dbManager = $this->testDb->getDbManager();
  }

  protected function tearDown(): void
  {
    if ($this->testDb instanceof TestPgDb) {
      $this->testDb->fullDestruct();
    }
    $this->testDb = null;
    $this->dbManager = null;
  }

  private function insertLicense($rfPk, $shortname)
  {
    $this->dbManager->insertTableRow('license_ref', array(
      'rf_pk' => $rfPk,
      'rf_shortname' => $shortname,
      'rf_text' => 'text of ' . $shortname,
      'rf_detector_type' => 1,
    ));
  }

  private function insertPhrase($cpPk, $text)
  {
    $this->dbManager->insertTableRow('custom_phrase', array(
      'cp_pk' => $cpPk,
      'text' => $text,
      'text_md5' => md5($text),
    ));
  }

  private function insertMap($cpPk, $rfPk, $comment, $reportinfo = null,
    $acknowledgement = null)
  {
    $this->dbManager->insertTableRow('custom_phrase_license_map', array(
      'cp_fk' => $cpPk,
      'rf_fk' => $rfPk,
      'comment' => $comment,
      'reportinfo' => $reportinfo,
      'acknowledgement' => $acknowledgement,
    ));
  }

  public function testMergeFillsEmptyColumnsFromCollidingRow()
  {
    $this->insertLicense(30, 'NewLic');
    $this->insertLicense(40, 'OldLic');
    $this->insertPhrase(7, 'phrase C');
    /* New row: empty comment, NULL reportinfo, own acknowledgement. */
    $this->insertMap(7, 30, '', null, 'new ack');
    $this->insertMap(7, 40, 'old comment', 'old info', 'old ack');

    renameOrMergeLicense($this->dbManager, 'OldLic', 'NewLic');

    $rows = $this->dbManager->getRows(
      "SELECT rf_fk, comment, reportinfo, acknowledgement
         FROM custom_phrase_license_map WHERE cp_fk=7");
    $this->assertCount(1, $rows);
    $this->assertEquals(30, $rows[0]['rf_fk']);
    $this->assertEquals('old comment', $rows[0]['comment']);
    $this->assertEquals('old info', $rows[0]['reportinfo']);
    $this->assertEquals('new ack', $rows[0]['acknowledgement']);
  }

  public function testMergeDropsCollidingRowAndKeepsNew()
  {
    $this->insertLicense(198, 'GFDL-1.3-only');
    $this->insertLicense(933, 'GFDL-1.3');
    $this->insertPhrase(2, 'phrase A');
    $this->insertPhrase(3, 'phrase B');
    /* Collision: phrase A already maps to both licenses. */
    $this->insertMap(2, 198, 'from GFDL-1.3-only');
    $this->insertMap(2, 933, 'from GFDL-1.3');
    /* Non-collision: phrase B maps only to the old license. */
    $this->insertMap(3, 933, 'B only old');

    renameOrMergeLicense($this->dbManager, 'GFDL-1.3', 'GFDL-1.3-only');

    $rows = $this->dbManager->getRows(
      "SELECT cp_fk, rf_fk, comment FROM custom_phrase_license_map
        WHERE cp_fk IN (2, 3) ORDER BY cp_fk, rf_fk");
    $this->assertCount(2, $rows);
    $this->assertEquals(2, $rows[0]['cp_fk']);
    $this->assertEquals(198, $rows[0]['rf_fk']);
    $this->assertEquals('from GFDL-1.3-only', $rows[0]['comment']);
    $this->assertEquals(3, $rows[1]['cp_fk']);
    $this->assertEquals(198, $rows[1]['rf_fk']);
    $this->assertEquals('B only old', $rows[1]['comment']);

    $old = $this->dbManager->getSingleRow(
      "SELECT count(*) AS cnt FROM license_ref WHERE rf_shortname=$1",
      array('GFDL-1.3'), __METHOD__ . '.old');
    $this->assertEquals(0, $old['cnt']);
    $new = $this->dbManager->getSingleRow(
      "SELECT count(*) AS cnt FROM license_ref WHERE rf_shortname=$1",
      array('GFDL-1.3-only'), __METHOD__ . '.new');
    $this->assertEquals(1, $new['cnt']);
  }

  public function testMergeMovesNonCollidingRowOnly()
  {
    $this->insertLicense(10, 'OldLic');
    $this->insertLicense(20, 'NewLic');
    $this->insertPhrase(5, 'only old');
    $this->insertMap(5, 10, 'kept comment');

    renameOrMergeLicense($this->dbManager, 'OldLic', 'NewLic');

    $rows = $this->dbManager->getRows(
      "SELECT rf_fk, comment FROM custom_phrase_license_map WHERE cp_fk=5");
    $this->assertCount(1, $rows);
    $this->assertEquals(20, $rows[0]['rf_fk']);
    $this->assertEquals('kept comment', $rows[0]['comment']);
  }

  public function testMergeKeepsCurrentRemovingFlag()
  {
    $this->insertLicense(30, 'NewLic');
    $this->insertLicense(40, 'OldLic');
    $this->insertPhrase(8, 'phrase D');
    $this->insertPhrase(9, 'phrase E');
    /* Phrase D: current row adds, deprecated row removes. */
    $this->insertMap(8, 30, 'new');
    $this->insertMap(8, 40, 'old');
    $this->dbManager->getSingleRow(
      "UPDATE custom_phrase_license_map SET removing=true
        WHERE cp_fk=8 AND rf_fk=40", array(), __METHOD__ . '.setD');
    /* Phrase E: current row removes, deprecated row adds. */
    $this->insertMap(9, 30, 'new');
    $this->insertMap(9, 40, 'old');
    $this->dbManager->getSingleRow(
      "UPDATE custom_phrase_license_map SET removing=true
        WHERE cp_fk=9 AND rf_fk=30", array(), __METHOD__ . '.setE');

    renameOrMergeLicense($this->dbManager, 'OldLic', 'NewLic');

    $rows = $this->dbManager->getRows(
      "SELECT cp_fk, rf_fk, removing FROM custom_phrase_license_map
        ORDER BY cp_fk", array(), __METHOD__ . '.rows');
    $this->assertCount(2, $rows);
    $this->assertEquals(8, $rows[0]['cp_fk']);
    $this->assertEquals(30, $rows[0]['rf_fk']);
    $this->assertFalse($this->dbManager->booleanFromDb($rows[0]['removing']));
    $this->assertEquals(9, $rows[1]['cp_fk']);
    $this->assertEquals(30, $rows[1]['rf_fk']);
    $this->assertTrue($this->dbManager->booleanFromDb($rows[1]['removing']));
  }

  public function testRerunIsNoOp()
  {
    $this->insertLicense(198, 'GFDL-1.3-only');
    $this->insertLicense(933, 'GFDL-1.3');
    $this->insertPhrase(2, 'phrase A');
    $this->insertMap(2, 198, 'from GFDL-1.3-only');
    $this->insertMap(2, 933, 'from GFDL-1.3');

    renameOrMergeLicense($this->dbManager, 'GFDL-1.3', 'GFDL-1.3-only');
    $before = $this->dbManager->getRows(
      "SELECT cp_fk, rf_fk, comment FROM custom_phrase_license_map
        ORDER BY cp_fk, rf_fk", array(), __METHOD__ . '.before');
    renameOrMergeLicense($this->dbManager, 'GFDL-1.3', 'GFDL-1.3-only');
    $after = $this->dbManager->getRows(
      "SELECT cp_fk, rf_fk, comment FROM custom_phrase_license_map
        ORDER BY cp_fk, rf_fk", array(), __METHOD__ . '.after');

    $this->assertEquals($before, $after);
    $this->assertCount(1, $after);
    $this->assertEquals(198, $after[0]['rf_fk']);
  }

  public function testRenameWhenTargetMissing()
  {
    $this->insertLicense(11, 'OldOnly');

    renameOrMergeLicense($this->dbManager, 'OldOnly', 'NewOnly');

    $row = $this->dbManager->getSingleRow(
      "SELECT rf_shortname FROM license_ref WHERE rf_pk=$1", array(11),
      __METHOD__ . '.row');
    $this->assertEquals('NewOnly', $row['rf_shortname']);
    $gone = $this->dbManager->getSingleRow(
      "SELECT count(*) AS cnt FROM license_ref WHERE rf_shortname=$1",
      array('OldOnly'), __METHOD__ . '.gone');
    $this->assertEquals(0, $gone['cnt']);
  }
}
