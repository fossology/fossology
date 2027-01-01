<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/
namespace Fossology\Lib\Dao;

use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\TestPgDb;
use Mockery as M;

class JobDaoTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb */
  private $testDb;
  /** @var DbManager */
  private $dbManager;
  /** @var JobDao */
  private $jobDao;

  protected function setUp() : void
  {
    $this->testDb = new TestPgDb();
    $this->dbManager = &$this->testDb->getDbManager();
    $this->testDb->createPlainTables(array('job', 'jobqueue'));
    $this->dbManager->insertTableRow('job',
      array('job_pk' => 1, 'job_upload_fk' => 1));
    $this->dbManager->insertTableRow('job',
      array('job_pk' => 2, 'job_upload_fk' => 2));

    $this->jobDao = new JobDao($this->dbManager, M::mock('Monolog\Logger'));
  }

  protected function tearDown() : void
  {
    $this->testDb = null;
    $this->dbManager = null;
    M::close();
  }

  private function insertJobQueue($jqId, $jobId, $type, $startTime, $endTime)
  {
    $this->dbManager->insertTableRow('jobqueue', array('jq_pk' => $jqId,
      'jq_job_fk' => $jobId, 'jq_type' => $type, 'jq_starttime' => $startTime,
      'jq_endtime' => $endTime));
  }

  public function testHasPendingReportImport()
  {
    $now = date('c');
    $this->assertFalse($this->jobDao->hasPendingReportImport(1));

    // finished import and unfinished job of another agent
    $this->insertJobQueue(1, 1, 'reportImport', $now, $now);
    $this->insertJobQueue(2, 1, 'nomos', $now, null);
    $this->assertFalse($this->jobDao->hasPendingReportImport(1));

    // queued import
    $this->insertJobQueue(3, 1, 'reportImport', null, null);
    $this->assertTrue($this->jobDao->hasPendingReportImport(1));
    $this->assertFalse($this->jobDao->hasPendingReportImport(2));

    // running import
    $this->insertJobQueue(4, 2, 'reportImport', $now, null);
    $this->assertTrue($this->jobDao->hasPendingReportImport(2));
  }
}
