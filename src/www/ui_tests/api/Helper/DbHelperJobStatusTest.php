<?php
/*
 SPDX-FileCopyrightText: © 2026 FOSSology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @file
 * @brief Integration tests for job status derivation in DbHelper::getJobs()
 */

namespace Fossology\UI\Api\Test\Helper;

use Fossology\Lib\Dao\FolderDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Test\TestPgDb;
use Fossology\UI\Api\Helper\DbHelper;
use Mockery as M;

/**
 * @class DbHelperJobStatusTest
 * @brief Tests job statuses derived from jobqueue state
 */
class DbHelperJobStatusTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb $testDb */
  private $testDb;

  /** @var DbHelper $dbHelper */
  private $dbHelper;

  protected function setUp() : void
  {
    $this->testDb = new TestPgDb();
    $this->testDb->createPlainTables(['job', 'jobqueue']);
    $this->dbHelper = new DbHelper($this->testDb->getDbManager(),
      M::mock(FolderDao::class), M::mock(UploadDao::class));
  }

  protected function tearDown() : void
  {
    M::close();
    $this->testDb = null;
    $this->dbHelper = null;
  }

  /**
   * Insert a job and its queue entries.
   *
   * @param int    $jobId        Job ID
   * @param array  $queueEntries List of [starttime, endtime, endtext, bits]
   */
  private function insertJob($jobId, $queueEntries)
  {
    $dbManager = $this->testDb->getDbManager();
    $stmt = 'insert.job.' . $jobId;
    $dbManager->prepare($stmt,
      "INSERT INTO job (job_pk, job_queued, job_name, job_upload_fk, job_user_fk, job_group_fk) VALUES ($1, $2, $3, $4, $5, $6)");
    $dbManager->freeResult($dbManager->execute($stmt,
      [$jobId, '2026-12-20 10:00:00+00', 'job_' . $jobId, 1, 2, 3]));

    $jqPk = $jobId * 10;
    foreach ($queueEntries as $entry) {
      $jqPk++;
      $stmt = 'insert.jobqueue.' . $jqPk;
      $dbManager->prepare($stmt,
        "INSERT INTO jobqueue (jq_pk, jq_job_fk, jq_type, jq_args, jq_starttime, jq_endtime, jq_endtext, jq_end_bits) VALUES ($1, $2, $3, $4, $5, $6, $7, $8)");
      $dbManager->freeResult($dbManager->execute($stmt, array_merge(
        [$jqPk, $jobId, 'agent', '1'], $entry)));
    }
  }

  /**
   * Build the expected statuses for all inserted test jobs.
   *
   * @return array
   */
  private function insertStatusJobs()
  {
    $this->insertJob(1, [
      ['2026-12-20 10:00:00+00', '2026-12-20 10:01:00+00', 'Killed by test', 2],
    ]);
    $this->insertJob(2, [
      [null, '2026-12-20 10:01:00+00', 'dependency failed', 2],
    ]);
    $this->insertJob(3, [
      ['2026-12-20 10:00:00+00', '2026-12-20 10:01:00+00', 'Completed', 1],
      ['2026-12-20 10:01:00+00', '2026-12-20 10:02:00+00', 'agent error', 2],
    ]);
    $this->insertJob(4, [
      ['2026-12-20 10:00:00+00', '2026-12-20 10:01:00+00', 'Completed', 1],
      ['2026-12-20 10:01:00+00', null, 'Started', 0],
    ]);
    $this->insertJob(5, [
      ['9999-12-31 00:00:00+00', null, 'Paused', 0],
    ]);
    $this->insertJob(6, [
      [null, null, 'Restarted', 0],
    ]);
    $this->insertJob(7, [
      [null, null, null, 0],
    ]);
    $this->insertJob(8, [
      ['2026-12-20 10:00:00+00', '2026-12-20 10:01:00+00', 'Completed', 1],
      [null, null, null, 0],
    ]);
    $this->insertJob(9, [
      ['2026-12-20 10:00:00+00', '2026-12-20 10:01:00+00', 'Completed', 1],
      ['2026-12-20 10:01:00+00', '2026-12-20 10:02:00+00', 'Completed', 1],
    ]);
    $this->insertJob(10, [
      ['2026-12-20 10:00:00+00', '2026-12-20 10:01:00+00', 'Completed', 3],
    ]);
    $this->insertJob(11, [
      ['2026-12-20 10:00:00+00', '2026-12-20 10:01:00+00', 'Custom error', 2],
      ['2026-12-20 10:01:00+00', null, 'Started', 0],
    ]);
  }

  /**
   * @test
   * -# Insert jobs in all scheduler queue states
   * -# Check DbHelper::getJobs() reports the expected status for each job
   */
  public function testGetJobsStatusDerivation()
  {
    $this->insertStatusJobs();
    $jobs = $this->dbHelper->getJobs()[0];

    $actual = [];
    foreach ($jobs as $job) {
      $actual[$job->getId()] = $job->getStatus();
    }

    $expected = [
      1 => 'Failed',
      2 => 'Failed',
      3 => 'Failed',
      4 => 'Processing',
      5 => 'Processing',
      6 => 'Processing',
      7 => 'Queued',
      8 => 'Queued',
      9 => 'Completed',
      10 => 'Failed',
      11 => 'Failed',
    ];
    $this->assertEquals($expected, $actual);
  }

  /**
   * @test
   * -# Insert failed, processing and queued jobs
   * -# Check status filter returns only jobs matching the derived status
   */
  public function testGetJobsStatusFilter()
  {
    $this->insertJob(1, [
      [null, '2026-12-20 10:01:00+00', 'dependency failed', 2],
      [null, null, null, 0],
    ]);
    $this->insertJob(2, [
      [null, null, null, 0],
    ]);
    $this->insertJob(3, [
      ['2026-12-20 10:00:00+00', null, 'Started', 0],
    ]);
    $this->insertJob(4, [
      ['2026-12-20 10:00:00+00', '2026-12-20 10:01:00+00', 'Completed', 1],
    ]);

    $failed = $this->dbHelper->getJobs(null, 'Failed');
    $this->assertEquals(1, $failed[1]);
    $this->assertEquals([1], array_map(function ($job) {
      return $job->getId();
    }, $failed[0]));

    $queued = $this->dbHelper->getJobs(null, 'Queued');
    $this->assertEquals(1, $queued[1]);
    $this->assertEquals([2], array_map(function ($job) {
      return $job->getId();
    }, $queued[0]));

    $processing = $this->dbHelper->getJobs(null, 'Processing');
    $this->assertEquals(1, $processing[1]);
    $this->assertEquals([3], array_map(function ($job) {
      return $job->getId();
    }, $processing[0]));

    $completed = $this->dbHelper->getJobs(null, 'Completed');
    $this->assertEquals(1, $completed[1]);
    $this->assertEquals([4], array_map(function ($job) {
      return $job->getId();
    }, $completed[0]));
  }
}
