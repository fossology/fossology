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

require_once __DIR__ . '/ReportGetterTestTrait.php';

include_once(dirname(dirname(__DIR__))."/common-string.php");

class XpClearedGetterTest extends TestCase
{
  use ReportGetterTestTrait;

  /** @var CopyrightDao|M\MockInterface */
  private $copyrightDao;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var TreeDao|M\MockInterface */
  private $treeDao;

  /** @var AgentDao|M\MockInterface */
  private $agentDao;

  protected function setUp() : void
  {
    $this->copyrightDao = M::mock(CopyrightDao::class);
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);
    $this->agentDao = M::mock(AgentDao::class);

    $this->installContainer(array(
      'dao.copyright' => $this->copyrightDao,
      'dao.upload' => $this->uploadDao,
      'dao.tree' => $this->treeDao,
      'dao.agent' => $this->agentDao
    ));

  }

  protected function tearDown() : void
  {
    $this->restoreContainer();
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
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with('scancode')
      ->once()
      ->andReturn(false);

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

  public function testRepeatedCallsDoNotStackAgentFilter()
  {
    $groupId = 2;
    $tableName = 'uploadtree_a';
    $getter = new XpClearedGetter('ecc', 'ecc');

    // readmeoss reuses one getter for every additional upload.
    foreach (array(31 => 5, 32 => 6) as $uploadId => $agentId) {
      $this->uploadDao
        ->shouldReceive('getUploadtreeTableName')
        ->with($uploadId)
        ->once()
        ->andReturn($tableName);
      $this->mockSuccessfulAgent('ecc', $uploadId, $agentId);
      $this->copyrightDao
        ->shouldReceive('getAllEntriesReport')
        ->with('ecc', $uploadId, $tableName, 'ecc', false, DecisionTypes::IDENTIFIED,
          " agent_fk IN ($agentId)", $groupId)
        ->once()
        ->andReturn(array());
      $this->treeDao
        ->shouldReceive('getMinimalCoveringItem')
        ->with($uploadId, $tableName)
        ->once()
        ->andReturn(1);
    }

    $this->assertSame(array('statements' => array()), $getter->getCleared(31, null, $groupId, true, 'ecc'));
    $this->assertSame(array('statements' => array()), $getter->getCleared(32, null, $groupId, true, 'ecc'));
  }

  public function testCopyrightTableReturnsEditedEntriesWhenOnlyResoHasRun()
  {
    $uploadId = 33;
    $tableName = 'uploadtree_a';

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn($tableName);
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with('copyright')
      ->once()
      ->andReturn(false);
    $this->mockSuccessfulAgent('reso', $uploadId, 9);
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with('scancode')
      ->once()
      ->andReturn(false);
    $this->copyrightDao->shouldNotReceive('getAllEntriesReport');
    $this->copyrightDao->shouldNotReceive('getScannerEntries');
    $this->copyrightDao
      ->shouldReceive('getEditedEntries')
      ->with('copyright_decision', $tableName, $uploadId, DecisionTypes::IDENTIFIED)
      ->once()
      ->andReturn(array(
        array(
          'uploadtree_pk' => 61,
          'description' => 'Manual',
          'textfinding' => 'Copyright 2026 Manual Only',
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
      ->with(61, $tableName, 1)
      ->once()
      ->andReturn('src/manual.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(61)
      ->once()
      ->andReturn(array('sha1' => 'deadbeef'));

    $getter = new XpClearedGetter('copyright', 'statement');
    $cleared = $getter->getCleared($uploadId, null, 2, true, 'copyright');
    $contents = array_column($cleared['statements'], 'content');
    $this->assertContains('Copyright 2026 Manual Only', $contents);
  }

  public function testCopyrightTableIncludesScancodeAndEditedEntriesWhenOnlyScancodeHasRun()
  {
    $uploadId = 34;
    $groupId = 2;
    $tableName = 'uploadtree_a';

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn($tableName);
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with('copyright')
      ->once()
      ->andReturn(false);
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with('reso')
      ->once()
      ->andReturn(false);
    $this->mockSuccessfulAgent('scancode', $uploadId, 20);

    $this->copyrightDao->shouldNotReceive('getAllEntriesReport');
    $this->copyrightDao
      ->shouldReceive('getScannerEntries')
      ->with('scancode_copyright', $tableName, $uploadId, 'scancode_statement', ' agent_fk IN (20)')
      ->once()
      ->andReturn(array(
        array(
          'uploadtree_pk' => 41,
          'content' => 'Copyright (c) 2026 ScanCode Corp',
          'comments' => ''
        )
      ));
    $this->copyrightDao
      ->shouldReceive('getEditedEntries')
      ->with('copyright_decision', $tableName, $uploadId, DecisionTypes::IDENTIFIED)
      ->once()
      ->andReturn(array(
        array(
          'uploadtree_pk' => 41,
          'description' => 'Manual',
          'textfinding' => 'Copyright (c) 2026 Manual Corp',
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
      ->with(41, $tableName, 1)
      ->once()
      ->andReturn('src/scancode.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(41)
      ->once()
      ->andReturn(array('sha1' => 'aabbccdd'));

    $getter = new XpClearedGetter('copyright', 'statement');
    $cleared = $getter->getCleared($uploadId, null, $groupId, true, 'copyright', false);

    $contents = array_column($cleared['statements'], 'content');
    $this->assertContains('Copyright (c) 2026 ScanCode Corp', $contents);
    $this->assertContains('Copyright (c) 2026 Manual Corp', $contents);
  }

  public function testCopyrightTableMergesCopyrightAndScancodeEntries()
  {
    $uploadId = 35;
    $groupId = 2;
    $tableName = 'uploadtree_a';

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn($tableName);
    $this->mockSuccessfulAgent('copyright', $uploadId, 7);
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with('reso')
      ->once()
      ->andReturn(false);
    $this->mockSuccessfulAgent('scancode', $uploadId, 20);

    $this->copyrightDao
      ->shouldReceive('getAllEntriesReport')
      ->with('copyright', $uploadId, $tableName, 'statement', false, DecisionTypes::IDENTIFIED, ' agent_fk IN (7)', $groupId)
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 51, 'content' => 'Copyright 2026 Shared', 'comments' => '')
      ));
    $this->copyrightDao
      ->shouldReceive('getScannerEntries')
      ->with('scancode_copyright', $tableName, $uploadId, 'scancode_statement', ' agent_fk IN (20)')
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 51, 'content' => 'Copyright 2026 Shared', 'comments' => ''),
        array('uploadtree_pk' => 52, 'content' => 'Copyright 2026 ScanCode Extra', 'comments' => '')
      ));
    $this->copyrightDao->shouldNotReceive('getEditedEntries');

    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(51, $tableName, 1)
      ->once()
      ->andReturn('src/a.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(51)
      ->once()
      ->andReturn(array('sha1' => '1111'));
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(52, $tableName, 1)
      ->once()
      ->andReturn('src/b.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(52)
      ->once()
      ->andReturn(array('sha1' => '2222'));

    $getter = new XpClearedGetter('copyright', 'statement');
    $cleared = $getter->getCleared($uploadId, null, $groupId, true, 'copyright', false);

    $byContent = array();
    foreach ($cleared['statements'] as $stmt) {
      $byContent[$stmt['content']] = $stmt['files'];
    }
    $this->assertSame(array('src/a.c'), $byContent['Copyright 2026 Shared']);
    $this->assertSame(array('src/b.c'), $byContent['Copyright 2026 ScanCode Extra']);
  }
}
