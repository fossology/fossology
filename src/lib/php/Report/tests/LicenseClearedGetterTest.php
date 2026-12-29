<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Agent\Agent;
use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\AgentRef;
use Fossology\Lib\Data\Clearing\ClearingEvent;
use Fossology\Lib\Data\Clearing\ClearingEventTypes;
use Fossology\Lib\Data\Clearing\ClearingLicense;
use Fossology\Lib\Data\ClearingDecision;
use Fossology\Lib\Data\DecisionTypes;
use Fossology\Lib\Data\License;
use Fossology\Lib\Data\LicenseRef;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Db\DbManager;
use Mockery as M;

use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/ReportGetterTestTrait.php';

include_once(dirname(dirname(__DIR__))."/common-string.php");

class LicenseClearedGetterTest extends TestCase
{
  use ReportGetterTestTrait;

  /** @var ClearingDao|M\MockInterface */
  private $clearingDao;

  /** @var LicenseDao|M\MockInterface */
  private $licenseDao;

  /** @var AgentDao|M\MockInterface */
  private $agentDao;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var TreeDao|M\MockInterface */
  private $treeDao;

  /** @var DbManager|M\MockInterface */
  private $dbManager;

  protected function setUp() : void
  {
    $this->clearingDao = M::mock(ClearingDao::class);
    $this->licenseDao = M::mock(LicenseDao::class);
    $this->agentDao = M::mock(AgentDao::class);
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);
    $this->dbManager = M::mock(DbManager::class);

