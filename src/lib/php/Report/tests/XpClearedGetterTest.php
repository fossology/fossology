<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\AgentRef;
use Fossology\Lib\Data\DecisionTypes;
use Mockery as M;
use PHPUnit\Framework\TestCase;

include_once(dirname(dirname(__DIR__))."/common-string.php");

class XpClearedGetterTest extends TestCase
{
  /** @var int */
  private $assertCountBefore;

  /** @var CopyrightDao|M\MockInterface */
  private $copyrightDao;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var TreeDao|M\MockInterface */
  private $treeDao;

  /** @var AgentDao|M\MockInterface */
  private $agentDao;

  /** @var mixed */
  private $previousContainer;

  /** @var bool */
  private $hadContainer = false;

  protected function setUp() : void
  {
    $this->hadContainer = array_key_exists('container', $GLOBALS);
    $this->previousContainer = $this->hadContainer ? $GLOBALS['container'] : null;

    $this->copyrightDao = M::mock(CopyrightDao::class);
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);
    $this->agentDao = M::mock(AgentDao::class);

    $container = M::mock('ContainerBuilder');
    $GLOBALS['container'] = $container;
    $container->shouldReceive('get')->with('dao.copyright')->andReturn($this->copyrightDao);
    $container->shouldReceive('get')->with('dao.upload')->andReturn($this->uploadDao);
    $container->shouldReceive('get')->with('dao.tree')->andReturn($this->treeDao);
    $container->shouldReceive('get')->with('dao.agent')->andReturn($this->agentDao);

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

  private function mockSuccessfulAgent($agentName, $uploadId, $agentId)
  {
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with($agentName)
      ->once()
      ->andReturn(true);
    $this->agentDao
      ->shouldReceive('getSuccessfulAgentEntries')
      ->with($agentName, $uploadId)
      ->once()
      ->andReturn(array(array('agent_id' => $agentId, 'agent_rev' => '1.0')));
    $this->agentDao
      ->shouldReceive('getCurrentAgentRef')
      ->with($agentName)
      ->once()
      ->andReturn(new AgentRef($agentId, $agentName, '1.0'));
  }

  public function testCopyrightTableIncludesResoAgentAndCustomExtraWhere()
  {
    $uploadId = 3;
    $groupId = 2;
    $tableName = 'uploadtree_a';

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn($tableName);

    $this->mockSuccessfulAgent('copyright', $uploadId, 7);
    $this->mockSuccessfulAgent('reso', $uploadId, 9);

    $this->copyrightDao
      ->shouldReceive('getAllEntriesReport')
      ->with(
        'copyright',
        $uploadId,
        $tableName,
        'statement',
        true,
        DecisionTypes::IDENTIFIED,
        'C.is_enabled = true AND agent_fk IN (7,9)',
        $groupId
      )
      ->once()
      ->andReturn(array(
        array(
          'uploadtree_pk' => 21,
          'content' => 'Copyright (c) 2026 Example Corp',
          'comments' => ''
        )
      ));

    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(21, $tableName, 1)
      ->once()
      ->andReturn('src/main.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(21)
      ->once()
      ->andReturn(array('sha1' => '11223344'));

    $getter = new XpClearedGetter('copyright', 'statement', true, 'C.is_enabled = true');
    $cleared = $getter->getCleared($uploadId, null, $groupId, true, 'copyright', false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => '',
          'content' => 'Copyright (c) 2026 Example Corp',
          'text' => '',
          'files' => array('src/main.c'),
          'hash' => array('11223344'),
          'comments' => ''
        )
      )
    ), $cleared);
  }

  public function testNonCopyrightTableQueriesOnlyTargetAgent()
  {
    $uploadId = 6;
    $groupId = 2;
    $tableName = 'uploadtree_a';

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn($tableName);

    $this->mockSuccessfulAgent('ecc', $uploadId, 5);

    $this->copyrightDao
      ->shouldReceive('getAllEntriesReport')
      ->with(
        'ecc',
        $uploadId,
        $tableName,
        'ecc',
        false,
        DecisionTypes::IDENTIFIED,
        ' agent_fk IN (5)',
        $groupId
      )
      ->once()
      ->andReturn(array());

    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);

    $getter = new XpClearedGetter('ecc', 'ecc');
    $this->assertSame(array('statements' => array()), $getter->getCleared($uploadId, null, $groupId, true, 'ecc'));
  }

  public function testReturnsEmptyStatementsWhenAgentHasNotRun()
  {
    $uploadId = 8;
    $tableName = 'uploadtree_a';

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn($tableName);
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with('ipra')
      ->once()
      ->andReturn(false);
    $this->copyrightDao->shouldNotReceive('getAllEntriesReport');
    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);

    $getter = new XpClearedGetter('ipra', 'ipra');
    $this->assertSame(array('statements' => array()), $getter->getCleared($uploadId, null, 2, true, 'ipra'));
  }
}
