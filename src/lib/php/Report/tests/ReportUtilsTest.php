<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Agent\Agent;
use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\AgentRef;
use Fossology\Lib\Data\Clearing\ClearingEvent;
use Fossology\Lib\Data\Clearing\ClearingEventTypes;
use Fossology\Lib\Data\Clearing\ClearingLicense;
use Fossology\Lib\Data\ClearingDecision;
use Fossology\Lib\Data\DecisionScopes;
use Fossology\Lib\Data\DecisionTypes;
use Fossology\Lib\Data\License;
use Fossology\Lib\Data\LicenseRef;
use Fossology\Lib\Data\Report\FileNode;
use Fossology\Lib\Data\Report\SpdxLicenseInfo;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Db\DbManager;
use Mockery as M;
use PHPUnit\Framework\TestCase;

class ReportUtilsTest extends TestCase
{
  /** @var DbManager|M\MockInterface */
  private $dbManager;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var LicenseDao|M\MockInterface */
  private $licenseDao;

  /** @var ClearingDao|M\MockInterface */
  private $clearingDao;

  /** @var AgentDao|M\MockInterface */
  private $agentDao;

  /** @var CopyrightDao|M\MockInterface */
  private $copyrightDao;

  /** @var int */
  private $assertCountBefore;

  /** @var mixed */
  private $previousContainer;

  /** @var bool */
  private $hadContainer = false;

  /** @var string|false */
  private $tmpErrorLog = false;

  /** @var string|false|null */
  private $prevErrorLog = null;

  protected function setUp() : void
  {
    $this->hadContainer = array_key_exists('container', $GLOBALS);
    $this->previousContainer = $this->hadContainer ? $GLOBALS['container'] : null;

    $this->dbManager = M::mock(DbManager::class);
    $this->uploadDao = M::mock(UploadDao::class);
    $this->licenseDao = M::mock(LicenseDao::class);
    $this->clearingDao = M::mock(ClearingDao::class);
    $this->agentDao = M::mock(AgentDao::class);
    $this->copyrightDao = M::mock(CopyrightDao::class);

    $container = M::mock('ContainerBuilder');
    $GLOBALS['container'] = $container;

    $container->shouldReceive('get')->with('db.manager')->andReturn($this->dbManager);
    $container->shouldReceive('get')->with('dao.upload')->andReturn($this->uploadDao);
    $container->shouldReceive('get')->with('dao.license')->andReturn($this->licenseDao);
    $container->shouldReceive('get')->with('dao.clearing')->andReturn($this->clearingDao);
    $container->shouldReceive('get')->with('dao.agent')->andReturn($this->agentDao);
    $container->shouldReceive('get')->with('dao.copyright')->andReturn($this->copyrightDao);

    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
  }

