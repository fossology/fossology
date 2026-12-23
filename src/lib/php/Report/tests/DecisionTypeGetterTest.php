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

include_once(dirname(dirname(__DIR__))."/common-string.php");

class DecisionTypeGetterTest extends TestCase
{
  /** @var int */
  private $assertCountBefore;

  /** @var ClearingDao|M\MockInterface */
  private $clearingDao;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var TreeDao|M\MockInterface */
  private $treeDao;

  /** @var mixed */
  private $previousContainer;

  /** @var bool */
  private $hadContainer = false;

  protected function setUp() : void
  {
    $this->hadContainer = array_key_exists('container', $GLOBALS);
    $this->previousContainer = $this->hadContainer ? $GLOBALS['container'] : null;

    $this->clearingDao = M::mock(ClearingDao::class);
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);

    $container = M::mock('ContainerBuilder');
    $GLOBALS['container'] = $container;
    $container->shouldReceive('get')->with('dao.clearing')->andReturn($this->clearingDao);
    $container->shouldReceive('get')->with('dao.upload')->andReturn($this->uploadDao);
    $container->shouldReceive('get')->with('dao.tree')->andReturn($this->treeDao);

    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
  }

  protected function tearDown() : void
  {
    if ($this->hadContainer) {
      $GLOBALS['container'] = $this->previousContainer;
    } else {
      unset($GLOBALS['container']);
    }
    $this->addToAssertionCount(\Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    if ($mockeryContainer = M::getContainer()) {
      $this->addToAssertionCount($mockeryContainer->mockery_getExpectationCount());
    }
    M::close();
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