    $this->installContainer(array(
      'dao.clearing' => $this->clearingDao,
      'dao.license' => $this->licenseDao,
      'dao.agent' => $this->agentDao,
      'dao.upload' => $this->uploadDao,
      'dao.tree' => $this->treeDao,
      'db.manager' => $this->dbManager
    ));

  }

  protected function tearDown() : void
  {
    $this->restoreContainer();
  }

  private function mockEmptyLicenseMap()
  {
    $this->dbManager->shouldReceive('prepare')->once();
    $this->dbManager->shouldReceive('execute')->once()->andReturn('res');
    $this->dbManager->shouldReceive('fetchArray')->with('res')->once()->andReturn(false);
    $this->dbManager->shouldReceive('freeResult')->with('res')->once();
  }

  private function mockTwoTreeItems($uploadId, $tableName, $coveringCalls = 1)
  {
    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->times($coveringCalls)
      ->andReturn(1);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(101, $tableName, 1)
      ->once()
      ->andReturn('src/a.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(101)
      ->once()
      ->andReturn(array('sha1' => '1111AAAA'));
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(102, $tableName, 1)
      ->once()
      ->andReturn('src/b.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(102)
      ->once()
      ->andReturn(array('sha1' => '2222BBBB'));
  }

  private function buildDecision($decisionId, $uploadTreeId, $decisionType, array $clearingLicenses)
  {
    $events = array();
    $eventId = 1;
    foreach ($clearingLicenses as $clearingLicense) {
      $events[] = new ClearingEvent(
        $eventId++,
        $uploadTreeId,
        1700000000,
        2,
        3,
        ClearingEventTypes::USER,
        $clearingLicense
      );
    }
    return new ClearingDecision(
      true,
      $decisionId,
      $uploadTreeId,
      $uploadTreeId + 100,
      'fossy',
      2,
      $decisionType,
      0,
      1700000000,
      $events
    );
  }

  public function testGetClearedSkipsIrrelevantAndRemovedAndCachesLicenseLookups()
  {
    $uploadId = 14;
    $groupId = 3;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 20);

    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $gplRef = new LicenseRef(20, 'GPL-2.0-only', 'GNU GPL 2.0', 'GPL-2.0-only');

    $decisions = array(
      $this->buildDecision(1, 101, DecisionTypes::IDENTIFIED, array(
        new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', '', 'Ack 1'),
        new ClearingLicense($gplRef, true, ClearingEventTypes::USER, '', 'Removed', 'Ack removed')
      )),
      $this->buildDecision(2, 102, DecisionTypes::IDENTIFIED, array(
        new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', '', 'Ack 2')
      )),
      $this->buildDecision(3, 103, DecisionTypes::IRRELEVANT, array(
        new ClearingLicense($gplRef, false, ClearingEventTypes::USER, '', '', '')
      ))
    );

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
      ->shouldReceive('getFileClearingsFolder')
      ->with($bounds, $groupId)
      ->once()
      ->andReturn($decisions);
    $this->mockEmptyLicenseMap();

    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(10, 'any')
      ->once()
      ->andReturn(new License(10, 'MIT', 'MIT License', 1, 'Standard MIT text', '', 1, 'MIT'));

    $this->mockTwoTreeItems($uploadId, $tableName, 1);

    $getter = new LicenseClearedGetter();
    $result = $getter->getCleared($uploadId, null, $groupId, true, 'license', false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => 10,
          'content' => 'MIT',
          'text' => 'Standard MIT text',
          'files' => array('src/a.c', 'src/b.c'),
          'hash' => array('1111aaaa', '2222bbbb'),
          'acknowledgement' => array('Ack 1', 'Ack 2'),
          'comments' => '',
          'risk' => 1
        )
      )
    ), $result);
  }

  public function testOnlyAcknowledgementsAndOnlyCommentsModesGroupAndSort()
  {
    $uploadId = 15;
    $groupId = 3;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 20);

    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $apacheRef = new LicenseRef(20, 'Apache-2.0', 'Apache 2.0', 'Apache-2.0');

    $decisions = array(
      $this->buildDecision(1, 101, DecisionTypes::IDENTIFIED, array(
        new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', 'MIT note', 'MIT ack'),
        new ClearingLicense($apacheRef, false, ClearingEventTypes::USER, '', '', 'Apache ack')
      )),
      $this->buildDecision(2, 102, DecisionTypes::IDENTIFIED, array(
        new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', '', 'MIT ack')
      ))
    );

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->twice()
      ->andReturn($tableName);
    $this->uploadDao
      ->shouldReceive('getParentItemBounds')
      ->with($uploadId, $tableName)
      ->twice()
      ->andReturn($bounds);
    $this->clearingDao
      ->shouldReceive('getFileClearingsFolder')
      ->with($bounds, $groupId)
      ->twice()
      ->andReturn($decisions);

    $this->dbManager->shouldReceive('prepare')->twice();
    $this->dbManager->shouldReceive('execute')->twice()->andReturn('res');
    $this->dbManager->shouldReceive('fetchArray')->with('res')->twice()->andReturn(false);
    $this->dbManager->shouldReceive('freeResult')->with('res')->twice();

    $this->mockTwoTreeItems($uploadId, $tableName, 2);

    $agent = M::mock(Agent::class);
    $agent->shouldReceive('heartbeat')->with(2)->once();
    $agent->shouldReceive('heartbeat')->with(1)->once();

    $getter = new LicenseClearedGetter();
    $getter->setOnlyAcknowledgements(true);
    $acks = $getter->getCleared($uploadId, $agent, $groupId, true, 'license', false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => 20,
          'content' => 'Apache-2.0',
          'text' => 'Apache ack',
          'files' => array('src/a.c')
        ),
        array(
          'licenseId' => 10,
          'content' => 'MIT',
          'text' => 'MIT ack',
          'files' => array('src/a.c', 'src/b.c')
        )
      )
    ), $acks);

    $getter->setOnlyComments(true);
    $comments = $getter->getCleared($uploadId, $agent, $groupId, true, null, false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => 10,
          'content' => 'MIT',
          'text' => 'MIT note',
          'files' => array('src/a.c')
        )
      )
    ), $comments);
  }

  public function testGetLicenseHistogramForReportCombinesScannerAndEditedCounts()
  {
    $uploadId = 18;
    $groupId = 3;
    $bounds = new ItemTreeBounds(1, 'uploadtree_a', $uploadId, 1, 20);

    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->with('nomos')
      ->once()
      ->andReturn(true);
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->andReturn(false);
    $this->agentDao
      ->shouldReceive('getSuccessfulAgentEntries')
      ->with('nomos', $uploadId)
      ->once()
      ->andReturn(array(array('agent_id' => 4, 'agent_rev' => '1.0')));
    $this->agentDao
      ->shouldReceive('getCurrentAgentRef')
      ->with('nomos')
      ->once()
      ->andReturn(new AgentRef(4, 'nomos', '1.0'));

    $this->uploadDao
      ->shouldReceive('getParentItemBounds')
      ->with($uploadId)
      ->once()
      ->andReturn($bounds);

    $this->licenseDao
      ->shouldReceive('getLicenseHistogram')
      ->with($bounds, array('nomos' => 4))
      ->once()
      ->andReturn(array(
        'MIT' => array('unique' => 3, 'count' => 5, 'spdx_id' => 'MIT'),
        LicenseDao::NO_LICENSE_FOUND => array(
          'unique' => 2,
          'count' => 4,
          'spdx_id' => LicenseDao::NO_LICENSE_FOUND
        )
      ));

    $this->clearingDao
      ->shouldReceive('getClearedLicenseIdAndMultiplicities')
      ->with($bounds, $groupId)
      ->once()
      ->andReturn(array(
        'MIT' => array('count' => 2, 'spdx_id' => 'MIT'),
        'BSD-3-Clause' => array('count' => 1, 'spdx_id' => 'BSD-3-Clause')
      ));

    $getter = new LicenseClearedGetter();
    $hist = $getter->getLicenseHistogramForReport($uploadId, $groupId);

    $this->assertSame(array(
      'statements' => array(
        array('scannerCount' => 3, 'editedCount' => 2, 'licenseShortname' => 'MIT'),
        array('scannerCount' => 4, 'editedCount' => 0, 'licenseShortname' => LicenseDao::NO_LICENSE_FOUND),
        array('scannerCount' => 0, 'editedCount' => 1, 'licenseShortname' => 'BSD-3-Clause')
      )
    ), $hist);
  }

  public function testUpdateIdentifiedGlobalLicensesSplitsMainAndOtherLicenses()
  {
    $getter = new LicenseClearedGetter();

    $licensesMain = array(
      array('licenseId' => '10', 'content' => 'MIT', 'files' => array()),
      array('licenseId' => '20', 'content' => 'Apache-2.0', 'files' => array())
    );
    $licenses = array(
      array('licenseId' => '20', 'content' => 'Apache-2.0', 'files' => array('src/a.c')),
      array('licenseId' => '30', 'content' => 'ISC', 'files' => array('src/b.c'))
    );

    list($updatedMain, $updatedOther) = $getter->updateIdentifiedGlobalLicenses($licensesMain, $licenses);

    $this->assertSame(array(
      array('licenseId' => '10', 'content' => 'MIT', 'files' => array()),
      array('licenseId' => '20', 'content' => 'Apache-2.0', 'files' => array('src/a.c'))
    ), $updatedMain);
    $this->assertSame(array(
      array('licenseId' => '30', 'content' => 'ISC', 'files' => array('src/b.c'))
    ), $updatedOther);
  }

  public function testGetClearedUsesCustomReportInfoAndProjectedLicenseMap()
  {
    $uploadId = 19;
    $groupId = 3;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 10);

    $variantRef = new LicenseRef(25, 'MIT-style', 'MIT Style', '');
    $decisions = array(
      $this->buildDecision(1, 101, DecisionTypes::IDENTIFIED, array(
        new ClearingLicense($variantRef, false, ClearingEventTypes::USER, 'Custom MIT report text', '', '')
      ))
    );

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
      ->shouldReceive('getFileClearingsFolder')
      ->with($bounds, $groupId)
      ->once()
      ->andReturn($decisions);

    $this->dbManager->shouldReceive('prepare')->once();
    $this->dbManager->shouldReceive('execute')->once()->andReturn('res');
    $this->dbManager
      ->shouldReceive('fetchArray')
      ->with('res')
      ->andReturn(
        array(
          'rf_fk' => 25,
          'parent_shortname' => 'MIT',
          'parent_spdx_id' => 'MIT',
          'rf_parent' => 10,
          'parent_fullname' => 'MIT License'
        ),
        false
      );
    $this->dbManager->shouldReceive('freeResult')->with('res')->once();

    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(10, $groupId)
      ->once()
      ->andReturn(new License(10, 'MIT', 'MIT License', 2, 'Standard MIT text', '', 1, 'MIT'));

    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(101, $tableName, 1)
      ->once()
      ->andReturn('src/custom.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(101)
      ->once()
      ->andReturn(array('sha1' => '99887766'));

    $getter = new LicenseClearedGetter();
    $result = $getter->getCleared($uploadId, null, $groupId, true, 'license', false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => 10,
          'content' => 'MIT',
          'text' => 'Custom MIT report text',
          'files' => array('src/custom.c'),
          'hash' => array('99887766'),
          'acknowledgement' => array(''),
          'comments' => '',
          'risk' => 2
        )
      )
    ), $result);
  }

  public function testGetClearedKeepsDoNotUseAndNonFunctionalDecisions()
  {
    $uploadId = 20;
    $groupId = 3;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 20);

    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $goneRef = new LicenseRef(30, 'Gone-1.0', 'Gone License', 'LicenseRef-Gone-1.0');

    // Only irrelevant decisions are left out of the cleared licenses.
    $decisions = array(
      $this->buildDecision(1, 101, DecisionTypes::DO_NOT_USE, array(
        new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', '', '')
      )),
      $this->buildDecision(2, 102, DecisionTypes::NON_FUNCTIONAL, array(
        new ClearingLicense($goneRef, false, ClearingEventTypes::USER, '', '', '')
      ))
    );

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
      ->shouldReceive('getFileClearingsFolder')
      ->with($bounds, $groupId)
      ->once()
      ->andReturn($decisions);
    $this->mockEmptyLicenseMap();

    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(10, 'any')
      ->once()
      ->andReturn(new License(10, 'MIT', 'MIT License', 1, 'Standard MIT text', '', 1, 'MIT'));
    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(30, 'any')
      ->once()
      ->andReturn(new License(30, 'Gone-1.0', 'Gone License', 3, 'Gone text', '', 1, 'LicenseRef-Gone-1.0'));

    $this->mockTwoTreeItems($uploadId, $tableName, 1);

    $getter = new LicenseClearedGetter();
    $result = $getter->getCleared($uploadId, null, $groupId, true, 'license', false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => 30,
          'content' => 'LicenseRef-Gone-1.0',
          'text' => 'Gone text',
          'files' => array('src/b.c'),
          'hash' => array('2222bbbb'),
          'acknowledgement' => array(''),
          'comments' => '',
          'risk' => 3
        ),
        array(
          'licenseId' => 10,
          'content' => 'MIT',
          'text' => 'Standard MIT text',
          'files' => array('src/a.c'),
          'hash' => array('1111aaaa'),
          'acknowledgement' => array(''),
          'comments' => '',
          'risk' => 1
        )
      )
    ), $result);
  }

  public function testGetLicenseHistogramUsesNoLicenseFoundTotalCountInsteadOfUnique()
  {
    $uploadId = 21;
    $groupId = 4;
    $bounds = new ItemTreeBounds(1, 'uploadtree_a', $uploadId, 1, 20);

    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->andReturn(false);

    $this->uploadDao
      ->shouldReceive('getParentItemBounds')
      ->with($uploadId)
      ->once()
      ->andReturn($bounds);

    $this->licenseDao
      ->shouldReceive('getLicenseHistogram')
      ->with($bounds, array())
      ->once()
      ->andReturn(array(
        LicenseDao::NO_LICENSE_FOUND => array(
          'count' => 7,
          'unique' => 2,
          'spdx_id' => 'No_license_found'
        )
      ));

    $this->clearingDao
      ->shouldReceive('getClearedLicenseIdAndMultiplicities')
      ->with($bounds, $groupId)
      ->once()
      ->andReturn(array(
        LicenseDao::NO_LICENSE_FOUND => array(
          'count' => 3,
          'spdx_id' => 'No_license_found'
        )
      ));

    $getter = new LicenseClearedGetter();
    $result = $getter->getLicenseHistogramForReport($uploadId, $groupId);

    $this->assertSame(array(
      'statements' => array(
        array(
          'scannerCount' => 7,
          'editedCount' => 3,
          'licenseShortname' => 'No_license_found'
        )
      )
    ), $result);
  }

  public function testSwitchingOnlyCommentsToOnlyAcknowledgementsResetsPreviousModeAndDeduplicatesFiles()
  {
    $uploadId = 22;
    $groupId = 5;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 20);

    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $decisions = array(
      $this->buildDecision(1, 101, DecisionTypes::IDENTIFIED, array(
        new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', 'only comment', ''),
        new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', '', 'Shared Ack')
      )),
      $this->buildDecision(2, 102, DecisionTypes::IDENTIFIED, array(
        new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', '', 'Shared Ack')
      ))
    );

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
      ->shouldReceive('getFileClearingsFolder')
      ->with($bounds, $groupId)
      ->once()
      ->andReturn($decisions);
    $this->mockEmptyLicenseMap();

    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(101, $tableName, 1)
      ->once()
      ->andReturn('src/dup.c');
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(102, $tableName, 1)
      ->once()
      ->andReturn('src/dup.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(101)
      ->once()
      ->andReturn(array('sha1' => 'aaa111'));
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(102)
      ->once()
      ->andReturn(array('sha1' => 'aaa111'));

    $getter = new LicenseClearedGetter();
    $getter->setOnlyComments(true);
    $getter->setOnlyAcknowledgements(true);
    $result = $getter->getCleared($uploadId, null, $groupId, false, 'license', false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => 10,
          'content' => 'MIT',
          'text' => 'Shared Ack',
          'files' => array('src/dup.c')
        )
      )
    ), $result);
  }

  public function testOnlyAcknowledgementsHandles500RowsWithNullAgent()
  {
    $uploadId = 20;
    $groupId = 3;
    $tableName = 'uploadtree_a';
    $bounds = new ItemTreeBounds(1, $tableName, $uploadId, 1, 10);
    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $clearingLicenses = array_fill(
      0,
      500,
      new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', '', 'Shared Ack')
    );
    $decisions = array(
      $this->buildDecision(1, 101, DecisionTypes::IDENTIFIED, $clearingLicenses)
    );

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
      ->shouldReceive('getFileClearingsFolder')
      ->with($bounds, $groupId)
      ->once()
      ->andReturn($decisions);
    $this->mockEmptyLicenseMap();

    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $tableName)
      ->once()
      ->andReturn(1);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(101, $tableName, 1)
      ->once()
      ->andReturn('src/a.c');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(101)
      ->once()
      ->andReturn(array('sha1' => '1111AAAA'));

    $getter = new LicenseClearedGetter();
    $getter->setOnlyAcknowledgements(true);
    $result = $getter->getCleared($uploadId, null, $groupId, false, 'license', false);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => 10,
          'content' => 'MIT',
          'text' => 'Shared Ack',
          'files' => array('src/a.c')
        )
      )
    ), $result);
  }
}
