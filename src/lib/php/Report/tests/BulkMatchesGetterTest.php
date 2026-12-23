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

class BulkMatchesGetterTest extends TestCase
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

  private function mockBulkHistoryForUpload($uploadId, $groupId, $tableName, array $history)
  {
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 10);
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
    $this->clearingDao
      ->shouldReceive('getBulkHistory')
      ->with($bounds, $groupId, false)
      ->once()
      ->andReturn($history);
    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);
  }

  public function testGetClearedFormatsAddedAndRemovedBulkLicenses()
  {
    $uploadId = 4;
    $groupId = 2;
    $tableName = 'uploadtree_a';

    $this->mockBulkHistoryForUpload($uploadId, $groupId, $tableName, array(
      array(
        'bulkId' => 101,
        'text' => 'Custom license grant phrase',
        'removedLicenses' => array('GPL-2.0-only'),
        'addedLicenses' => array('MIT', 'Apache-2.0')
      )
    ));

    $this->clearingDao
      ->shouldReceive('getBulkMatches')
      ->with(101, $groupId)
      ->once()
      ->andReturn(array(
        array('itemid' => 11),
        array('itemid' => 12)
      ));

    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(11, $tableName, 1)
      ->once()
      ->andReturn('src/a.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(11)
      ->once()
      ->andReturn(array('sha1' => 'AA11BB22'));
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(12, $tableName, 1)
      ->once()
      ->andReturn('src/b.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(12)
      ->once()
      ->andReturn(array('sha1' => 'CC33DD44'));

    $agent = M::mock(Agent::class);
    $agent->shouldReceive('heartbeat')->with(1)->once();

    $getter = new BulkMatchesGetter();
    $cleared = $getter->getCleared($uploadId, $agent, $groupId, true, null, false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => '',
          'content' => '[remove] GPL-2.0-only, [add] MIT, [add] Apache-2.0',
          'text' => 'Custom license grant phrase',
          'files' => array('src/a.c', 'src/b.c'),
          'hash' => array('aa11bb22', 'cc33dd44'),
          'comments' => ''
        )
      )
    ), $cleared);
  }

  public function testGetClearedReturnsEmptyStatementsWhenNoBulkHistory()
  {
    $uploadId = 5;
    $groupId = 2;
    $this->mockBulkHistoryForUpload($uploadId, $groupId, 'uploadtree_a', array());

    $getter = new BulkMatchesGetter();
    $this->assertSame(array('statements' => array()), $getter->getCleared($uploadId, null, $groupId));
  }
}
