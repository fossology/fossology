<?php
/*
 SPDX-FileCopyrightText: © 2026 Neeraj Mahajan

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Application;

use Fossology\Lib\BusinessRules\ObligationMap;
use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\TestPgDb;

/**
 * @class ObligationCsvImportTest
 * @brief Test for ObligationCsvImport
 */
class ObligationCsvImportTest extends \PHPUnit\Framework\TestCase
{
  const EXTERNAL_ID = '6b1f6f0e-3c57-4a0e-9a53-1f1a5f0c2d11';

  /** @var TestPgDb $testDb */
  private $testDb;
  /** @var DbManager $dbManager */
  private $dbManager;
  /** @var ObligationMap $obligationMap */
  private $obligationMap;
  /** @var ObligationCsvImport $obligationCsvImport */
  private $obligationCsvImport;

  /**
   * @brief Create the obligation tables, two licenses and a candidate license
   * @see PHPUnit::Framework::TestCase::setUp()
   */
  protected function setUp() : void
  {
    $this->testDb = new TestPgDb();
    $this->testDb->createPlainTables(array('license_ref', 'obligation_ref',
      'obligation_map', 'obligation_candidate_map'));
    $this->testDb->createInheritedTables(array('license_candidate'));
    $this->dbManager = $this->testDb->getDbManager();
    foreach (array('obligation_ref' => 'ob_pk', 'obligation_map' => 'om_pk',
      'obligation_candidate_map' => 'om_pk') as $table => $key) {
      $sequence = $table . '_' . $key . '_seq';
      $this->testDb->createSequences(array($sequence));
      $this->dbManager->queryOnce("ALTER TABLE $table ALTER COLUMN $key " .
        "SET DEFAULT nextval('$sequence'::regclass)");
    }

    $this->dbManager->insertTableRow('license_ref',
      array('rf_pk' => 1, 'rf_shortname' => 'MIT'));
    $this->dbManager->insertTableRow('license_ref',
      array('rf_pk' => 2, 'rf_shortname' => 'GPL-2.0-only'));
    $this->dbManager->insertTableRow('license_candidate',
      array('rf_pk' => 3, 'rf_shortname' => 'My-Candidate', 'group_fk' => 4));

    $this->obligationMap = new ObligationMap($this->dbManager);
    $this->obligationCsvImport = new ObligationCsvImport($this->dbManager,
      $this->obligationMap);
  }

  /**
   * @see PHPUnit::Framework::TestCase::tearDown()
   */
  protected function tearDown() : void
  {
    $this->testDb = null;
    $this->dbManager = null;
  }

  /**
   * @brief Obligations exported as JSON can be imported again
   * @test
   * -# Create an obligation with a license and a candidate license.
   * -# Export all obligations with ObligationCsvExport::createCsv() as JSON.
   * -# Delete the obligation and import the JSON.
   * -# Check that exporting again gives the same JSON.
   */
  public function testImportOfExportedJson()
  {
    $this->obligationCsvImport->importJsonData(array($this->getObligation()), '');
    $obligationCsvExport = new ObligationCsvExport($this->dbManager);
    $exported = $obligationCsvExport->createCsv(0, true);
    $this->assertCount(1, json_decode($exported, true));

    $this->obligationMap->deleteObligation($this->getOnlyObligation()['ob_pk']);
    $this->assertEmpty($this->obligationMap->getObligations());

    $msg = $this->obligationCsvImport->importJsonData(
      json_decode($exported, true), '');

    $this->assertStringNotContainsString('Error', $msg);
    $this->assertEquals($exported, $obligationCsvExport->createCsv(0, true));
    $obligation = $this->getOnlyObligation();
    $this->assertEquals('GPL-2.0-only;MIT',
      $this->obligationMap->getLicenseList($obligation['ob_pk']));
    $this->assertEquals('My-Candidate',
      $this->obligationMap->getLicenseList($obligation['ob_pk'], true));
  }

  /**
   * @brief Importing a known obligation updates it instead of adding a copy
   * @test
   */
  public function testImportJsonUpdatesExistingObligation()
  {
    $row = $this->getObligation();
    $this->obligationCsvImport->importJsonData(array($row), '');
    $row['classification'] = 'red';
    $row['Associated Licenses'] = 'MIT';
    $this->obligationCsvImport->importJsonData(array($row), '');

    $obligation = $this->getOnlyObligation();
    $this->assertEquals('red', $obligation['ob_classification']);
    $this->assertEquals('MIT',
      $this->obligationMap->getLicenseList($obligation['ob_pk']));
  }

  /**
   * @brief Optional fields may be missing from the JSON
   * @test
   */
  public function testImportJsonWithOnlyRequiredFields()
  {
    $this->obligationCsvImport->importJsonData(
      array(array('topic' => 'Notice', 'text' => 'Keep the notice')), '');

    $obligation = $this->getOnlyObligation();
    $this->assertEquals('Notice', $obligation['ob_topic']);
    $this->assertEquals('Obligation', $obligation['ob_type']);
  }

  /**
   * @brief Obligations without topic or text are reported and not imported
   * @test
   */
  public function testImportJsonWithoutText()
  {
    $msg = $this->obligationCsvImport->importJsonData(
      array(array('topic' => 'Notice')), '');

    $this->assertStringContainsString('topic and text cannot be empty', $msg);
    $this->assertEmpty($this->obligationMap->getObligations());
  }

  /**
   * @brief Obligations with an external id still use the LicenseDB import
   * @test
   */
  public function testImportJsonFromLicenseDb()
  {
    $this->obligationCsvImport->importJsonData(array(array(
      'id' => self::EXTERNAL_ID, 'type' => 'Obligation', 'topic' => 'Notice',
      'text' => 'Keep the notice', 'classification' => 'green',
      'comment' => '', 'active' => true, 'license_ids' => array())), '');

    $this->assertEquals(self::EXTERNAL_ID,
      $this->getOnlyObligation()['ob_external_id']);
  }

  /**
   * @return array Obligation with the keys used by the JSON export
   */
  private function getObligation()
  {
    return array(
      'type' => 'Obligation',
      'Obligation or Risk topic' => 'Source code offer',
      'Full Text' => "Provide the \"source code\";\non request",
      'classification' => 'yellow',
      'Apply on modified source code' => 'Yes',
      'comment' => 'Some comment',
      'Associated Licenses' => 'GPL-2.0-only;MIT',
      'Associated candidate Licenses' => 'My-Candidate'
    );
  }

  /**
   * @brief Check that there is exactly one obligation and return it
   * @return array Row of obligation_ref
   */
  private function getOnlyObligation()
  {
    $obligations = $this->obligationMap->getObligations();
    $this->assertCount(1, $obligations);
    return $obligations[0];
  }
}
