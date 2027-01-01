<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Test;

require_once(dirname(__DIR__) . '/common-job.php');

use Fossology\Lib\Db\DbManager;

class CommonJobTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb */
  private $testDb;
  /** @var DbManager */
  private $dbManager;

  protected function setUp(): void
  {
    $this->testDb = new TestPgDb();
    $this->dbManager = &$this->testDb->getDbManager();
    $this->testDb->createPlainTables(array('jobqueue', 'jobdepends'));
    $this->testDb->createSequences(array('jobqueue_jq_pk_seq'));
    $this->dbManager->queryOnce(
      "ALTER TABLE jobqueue ALTER COLUMN jq_pk SET DEFAULT nextval('jobqueue_jq_pk_seq'::regclass)"
    );
  }

  protected function tearDown(): void
  {
    $this->testDb = null;
    $this->dbManager = null;
  }

  private function fetchJobQueueRow($jqPk)
  {
    return $this->dbManager->getSingleRow(
      'SELECT jq_pk, jq_endtime, jq_end_bits, jq_endtext FROM jobqueue WHERE jq_pk = $1',
      array($jqPk),
      __METHOD__
    );
  }

  private function markJobState($jqPk, $endBits, $endText, $finished = true)
  {
    $sql = $finished
      ? 'UPDATE jobqueue SET jq_endtime = now(), jq_end_bits = $1, jq_endtext = $2 WHERE jq_pk = $3'
      : 'UPDATE jobqueue SET jq_endtime = NULL, jq_end_bits = $1, jq_endtext = $2 WHERE jq_pk = $3';
    $this->dbManager->getSingleRow(
      $sql,
      array(intval($endBits), $endText, intval($jqPk)),
      __METHOD__ . ($finished ? '.fin' : '.open')
    );
  }

  public function testPendingAndCompletedDependenciesStayQueued()
  {
    $pending = \JobQueueAdd(1, 'wget_agent', '1', '', null, null, '');
    $completed = \JobQueueAdd(1, 'ununpack', '1', '', array($pending), null, '');
    $this->markJobState($completed, 1, 'Completed', true);

    $child = \JobQueueAdd(1, 'adj2nest', '1', '', array($pending, $completed), null, '');
    $this->assertNotEmpty($child);

    $row = $this->fetchJobQueueRow($child);
    $this->assertNull($row['jq_endtime']);
    $this->assertSame('0', $row['jq_end_bits']);
    $this->assertNull($row['jq_endtext']);
  }

  public function testDirectFailedDependencyFailsInsertedRow()
  {
    $parent = \JobQueueAdd(1, 'wget_agent', '1', '', null, null, '');
    $this->markJobState($parent, 2, 'Failed', true);

    $child = \JobQueueAdd(1, 'ununpack', '1', '', array($parent), null, '');
    $this->assertNotEmpty($child);

    $row = $this->fetchJobQueueRow($child);
    $this->assertNotNull($row['jq_endtime']);
    $this->assertSame('2', $row['jq_end_bits']);
    $this->assertSame('dependency failed', $row['jq_endtext']);
  }

  public function testMixedDependenciesFailWhenAnyFailed()
  {
    $okDep = \JobQueueAdd(1, 'ununpack', '1', '', null, null, '');
    $this->markJobState($okDep, 1, 'Completed', true);

    $failedDep = \JobQueueAdd(1, 'wget_agent', '1', '', null, null, '');
    $this->markJobState($failedDep, 2, 'Failed', true);

    $child = \JobQueueAdd(1, 'pkgagent', '1', '', array($okDep, $failedDep, $failedDep), null, '');
    $this->assertNotEmpty($child);

    $row = $this->fetchJobQueueRow($child);
    $this->assertNotNull($row['jq_endtime']);
    $this->assertSame('2', $row['jq_end_bits']);
    $this->assertSame('dependency failed', $row['jq_endtext']);
  }

  public function testTransitiveFailedAncestorFailsInsertedRow()
  {
    $root = \JobQueueAdd(1, 'wget_agent', '1', '', null, null, '');
    $middle = \JobQueueAdd(1, 'ununpack', '1', '', array($root), null, '');

    // Simulate the race where the root failed before the scheduler cascade updated middle.
    $this->markJobState($root, 2, 'Failed', true);

    $leaf = \JobQueueAdd(1, 'adj2nest', '1', '', array($middle), null, '');
    $this->assertNotEmpty($leaf);

    $row = $this->fetchJobQueueRow($leaf);
    $this->assertNotNull($row['jq_endtime']);
    $this->assertSame('2', $row['jq_end_bits']);
    $this->assertSame('dependency failed', $row['jq_endtext']);
  }

  public function testChainedLateDependentsFailImmediately()
  {
    $root = \JobQueueAdd(1, 'wget_agent', '1', '', null, null, '');
    $this->markJobState($root, 2, 'Failed', true);

    $mid = \JobQueueAdd(1, 'ununpack', '1', '', array($root), null, '');
    $leaf = \JobQueueAdd(1, 'pkgagent', '1', '', array($mid), null, '');

    $midRow = $this->fetchJobQueueRow($mid);
    $leafRow = $this->fetchJobQueueRow($leaf);
    $this->assertSame('2', $midRow['jq_end_bits']);
    $this->assertSame('dependency failed', $midRow['jq_endtext']);
    $this->assertSame('2', $leafRow['jq_end_bits']);
    $this->assertSame('dependency failed', $leafRow['jq_endtext']);
  }

  public function testMissingDependencyReturnsNull()
  {
    $result = \JobQueueAdd(1, 'pkgagent', '1', '', array(999999), null, '');
    $this->assertNull($result);
  }
}
