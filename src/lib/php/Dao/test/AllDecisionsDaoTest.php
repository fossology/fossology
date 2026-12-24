<?php
/*
 SPDX-FileCopyrightText: © 2026 Ritik Ahirwar

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Dao;

use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\TestPgDb;
use PHPUnit\Framework\TestCase;

class AllDecisionsDaoTest extends TestCase
{
  private TestPgDb $testDb;
  private DbManager $dbManager;
  private AllDecisionsDao $dao;

  protected function setUp(): void
  {
    $this->testDb = new TestPgDb();
    $this->dbManager = $this->testDb->getDbManager();
    $this->dao = $GLOBALS['container']->get('dao.alldecisions');
    $this->testDb->createPlainTables(['job', 'jobqueue']);
  }

  protected function tearDown(): void
  {
    $this->testDb->fullDestruct();
  }

  public function testOnlySuccessfulScannersForRequestedUploadAreReturned(): void
  {
    $this->dbManager->queryOnce("INSERT INTO job (job_pk, job_upload_fk) VALUES (10, 1), (20, 2);
      INSERT INTO jobqueue (jq_job_fk, jq_type, jq_end_bits) VALUES
        (10, 'ojo', 1), (10, 'ojo', 1), (10, 'copyright', 1), (10, 'decider', 1),
        (10, 'monk', 2), (10, 'ipra', 2), (10, 'ecc', 0),
        (20, 'nomos', 1), (20, 'monk', 1), (20, 'ecc', 1), (20, 'ipra', 1)");

    $this->assertEqualsCanonicalizing(['ojo', 'copyright'], $this->dao->getAllJobTypeForUpload(1));
    $this->assertEqualsCanonicalizing(['nomos', 'monk', 'ecc', 'ipra'], $this->dao->getAllJobTypeForUpload(2));
  }

  private function createManualDecisions(): void
  {
    $this->testDb->createPlainTables(['upload', 'report_info', 'uploadtree', 'pfile',
      'license_ref', 'license_file', 'clearing_decision']);
    $this->dbManager->queryOnce("INSERT INTO upload (upload_pk, uploadtree_tablename)
      VALUES (1, 'uploadtree'), (2, 'uploadtree');
      INSERT INTO report_info (upload_fk, ri_globaldecision) VALUES (1, 0), (2, 0);
      INSERT INTO pfile (pfile_pk, pfile_sha1, pfile_md5, pfile_size) VALUES
        (7, repeat('a', 40), repeat('b', 32), 12), (8, repeat('c', 40), repeat('d', 32), 23);
      INSERT INTO uploadtree (uploadtree_pk, upload_fk, pfile_fk) VALUES (101, 1, 7), (102, 1, 8), (103, 2, 7);
      INSERT INTO clearing_decision (uploadtree_fk, pfile_fk, group_fk) VALUES (101, 7, 1), (102, 8, 2)");
  }

  public function testManualDecisionsDoNotDependOnScannerJobs(): void
  {
    $this->createManualDecisions();
    $files = $this->dao->getAllAgentPfileIdsForUpload(1, 1, 1);
    $this->assertSame([7], array_keys($files));

    $this->dbManager->queryOnce("INSERT INTO job (job_pk, job_upload_fk) VALUES (20, 2);
      INSERT INTO jobqueue (jq_job_fk, jq_type, jq_end_bits) VALUES (20, 'monk', 2)");
    $this->assertSame([], $this->dao->getAllJobTypeForUpload(1));
    $this->assertSame($files, $this->dao->getAllAgentPfileIdsForUpload(1, 1, 1));
  }

  public function testConsecutiveSelectionsRespectUploadAndGroup(): void
  {
    $this->createManualDecisions();
    $this->dbManager->queryOnce("INSERT INTO job (job_pk, job_upload_fk) VALUES (10, 1);
      INSERT INTO jobqueue (jq_job_fk, jq_type, jq_end_bits) VALUES (10, 'nomos', 1)");

    $this->assertSame([7], array_keys($this->dao->getAllAgentPfileIdsForUpload(1, 1, 1)));
    $this->assertSame([8], array_keys($this->dao->getAllAgentPfileIdsForUpload(1, 2, 1)));
    $this->assertSame([], $this->dao->getAllAgentPfileIdsForUpload(2, 1, 1));
  }
}