  protected function tearDown() : void
  {
    if ($this->prevErrorLog !== null) {
      ini_set('error_log', $this->prevErrorLog !== false ? $this->prevErrorLog : '');
      $this->prevErrorLog = null;
    }
    if ($this->tmpErrorLog !== false && file_exists($this->tmpErrorLog)) {
      unlink($this->tmpErrorLog);
      $this->tmpErrorLog = false;
    }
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

  private function mockEmptyLicenseMap()
  {
    $this->dbManager->shouldReceive('prepare')->once();
    $this->dbManager->shouldReceive('execute')->once()->andReturn('res');
    $this->dbManager->shouldReceive('fetchArray')->with('res')->andReturn(false);
    $this->dbManager->shouldReceive('freeResult')->with('res')->once();
  }

  private function buildClearingDecision($itemId, $decisionType, array $events)
  {
    return new ClearingDecision(
      true,
      1,
      $itemId,
      1,
      'tester',
      1,
      $decisionType,
      DecisionScopes::ITEM,
      time(),
      $events
    );
  }

  public function testUpdateOrInsertReportgenEntryUpdatesExistingRow()
  {
    $this->dbManager
      ->shouldReceive('getSingleRow')
      ->with(
        'SELECT 1 FROM reportgen WHERE upload_fk = $1 AND filepath = $2',
        array(12, '/tmp/report.spdx'),
        'Fossology\Lib\Report\ReportUtils::updateOrInsertReportgenEntry.checkReportgenEntry'
      )
      ->once()
      ->andReturn(array('?column?' => 1));

    $this->dbManager
      ->shouldReceive('getSingleRow')
      ->with(
        'UPDATE reportgen SET job_fk = $1 WHERE upload_fk = $2 AND filepath = $3',
        array(34, 12, '/tmp/report.spdx'),
        'Fossology\Lib\Report\ReportUtils::updateOrInsertReportgenEntry.updateReportgen'
      )
      ->once()
      ->andReturn(array());

    $this->dbManager->shouldNotReceive('insertTableRow');

    $utils = new ReportUtils();
    $utils->updateOrInsertReportgenEntry(12, 34, '/tmp/report.spdx');
  }

  public function testUpdateOrInsertReportgenEntryInsertsWhenMissing()
  {
    $this->dbManager
      ->shouldReceive('getSingleRow')
      ->with(
        'SELECT 1 FROM reportgen WHERE upload_fk = $1 AND filepath = $2',
        array(15, '/tmp/new.spdx'),
        'Fossology\Lib\Report\ReportUtils::updateOrInsertReportgenEntry.checkReportgenEntry'
      )
      ->once()
      ->andReturn(false);

    $this->dbManager
      ->shouldReceive('insertTableRow')
      ->with(
        'reportgen',
        array('upload_fk' => 15, 'job_fk' => 42, 'filepath' => '/tmp/new.spdx'),
        'Fossology\Lib\Report\ReportUtils::updateOrInsertReportgenEntry'
      )
      ->once();

    $utils = new ReportUtils();
    $utils->updateOrInsertReportgenEntry(15, 42, '/tmp/new.spdx');
  }

  public function testAddScannerResultsReturnsEmptyWhenNoSuccessfulScanners()
  {
    $uploadId = 7;
    $groupId = 3;
    $bounds = new ItemTreeBounds(1, 'uploadtree_a', $uploadId, 1, 10);
    $filesWithLicenses = array();
    $licensesInDocument = array();

    $this->mockEmptyLicenseMap();
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->andReturn(false);

    $utils = new ReportUtils();
    $result = $utils->addScannerResults($filesWithLicenses, $bounds, $groupId, $licensesInDocument);

    $this->assertSame(array(), $result);
    $this->assertSame(array(), $filesWithLicenses);
    $this->assertSame(array(), $licensesInDocument);
  }

  public function testAddScannerResultsPopulatesFilesAndLicensesAndSkipsVoid()
  {
    $uploadId = 7;
    $groupId = 3;
    $bounds = new ItemTreeBounds(1, 'uploadtree_a', $uploadId, 1, 10);
    $filesWithLicenses = array();
    $licensesInDocument = array();

    $this->mockEmptyLicenseMap();
    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->andReturnUsing(function ($agentName) {
        return $agentName === 'nomos';
      });
    $this->agentDao
      ->shouldReceive('getSuccessfulAgentEntries')
      ->with('nomos', $uploadId)
      ->once()
      ->andReturn(array(array('agent_id' => 5, 'agent_rev' => '1.0')));
    $this->agentDao
      ->shouldReceive('getCurrentAgentRef')
      ->with('nomos')
      ->once()
      ->andReturn(new AgentRef(5, 'nomos', '1.0'));

    $this->dbManager
      ->shouldReceive('getRows')
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 101, 'rf_fk' => 10),
        array('uploadtree_pk' => 101, 'rf_fk' => 20),
        array('uploadtree_pk' => 102, 'rf_fk' => 30)
      ));

    $mitLicense = new License(10, 'MIT', 'MIT License', 1, 'MIT text', '', 1, 'MIT');
    $noLicense = new License(20, 'No_license_found', 'No License Found', 0, 'No license text', '', 1, 'LicenseRef-No_license_found');
    $voidLicense = new License(30, 'Void', 'Void', 0, '', '', 1, 'LicenseRef-Void');

    $this->licenseDao->shouldReceive('getLicenseById')->with(10)->once()->andReturn($mitLicense);
    $this->licenseDao->shouldReceive('getLicenseById')->with(20)->once()->andReturn($noLicense);
    $this->licenseDao->shouldReceive('getLicenseById')->with(30)->once()->andReturn($voidLicense);

    $utils = new ReportUtils();
    $scannerIds = $utils->addScannerResults($filesWithLicenses, $bounds, $groupId, $licensesInDocument);

    $mitKey = '10-' . md5('MIT text');
    $noLicKey = '20-' . md5('No license text');

    $this->assertSame(array('nomos' => 5), $scannerIds);
    $this->assertArrayHasKey(101, $filesWithLicenses);
    $this->assertArrayNotHasKey(102, $filesWithLicenses);
    $this->assertSame(array($mitKey), $filesWithLicenses[101]->getScanners());
    $this->assertArrayHasKey($mitKey, $licensesInDocument);
    $this->assertArrayHasKey($noLicKey, $licensesInDocument);
    $this->assertTrue($licensesInDocument[$mitKey]->isListedLicense());
    $this->assertTrue($licensesInDocument[$noLicKey]->isListedLicense());
  }

  public function testAddCopyrightResultsAttachesEditedEntriesWithoutScannerAgents()
  {
    $uploadId = 8;
    $filesWithLicenses = array();

    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->andReturn(false);
    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn('uploadtree_a');
    $this->copyrightDao->shouldNotReceive('getScannerEntries');
    $this->copyrightDao
      ->shouldReceive('getEditedEntries')
      ->with('copyright_decision', 'uploadtree_a', $uploadId, null)
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 151, 'textfinding' => 'Manual User Copyright 2026')
      ));

    $utils = new ReportUtils();
    $utils->addCopyrightResults($filesWithLicenses, $uploadId);

    $this->assertArrayHasKey(151, $filesWithLicenses);
    $this->assertSame(
      array('Manual User Copyright 2026'),
      $filesWithLicenses[151]->getCopyrights()
    );
  }

  public function testAddCopyrightResultsAttachesScannerAndEditedEntries()
  {
    $uploadId = 9;
    $filesWithLicenses = array();

    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->andReturnUsing(function ($agentName) {
        return $agentName === 'copyright';
      });
    $this->agentDao
      ->shouldReceive('getSuccessfulAgentEntries')
      ->with('copyright', $uploadId)
      ->once()
      ->andReturn(array(array('agent_id' => 12, 'agent_rev' => '2.0')));
    $this->agentDao
      ->shouldReceive('getCurrentAgentRef')
      ->with('copyright')
      ->once()
      ->andReturn(new AgentRef(12, 'copyright', '2.0'));

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn('uploadtree_a');

    $this->copyrightDao
      ->shouldReceive('getScannerEntries')
      ->with('copyright', 'uploadtree_a', $uploadId, 'statement', ' agent_fk IN (12)')
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 201, 'content' => 'Copyright 2026 Acme')
      ));
    $this->copyrightDao
      ->shouldReceive('getEditedEntries')
      ->with('copyright_decision', 'uploadtree_a', $uploadId, null)
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 201, 'textfinding' => 'Edited Copyright 2026')
      ));

    $utils = new ReportUtils();
    $utils->addCopyrightResults($filesWithLicenses, $uploadId);

    $this->assertArrayHasKey(201, $filesWithLicenses);
    $this->assertSame(
      array('Copyright 2026 Acme', 'Edited Copyright 2026'),
      $filesWithLicenses[201]->getCopyrights()
    );
  }

  public function testAddCopyrightResultsUsesScancodeWhenCopyrightAgentHasNotRun()
  {
    $uploadId = 10;
    $filesWithLicenses = array();

    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->andReturnUsing(function ($agentName) {
        return $agentName === 'scancode';
      });
    $this->agentDao
      ->shouldReceive('getSuccessfulAgentEntries')
      ->with('scancode', $uploadId)
      ->once()
      ->andReturn(array(array('agent_id' => 20, 'agent_rev' => '1.0')));
    $this->agentDao
      ->shouldReceive('getCurrentAgentRef')
      ->with('scancode')
      ->once()
      ->andReturn(new AgentRef(20, 'scancode', '1.0'));

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn('uploadtree_a');

    $this->copyrightDao
      ->shouldReceive('getScannerEntries')
      ->with('scancode_copyright', 'uploadtree_a', $uploadId, 'scancode_statement', ' agent_fk IN (20)')
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 301, 'content' => 'Copyright 2026 ScanCode Corp')
      ));
    $this->copyrightDao
      ->shouldReceive('getEditedEntries')
      ->with('copyright_decision', 'uploadtree_a', $uploadId, null)
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 301, 'textfinding' => 'User Copyright 2026')
      ));

    $utils = new ReportUtils();
    $utils->addCopyrightResults($filesWithLicenses, $uploadId);

    $this->assertArrayHasKey(301, $filesWithLicenses);
    $this->assertSame(
      array('Copyright 2026 ScanCode Corp', 'User Copyright 2026'),
      $filesWithLicenses[301]->getCopyrights()
    );
  }

  public function testAddCopyrightResultsMergesAndDeduplicatesCopyrightAndScancode()
  {
    $uploadId = 11;
    $filesWithLicenses = array();

    $this->agentDao
      ->shouldReceive('arsTableExists')
      ->andReturnUsing(function ($agentName) {
        return in_array($agentName, array('copyright', 'scancode'), true);
      });
    $this->agentDao
      ->shouldReceive('getSuccessfulAgentEntries')
      ->with('copyright', $uploadId)
      ->once()
      ->andReturn(array(array('agent_id' => 12, 'agent_rev' => '2.0')));
    $this->agentDao
      ->shouldReceive('getCurrentAgentRef')
      ->with('copyright')
      ->once()
      ->andReturn(new AgentRef(12, 'copyright', '2.0'));
    $this->agentDao
      ->shouldReceive('getSuccessfulAgentEntries')
      ->with('scancode', $uploadId)
      ->once()
      ->andReturn(array(array('agent_id' => 20, 'agent_rev' => '1.0')));
    $this->agentDao
      ->shouldReceive('getCurrentAgentRef')
      ->with('scancode')
      ->once()
      ->andReturn(new AgentRef(20, 'scancode', '1.0'));

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn('uploadtree_a');

    $this->copyrightDao
      ->shouldReceive('getScannerEntries')
      ->with('copyright', 'uploadtree_a', $uploadId, 'statement', ' agent_fk IN (12)')
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 401, 'content' => 'Copyright 2026 Shared Corp')
      ));
    $this->copyrightDao
      ->shouldReceive('getScannerEntries')
      ->with('scancode_copyright', 'uploadtree_a', $uploadId, 'scancode_statement', ' agent_fk IN (20)')
      ->once()
      ->andReturn(array(
        array('uploadtree_pk' => 401, 'content' => 'Copyright 2026 Shared Corp'),
        array('uploadtree_pk' => 401, 'content' => 'Copyright 2026 ScanCode Only')
      ));
    $this->copyrightDao
      ->shouldReceive('getEditedEntries')
      ->with('copyright_decision', 'uploadtree_a', $uploadId, null)
      ->once()
      ->andReturn(array());

    $utils = new ReportUtils();
    $utils->addCopyrightResults($filesWithLicenses, $uploadId);

    $this->assertArrayHasKey(401, $filesWithLicenses);
    $this->assertSame(
      array('Copyright 2026 Shared Corp', 'Copyright 2026 ScanCode Only'),
      $filesWithLicenses[401]->getCopyrights()
    );
  }

  public function testGetFilesWithLicensesFromClearingsHandlesStandardCustomRemovedAndMissing()
  {
    $uploadId = 11;
    $groupId = 2;
    $bounds = new ItemTreeBounds(1, 'uploadtree_a', $uploadId, 1, 20);
    $agent = M::mock(Agent::class);
    $agent->shouldNotReceive('heartbeat');

    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', '');
    $customRef = new LicenseRef(11, 'Custom', 'Custom License', '');
    $missingRef = new LicenseRef(999, 'Missing', 'Missing License', '');

    $stdEvent = new ClearingEvent(1, 101, 1, 1, 1, ClearingEventTypes::USER,
      new ClearingLicense($mitRef, false, ClearingEventTypes::USER, '', 'mit comment', 'mit ack'));
    $removedEvent = new ClearingEvent(2, 101, 1, 1, 1, ClearingEventTypes::USER,
      new ClearingLicense($mitRef, true, ClearingEventTypes::USER, '', 'ignored', 'ignored'));
    $customEvent = new ClearingEvent(3, 102, 1, 1, 1, ClearingEventTypes::USER,
      new ClearingLicense($customRef, false, ClearingEventTypes::USER, 'Custom license text', 'custom comment', ''));
    $missingEvent = new ClearingEvent(4, 103, 1, 1, 1, ClearingEventTypes::USER,
      new ClearingLicense($missingRef, false, ClearingEventTypes::USER, '', '', ''));

    $decisions = array(
      $this->buildClearingDecision(100, DecisionTypes::IRRELEVANT, array($stdEvent)),
      $this->buildClearingDecision(101, DecisionTypes::IDENTIFIED, array($stdEvent, $removedEvent)),
      $this->buildClearingDecision(102, DecisionTypes::IDENTIFIED, array($customEvent)),
      $this->buildClearingDecision(103, DecisionTypes::IDENTIFIED, array($missingEvent))
    );

    $mitLicense = new License(10, 'MIT', 'MIT License', 1, 'Standard MIT text', '', 1, 'MIT');
    $customLicense = new License(11, 'Custom', 'Custom License', 2, 'Base custom text', '', 1, 'LicenseRef-Custom');

    $this->mockEmptyLicenseMap();
    $this->clearingDao
      ->shouldReceive('getFileClearingsFolder')
      ->with($bounds, $groupId)
      ->once()
      ->andReturn($decisions);

    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(10, $groupId)
      ->andReturn($mitLicense);
    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(11, $groupId)
      ->andReturn($customLicense);
    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(999, $groupId)
      ->once()
      ->andReturn(null);

    $this->tmpErrorLog = tempnam(sys_get_temp_dir(), 'fo_report_utils_test_');
    $this->prevErrorLog = ini_set('error_log', $this->tmpErrorLog);

    $licensesInDocument = array();
    $utils = new ReportUtils();
    $filesWithLicenses = $utils->getFilesWithLicensesFromClearings($bounds, $groupId, $agent, $licensesInDocument);

    $this->assertStringContainsString(
      'ReportUtils: warning: clearing-license 999 not found; skipping event.',
      (string) file_get_contents($this->tmpErrorLog)
    );

    $this->assertArrayNotHasKey(100, $filesWithLicenses);
    $this->assertArrayHasKey(101, $filesWithLicenses);
    $this->assertArrayHasKey(102, $filesWithLicenses);
    $this->assertInstanceOf(FileNode::class, $filesWithLicenses[101]);
    $this->assertInstanceOf(FileNode::class, $filesWithLicenses[102]);

    $stdKey = '10-' . md5('Standard MIT text');
    $customKey = '11-' . md5('Custom license text');
    $this->assertSame(array($stdKey), $filesWithLicenses[101]->getConcludedLicenses());
    $this->assertSame(array($customKey), $filesWithLicenses[102]->getConcludedLicenses());
    $this->assertArrayHasKey($stdKey, $licensesInDocument);
    $this->assertArrayHasKey($customKey, $licensesInDocument);
    $this->assertInstanceOf(SpdxLicenseInfo::class, $licensesInDocument[$stdKey]);
    $this->assertFalse($licensesInDocument[$stdKey]->isCustomText());
    $this->assertTrue($licensesInDocument[$stdKey]->isListedLicense());
    $this->assertTrue($licensesInDocument[$customKey]->isCustomText());
    $this->assertFalse($licensesInDocument[$customKey]->isListedLicense());
  }
}
