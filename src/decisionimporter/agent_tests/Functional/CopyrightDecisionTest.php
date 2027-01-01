<?php
/*
 SPDX-FileCopyrightText: © 2026 Ritik Ahirwar

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\DecisionImporter\Test;

use Fossology\DecisionImporter\DecisionImporterAgent;
use Fossology\DecisionImporter\DecisionImporterDataCreator;
use Fossology\DecisionImporter\DecisionImporterIdFetcher;
use Fossology\DecisionImporter\FoDecisionData;
use Fossology\Lib\Data\DecisionTypes;
use Fossology\Lib\Test\TestPgDb;
use PHPUnit\Framework\Attributes\DataProvider;
use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/../../agent/DecisionImporterAgent.php';

class CopyrightDecisionTest extends TestCase
{
  private TestPgDb $testDb;

  protected function tearDown(): void
  {
    $this->testDb->fullDestruct();
  }

  public static function decisionCases(): array
  {
    return [
      'copyright' => ['copyright', false],
      'ECC' => ['ecc', false],
      'IPRA' => ['ipra', false],
      'older dump without is_enabled' => ['copyright', true]
    ];
  }

  #[DataProvider('decisionCases')]
  public function testDecisionRoundTrip(string $name, bool $legacy): void
  {
    global $container;
    $this->testDb = new TestPgDb();
    $db = $this->testDb->getDbManager();
    $table = $name . '_decision';
    $this->testDb->createPlainTables([$table, 'agent', 'uploadtree', 'pfile']);
    $this->testDb->createSequences([$table . '_pk_seq']);
    $this->testDb->alterTables([$table]);
    $db->queryOnce("INSERT INTO agent (agent_pk, agent_name, agent_rev, agent_enabled)
        VALUES (1, '$name', '1', true);
      CREATE TABLE {$name}_ars (agent_fk int, upload_fk int, ars_success bool);
      INSERT INTO {$name}_ars VALUES (1, 2, true);
      INSERT INTO uploadtree (uploadtree_pk, upload_fk, pfile_fk) VALUES (1, 1, 7);
      INSERT INTO pfile (pfile_pk, pfile_sha1, pfile_md5, pfile_size)
        VALUES (70, repeat('A', 40), repeat('B', 32), 1)");

    $copyrightDao = $container->get('dao.copyright');
    $copyrightDao->saveDecision($table, 7, 1, DecisionTypes::IDENTIFIED, '', 'Kept', '');
    $removed = $copyrightDao->saveDecision($table, 7, 1, DecisionTypes::IDENTIFIED, '', 'Removed', '');
    $copyrightDao->removeDecision($table, 7, $removed);

    $dump = array_fill_keys([
      'uploadtree', 'clearing_decision', 'clearing_event', 'clearing_decision_event',
      'license_ref_bulk', 'license_set_bulk', 'highlight_bulk', 'copyright',
      'copyright_decision', 'copyright_event', 'ecc', 'ecc_decision', 'ecc_event',
      'ipra', 'ipra_decision', 'ipra_event', 'report_info', 'licenses', 'upload_clearing_license'
    ], []);
    $dump['pfile'] = [7 => str_repeat('A', 40) . '.' . str_repeat('B', 32) . '.1'];
    $dump[$table] = $container->get('dao.alldecisions')
      ->getAllDataForGivenDecisionTableUpload('uploadtree', $table);
    if ($legacy) {
      foreach (array_keys($dump[$table]) as $index) {
        unset($dump[$table][$index]['is_enabled']);
      }
    }
    $json = json_encode($dump, JSON_THROW_ON_ERROR);
    $report = FoDecisionData::createFromFile('data://application/json;base64,' . base64_encode($json));

    $agent = $this->createStub(DecisionImporterAgent::class);
    $ids = new DecisionImporterIdFetcher($db, $container->get('dao.pfile'), $container->get('dao.license'));
    $ids->setUploadId(2);
    $ids->getOrCreateIds($report, $agent);
    $writer = new DecisionImporterDataCreator($db, $container->get('dao.agent'), $copyrightDao,
      $container->get('dao.license'), $container->get('dao.upload'), $container->get('dao.clearing'));
    $writer->setUserId(1);
    $writer->setUploadId(2);

    // Import twice to cover both inserting a decision and updating the matching row.
    for ($i = 0; $i < 2; $i++) {
      $writer->createCopyrightData($report, $agent, $name, 1);
      $rows = $db->getRows("SELECT textfinding, is_enabled FROM $table WHERE pfile_fk = 70 ORDER BY textfinding");
      $this->assertSame(['Kept', 'Removed'], array_column($rows, 'textfinding'));
      $this->assertSame(['t', $legacy ? 't' : 'f'], array_column($rows, 'is_enabled'));
    }
  }
}
