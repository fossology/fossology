<?php
/*
 SPDX-FileCopyrightText: © 2026 Ritik Ahirwar

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\DecisionImporter\Test;

use Fossology\DecisionImporter\DecisionImporterAgent;
use Fossology\DecisionImporter\DecisionImporterDataCreator;
use Fossology\DecisionImporter\FoDecisionData;
use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Test\TestPgDb;
use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/../../agent/DecisionImporterAgent.php';
require_once __DIR__ . '/../../../lib/php/common-job.php';

class BulkEventJobTest extends TestCase
{
  private TestPgDb $testDb;

  protected function setUp(): void
  {
    $this->testDb = new TestPgDb();
    $this->testDb->createPlainTables(['upload', 'uploadtree', 'clearing_event',
      'license_ref_bulk', 'license_set_bulk', 'highlight_bulk', 'job', 'jobqueue', 'jobdepends']);
    $this->testDb->createSequences(['license_ref_bulk_lrb_pk_seq', 'job_job_pk_seq',
      'jobqueue_jq_pk_seq']);
    $this->testDb->alterTables(['license_ref_bulk', 'job', 'jobqueue']);
  }

  protected function tearDown(): void
  {
    $this->testDb->fullDestruct();
  }

  public function testEachBulkJobKeepsAllItsEvents(): void
  {
    global $container;
    $db = $this->testDb->getDbManager();
    $db->queryOnce("INSERT INTO upload (upload_pk, upload_filename, uploadtree_tablename, upload_ts)
        VALUES (1, 'bundle', 'uploadtree', now());
      INSERT INTO uploadtree (uploadtree_pk, upload_fk, parent, pfile_fk)
        VALUES (10, 1, NULL, NULL), (11, 1, 10, 7), (12, 1, 10, 8);
      CREATE TEMP TABLE picked AS SELECT pfile_fk FROM uploadtree;
      INSERT INTO clearing_event (clearing_event_pk, uploadtree_fk, rf_fk)
        VALUES (101, 11, 1), (102, 11, 2), (103, 12, 1), (104, 12, 2),
               (105, 11, 3), (106, 12, 4)");

    $report = $this->createStub(FoDecisionData::class);
    $options = ['ignore_irrelevant' => false, 'bulk_delimiters' => null, 'scan_findings' => false];
    $report->method('getLicenseRefBulkList')->willReturn([
      60 => ['rf_text' => 'first scan'] + $options, 70 => ['rf_text' => 'second scan'] + $options
    ]);
    $action = ['removing' => false, 'comment' => '', 'reportinfo' => '', 'acknowledgement' => ''];
    $report->method('getLicenseSetBulkList')->willReturn([
      60 => [['new_rfid' => 1] + $action, ['new_rfid' => 2] + $action],
      70 => [['new_rfid' => 3] + $action]
    ]);
    // Interleave two scans and a manual event. The dump IDs differ from the new IDs.
    $report->method('getClearingEventList')->willReturn([
      41 => ['old_lrbid' => '60', 'new_event' => 101],
      45 => ['old_lrbid' => '70', 'new_event' => 105],
      42 => ['old_lrbid' => '60', 'new_event' => 102],
      46 => ['old_lrbid' => null, 'new_event' => 106],
      47 => ['old_lrbid' => '60', 'new_event' => null],
      43 => ['old_lrbid' => '60', 'new_event' => 103],
      44 => ['old_lrbid' => '60', 'new_event' => 104]
    ]);
    $report->method('getHighlightBulk')->willReturn([
      ['old_ceid' => 44, 'old_lrbid' => 60, 'start' => 6, 'len' => 12],
      ['old_ceid' => 47, 'old_lrbid' => 60, 'start' => 8, 'len' => 14]
    ]);
    $report->method('setLicenseRefBulkList')->willReturnSelf();
    $agents = $this->createStub(AgentDao::class);
    $agents->method('getCurrentAgentId')->willReturn(1);
    $agent = $this->createStub(DecisionImporterAgent::class);
    $clearingDao = $container->get('dao.clearing');
    $writer = new DecisionImporterDataCreator($db, $agents, $container->get('dao.copyright'),
      $container->get('dao.license'), $container->get('dao.upload'), $clearingDao);
    $writer->setUserId(1);
    $writer->setGroupId(1);
    $writer->setUploadId(1);
    $writer->createMonkBulkData($report, $agent);

    $jobs = $db->getRows("SELECT jq_job_fk, jq_args FROM jobqueue WHERE jq_type = 'monkbulk' ORDER BY jq_pk");
    $this->assertCount(2, $jobs);
    $this->assertEquals([11 => [1 => 101, 2 => 102], 12 => [1 => 103, 2 => 104]],
      $clearingDao->getEventIdsOfJob($jobs[0]['jq_job_fk']));
    $this->assertSame([11 => [3 => 105]], $clearingDao->getEventIdsOfJob($jobs[1]['jq_job_fk']));

    $events = $container->get('dao.alldecisions')->getAllClearingEventDataForUpload(1, 'picked');
    $references = array_column($events, 'lrb_pk', 'clearing_event_pk');
    $this->assertEquals(array_fill_keys([101, 102, 103, 104], $jobs[0]['jq_args']) +
      [105 => $jobs[1]['jq_args'], 106 => null], $references);
    $this->assertSame([['clearing_event_fk' => '104', 'lrb_fk' => $jobs[0]['jq_args']]],
      $db->getRows("SELECT clearing_event_fk, lrb_fk FROM highlight_bulk", [], __METHOD__ . '.highlights'));
  }
}
