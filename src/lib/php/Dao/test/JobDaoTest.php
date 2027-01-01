<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Dao;

use Fossology\Lib\Db\DbManager;
use Mockery as M;
use Monolog\Logger;

class JobDaoTest extends \PHPUnit\Framework\TestCase
{
  /** @var DbManager|M\MockInterface */
  private $dbManager;
  /** @var JobDao */
  private $jobDao;

  protected function setUp(): void
  {
    $this->dbManager = M::mock(DbManager::class);
    $logger = new Logger('test');
    $this->jobDao = new JobDao($this->dbManager, $logger);
  }

  protected function tearDown(): void
  {
    $this->addToAssertionCount(
      M::getContainer()->mockery_getExpectationCount());
    M::close();
  }

  public function testHasActionPermissionsOnJobJoinsJobQueue(): void
  {
    $jobId = 10;
    $userId = 2;
    $groupId = 3;
    $res = 'mock_result';

    $this->dbManager->shouldReceive('prepare')
      ->once()
      ->with(
        JobDao::class . '::hasActionPermissionsOnJob',
        M::on(function (string $sql): bool {
          return strpos($sql, 'jobqueue.jq_pk as jq_pk') !== false
            && strpos($sql, 'jobqueue.jq_end_bits as end_bits') !== false
            && strpos($sql, 'INNER JOIN job') !== false
            && strpos($sql, 'jobqueue.jq_job_fk = job.job_pk') !== false
            && strpos($sql, 'WHERE job.job_pk = $1') !== false;
        })
      );
    $this->dbManager->shouldReceive('execute')
      ->once()
      ->with(JobDao::class . '::hasActionPermissionsOnJob', [$jobId, $userId, $groupId])
      ->andReturn($res);
    $this->dbManager->shouldReceive('fetchArray')
      ->twice()
      ->with($res)
      ->andReturn(['jq_pk' => 42, 'end_bits' => 1], false);
    $this->dbManager->shouldReceive('freeResult')
      ->once()
      ->with($res);

    $result = $this->jobDao->hasActionPermissionsOnJob($jobId, $userId, $groupId);
    $this->assertSame([42 => 1], $result);
  }

  public function testHasActionPermissionsOnJobReturnsEmptyArrayWhenDenied(): void
  {
    $jobId = 10;
    $userId = 99;
    $groupId = 98;
    $res = 'mock_result';

    $this->dbManager->shouldReceive('prepare')->once();
    $this->dbManager->shouldReceive('execute')
      ->once()
      ->with(JobDao::class . '::hasActionPermissionsOnJob', [$jobId, $userId, $groupId])
      ->andReturn($res);
    $this->dbManager->shouldReceive('fetchArray')
      ->once()
      ->with($res)
      ->andReturn(false);
    $this->dbManager->shouldReceive('freeResult')
      ->once()
      ->with($res);

    $result = $this->jobDao->hasActionPermissionsOnJob($jobId, $userId, $groupId);
    $this->assertSame([], $result);
  }
}
