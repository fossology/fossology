<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Agent\Agent;
use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Mockery as M;
use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/ReportGetterTestTrait.php';

include_once(dirname(dirname(__DIR__))."/common-string.php");

class DecisionTypeGetterTest extends TestCase
{
  use ReportGetterTestTrait;

  /** @var ClearingDao|M\MockInterface */
  private $clearingDao;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var TreeDao|M\MockInterface */
  private $treeDao;

  protected function setUp() : void
  {
    $this->clearingDao = M::mock(ClearingDao::class);
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);

    $this->installContainer(array(
      'dao.clearing' => $this->clearingDao,
      'dao.upload' => $this->uploadDao,
      'dao.tree' => $this->treeDao
    ));

  }

  protected function tearDown() : void
  {
    $this->restoreContainer();
  }

  public static function decisionGetterProvider()
  {
    return array(
      'irrelevant' => array(LicenseIrrelevantGetter::class, 'irrelevant', true),
      'doNotUse' => array(LicenseDNUGetter::class, 'doNotUse', true),
      'nonFunctional' => array(LicenseNonFunctionalGetter::class, 'nonFunctional', false)
    );
  }

  private function mockUploadAndSingleItem($uploadId, $tableName, $bounds, $itemId, $path)
  {
    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn($tableName);
    $this->uploadDao
      ->shouldReceive('getParentItemBounds')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn($bounds);
    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with($itemId, $tableName, 1)
      ->once()
      ->andReturn($path);
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with($itemId)
      ->once()
      ->andReturn(array('sha1' => 'AABBCCDD'));
  }

  /**
   * @dataProvider decisionGetterProvider
   */
  public function testFilesOnlyModeGroupsAndDeduplicatesLicensesPerFile($getterClass, $decisionType, $includesFullPath)
  {
    $uploadId = 9;
    $groupId = 2;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 10);

    $this->mockUploadAndSingleItem($uploadId, $tableName, $bounds, 15, 'scripts/build.sh');

    $this->clearingDao
      ->shouldReceive('getFilesForDecisionTypeFolderLevel')
      ->with($bounds, $groupId, true, $decisionType)
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 15, 'comment' => 'Ignored', 'shortname' => 'MIT', 'spdx_id' => 'MIT'),
        array('uploadtree_pk' => 15, 'comment' => '', 'shortname' => 'MIT', 'spdx_id' => 'MIT'),
        array('uploadtree_pk' => 15, 'comment' => '', 'shortname' => 'CustomLic', 'spdx_id' => '')
      ));

    $agent = M::mock(Agent::class);
    $agent->shouldReceive('heartbeat')->with(1)->times(3);

    $getter = new $getterClass(true);
    $result = $getter->getCleared($uploadId, $agent, $groupId);

    $expectedEntry = array(
      'content' => 'scripts',
      'fileName' => 'build.sh'
    );
    if ($includesFullPath) {
      $expectedEntry['fullPath'] = 'scripts/build.sh';
    }
    $expectedEntry['licenses'] = array('MIT', 'LicenseRef-fossology-CustomLic');

    $this->assertSame(array('statements' => array($expectedEntry)), $result);
  }

  /**
   * @dataProvider decisionGetterProvider
   */
  public function testCommentsModeIncludesOnlyCommentedEntries($getterClass, $decisionType, $includesFullPath)
  {
    $uploadId = 9;
    $groupId = 2;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 10);

    $this->mockUploadAndSingleItem($uploadId, $tableName, $bounds, 15, 'scripts/build.sh');

    $this->clearingDao
      ->shouldReceive('getFilesForDecisionTypeFolderLevel')
      ->with($bounds, $groupId, true, $decisionType)
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 15, 'comment' => 'Test fixture only', 'shortname' => 'MIT', 'spdx_id' => 'MIT'),
        array('uploadtree_pk' => 15, 'comment' => '', 'shortname' => 'ISC', 'spdx_id' => 'ISC')
      ));

    $agent = M::mock(Agent::class);
    $agent->shouldReceive('heartbeat')->with(1)->times(2);

    $getter = new $getterClass(false);
    $result = $getter->getCleared($uploadId, $agent, $groupId);

    $this->assertSame(array(
      'statements' => array(
        array(
          'content' => 'MIT',
          'text' => 'Test fixture only',
          'files' => array('scripts/build.sh')
        )
      )
    ), $result);
  }

  public function testIrrelevantGetterAllowsNullAgent()
  {
    $uploadId = 9;
    $groupId = 2;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 10);

    $this->mockUploadAndSingleItem($uploadId, $tableName, $bounds, 15, 'docs/readme.txt');

    $this->clearingDao
      ->shouldReceive('getFilesForDecisionTypeFolderLevel')
      ->with($bounds, $groupId, true, 'irrelevant')
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 15, 'comment' => '', 'shortname' => 'MIT', 'spdx_id' => 'MIT')
      ));

    $getter = new LicenseIrrelevantGetter(true);
    $result = $getter->getCleared($uploadId, null, $groupId);

    $this->assertSame(array(
      'statements' => array(
        array(
          'content' => 'docs',
          'fileName' => 'readme.txt',
          'fullPath' => 'docs/readme.txt',
          'licenses' => array('MIT')
        )
      )
    ), $result);
  }
}
