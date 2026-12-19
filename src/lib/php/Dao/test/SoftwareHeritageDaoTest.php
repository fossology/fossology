<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Dao;

use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\TestPgDb;
use Mockery as M;
use Monolog\Logger;

/**
 * @class SoftwareHeritageDaoTest
 * @brief Test cases for SoftwareHeritageDao
 */
class SoftwareHeritageDaoTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb */
  private $testDb;
  /** @var DbManager */
  private $dbManager;
  /** @var SoftwareHeritageDao */
  private $softwareHeritageDao;

  protected function setUp() : void
  {
    $this->testDb = new TestPgDb("swhdao");
    $this->dbManager = $this->testDb->getDbManager();
    $this->testDb->createPlainTables(['pfile', 'uploadtree', 'software_heritage']);
    $this->testDb->createSequences(['software_heritage_pk_seq']);
    $this->testDb->alterTables(['software_heritage']);
    $this->testDb->createInheritedTables(['uploadtree_a']);

    $uploadDao = M::mock(UploadDao::class);
    $uploadDao->shouldReceive('getUploadtreeTableName')->andReturn('uploadtree_a');
    $this->softwareHeritageDao = new SoftwareHeritageDao($this->dbManager,
      new Logger("test"), $uploadDao);

    foreach ([1 => 'aa', 2 => 'bb', 3 => null, 4 => 'dd', 5 => 'ee', 6 => ''] as $pk => $sha) {
      $this->dbManager->insertTableRow('pfile',
        ['pfile_pk' => $pk, 'pfile_sha256' => $sha]);
    }
    $rows = [
      // [uploadtree_pk, pfile_fk, ufile_mode, upload_fk, lft]
      [1, 4, 1 << 29, 1, 1],    // container
      [2, 5, 1 << 28, 1, 2],    // artifact
      [3, 1, 0, 1, 3],          // file
      [4, 1, 0, 1, 4],          // same content at another path
      [5, 2, 0, 1, 5],          // second file
      [6, null, 0, 1, 6],       // no pfile
      [7, 0, 0, 1, 7],          // no pfile
      [8, 3, 0, 1, 8],          // pfile without SHA256
      [9, 6, 0, 1, 9],          // pfile with empty SHA256
      [10, 3, 0, 2, 1],         // pfile without SHA256, other upload
      [11, 6, 0, 2, 2],         // pfile with empty SHA256, other upload
    ];
    foreach ($rows as list($pk, $pfile, $mode, $upload, $lft)) {
      $this->dbManager->insertTableRow('uploadtree_a', [
        'uploadtree_pk' => $pk, 'pfile_fk' => $pfile, 'ufile_mode' => $mode,
        'upload_fk' => $upload, 'lft' => $lft, 'rgt' => $lft
      ]);
    }
  }

  protected function tearDown() : void
  {
    $this->addToAssertionCount(M::getContainer()->mockery_getExpectationCount());
    M::close();
    $this->testDb->fullDestruct();
    $this->testDb = null;
    $this->dbManager = null;
  }

  public function testGetUncheckedPfilesReturnsEachRealFileOnce()
  {
    $rows = $this->softwareHeritageDao->getUncheckedPfiles(1);

    $this->assertEquals([1, 2], array_column($rows, 'pfile_pk'));
  }

  public function testGetUncheckedPfilesSkipsCheckedAndMissingSha256()
  {
    $this->softwareHeritageDao->setSoftwareHeritageDetails(1, '', 404);

    $rows = $this->softwareHeritageDao->getUncheckedPfiles(1);

    $this->assertEquals([2], array_column($rows, 'pfile_pk'));
    $this->assertEmpty($this->softwareHeritageDao->getUncheckedPfiles(2));
  }

  public function testAggregatedRecordIgnoresEntriesWhichCannotBeChecked()
  {
    $this->softwareHeritageDao->setSoftwareHeritageDetails(1, 'MIT', 200);
    $this->softwareHeritageDao->setSoftwareHeritageDetails(2, '', 200);
    $bounds = new ItemTreeBounds(1, 'uploadtree_a', 1, 1, 9);

    $record = $this->softwareHeritageDao->getAggregatedSWHRecord($bounds);

    $this->assertEquals('MIT', $record['license']);
    $this->assertStringContainsString('green.png', $record['img']);
  }

  public function testAggregatedRecordReturnsEmptyWhenNoFilesHaveSha256()
  {
    $bounds = new ItemTreeBounds(2, 'uploadtree_a', 1, 1, 2);

    $record = $this->softwareHeritageDao->getAggregatedSWHRecord($bounds);

    $this->assertNull($record['license']);
    $this->assertSame('', $record['img']);
  }
}
