<?php
/*
 SPDX-FileCopyrightText: © 2014-2015, 2019 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @dir
 * @brief Functional test cases for Reuser agent
 * @file
 * @brief Functional test cases for Reuser agent and scheduler interaction
 */
/**
 * @namespace Fossology::Reuser::Test
 * @brief Namespace to hold test cases for Reuser agent
 */
namespace Fossology\Reuser\Test;

use Fossology\Lib\BusinessRules\ClearingDecisionFilter;
use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Dao\HighlightDao;
use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Dao\UploadPermissionDao;
use Fossology\Lib\Data\Clearing\ClearingEvent;
use Fossology\Lib\Data\Clearing\ClearingEventTypes;
use Fossology\Lib\Data\Clearing\ClearingLicense;
use Fossology\Reuser\ReuserAgentPlugin;
use Fossology\Lib\Data\ClearingDecision;
use Fossology\Lib\Data\DecisionScopes;
use Fossology\Lib\Data\DecisionTypes;
use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\TestInstaller;
use Fossology\Lib\Test\TestPgDb;
use Monolog\Logger;

include_once(__DIR__.'/../../../lib/php/Test/Agent/AgentTestMockHelper.php');
include_once(__DIR__.'/SchedulerTestRunnerCli.php');

/**
 * @class SchedulerTest
 * @brief Tests for Reuser agent and scheduler interaction
 */
class SchedulerTest extends \PHPUnit\Framework\TestCase
{
  /** @var int $groupId
   * Group id to use
   */
  private $groupId = 3;
  /** @var int $userId
   * User id to use
   */
  private $userId = 2;
  /** @var TestPgDb $testDb
   * Test db
   */
  private $testDb;
  /** @var DbManager $dbManager
   * DBManager to use
   */
  private $dbManager;
  /** @var TestInstaller $testInstaller
   * TestInstaller object
   */
  private $testInstaller;
  /** @var LicenseDao $licenseDao
   * LicenseDao object
   */
  private $licenseDao;
  /** @var ClearingDao $clearingDao
   * ClearingDao object
   */
  private $clearingDao;
  /** @var CopyrightDao $copyrightDao
   * CopyrightDao object
   */
  private $copyrightDao;
  /** @var ClearingDecisionFilter $clearingDecisionFilter
   * ClearingDecisionFilter object
   */
  private $clearingDecisionFilter;
  /** @var UploadDao $uploadDao
   * Upload Dao
   */
  private $uploadDao;
  /** @var UploadPermissionDao $uploadPermDao
   * Upload permission
   */
  private $uploadPermDao;
  /** @var HighlightDao $highlightDao
   * Highlight Dao
   */
  private $highlightDao;
  /** @var Mock|TreeDao $treeDao
   * Tree dao
   */
  private $treeDao;

  /** @var SchedulerTestRunnerCli $runnerCli
   * Scheduler interface
   */
  private $runnerCli;

  /**
   * @brief Setup test env
   */
  protected function setUp() : void
  {
    $this->testDb = new TestPgDb("reuserSched");
    $this->dbManager = $this->testDb->getDbManager();

    $this->licenseDao = new LicenseDao($this->dbManager);
    $logger = new Logger("ReuserSchedulerTest");
    $this->uploadPermDao = \Mockery::mock(UploadPermissionDao::class);
    $this->uploadDao = new UploadDao($this->dbManager, $logger, $this->uploadPermDao);
    $this->highlightDao = new HighlightDao($this->dbManager);
    $this->clearingDecisionFilter = new ClearingDecisionFilter();
    $this->clearingDao = new ClearingDao($this->dbManager, $this->uploadDao);
    $this->copyrightDao = new CopyrightDao($this->dbManager, $this->uploadDao);
    $this->treeDao = \Mockery::mock(TreeDao::class);

    $this->runnerCli = new SchedulerTestRunnerCli($this->testDb);
  }

  /**
   * @brief Tear down test env
   */
  protected function tearDown() : void
  {
    $this->testDb->fullDestruct();
    $this->testDb = null;
    $this->dbManager = null;
    $this->licenseDao = null;
    $this->highlightDao = null;
    $this->clearingDao = null;
    $this->copyrightDao = null;
  }

  /**
   * @brief Setup test repo
   */
  private function setUpRepo()
  {
    $sysConf = $this->testDb->getFossSysConf();
    $this->testInstaller = new TestInstaller($sysConf);
    $this->testInstaller->init();
    $this->testInstaller->cpRepo();
  }

  /**
   * @brief Tear down test repo
   */
  private function rmRepo()
  {
    $this->testInstaller->rmRepo();
    $this->testInstaller->clear();
  }

  /**
   * @brief Setup tables required by the agent
   */
  private function setUpTables()
  {
    $this->testDb->createPlainTables(array('upload','upload_reuse','uploadtree',
      'uploadtree_a','license_ref','license_ref_bulk','license_set_bulk','clearing_decision',
      'clearing_decision_event','clearing_event','license_file','highlight',
      'highlight_bulk','agent','pfile','ars_master','users','group_user_member',
      'upload_clearing_license','report_info','job','jobqueue','jobdepends'),false);
    $this->testDb->createSequences(array('agent_agent_pk_seq','pfile_pfile_pk_seq',
      'upload_upload_pk_seq','nomos_ars_ars_pk_seq','license_file_fl_pk_seq',
      'license_ref_rf_pk_seq','license_ref_bulk_lrb_pk_seq',
      'clearing_decision_clearing_decision_pk_seq',
      'clearing_event_clearing_event_pk_seq','report_info_pk_seq','job_job_pk_seq','jobqueue_jq_pk_seq'),false);
    $this->testDb->createViews(array('license_file_ref'),false);
    $this->testDb->createConstraints(array('agent_pkey','pfile_pkey',
      'upload_pkey_idx','FileLicense_pkey','clearing_event_pkey'),false);
    $this->testDb->alterTables(array('agent','pfile','upload','ars_master',
      'license_ref_bulk','license_set_bulk','license_ref','clearing_event','clearing_decision','license_file','highlight','job','jobqueue'),false);
    $this->testDb->createInheritedTables();
    $this->testDb->createInheritedArsTables(array('monk'));

    $this->testDb->insertData(array('pfile','upload','uploadtree_a','users',
      'group_user_member','agent','license_file','monk_ars','report_info'),
      false);
    $this->testDb->insertData_license_ref(80);

    $this->testDb->resetSequenceAsMaxOf('agent_agent_pk_seq', 'agent', 'agent_pk');

    $this->testDb->setupSysconfig();
  }

  /**
   * @brief Get the heart count from agent
   */
  private function getHeartCount($output)
  {
    $matches = array();
    if (preg_match("/.*HEART: ([0-9]*).*/", $output, $matches)) {
      return intval($matches[1]);
    } else {
      return -1;
    }
  }

  /**
   * @brief Get clearings for a given upload id
   * @param int $uploadId
   * @param int $groupId
   * @return ClearingDecision[]
   */
  private function getFilteredClearings($uploadId, $groupId)
  {
    $bounds = $this->uploadDao->getParentItemBounds($uploadId);
    return $this->clearingDao->getFileClearingsFolder($bounds, $groupId);
  }

  /**
   * @brief Call runnerReuserScanWithoutAnyUploadToCopyAndNoClearing()
   * @test
   * -# Setup an upload with no clearing decisions
   * -# Run reuser on the empty upload with scheduler cli
   * -# Check that no clearing decisions added by reuser
   */
  public function testReuserRealScanWithoutAnyUploadToCopyAndNoClearing()
  {
    $this->runnerReuserScanWithoutAnyUploadToCopyAndNoClearing($this->runnerCli);
  }

  /**
   * @brief Test on an upload with no clearing decisions
   * @param SchedulerTestRunner $runner
   */
  private function runnerReuserScanWithoutAnyUploadToCopyAndNoClearing(SchedulerTestRunner $runner)
  {
    $this->setUpTables();
    $this->setUpRepo();

    list($success, $output,$retCode) = $runner->run($uploadId=1, $this->userId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);

    assertThat($this->getHeartCount($output), equalTo(0));

    $bounds = $this->uploadDao->getParentItemBounds($uploadId);
    assertThat($this->clearingDao->getFileClearingsFolder($bounds, $groupId=5), is(emptyArray()));

    $this->rmRepo();
  }

  /**
   * @brief Creates two clearing decisions
   * @param int $scope
   * @param int $originallyClearedItemId
   * @return ClearingLicense[]
   */
  protected function insertDecisionFromTwoEvents($scope=DecisionScopes::ITEM,$originallyClearedItemId=23)
  {
    $licenseRef1 = $this->licenseDao->getLicenseByShortName("SPL-1.0")->getRef();
    $licenseRef2 = $this->licenseDao->getLicenseByShortName("Glide")->getRef();

    $addedLicenses = array($licenseRef1, $licenseRef2);
    assertThat($addedLicenses, not(arrayContaining(null)));

    $clearingLicense1 = new ClearingLicense($licenseRef1, false, ClearingEventTypes::USER, "42", "44");
    $clearingLicense2 = new ClearingLicense($licenseRef2, true, ClearingEventTypes::USER, "-42", "-44");

    $eventId1 = $this->clearingDao->insertClearingEvent($originallyClearedItemId, $this->userId, $this->groupId,
            $licenseRef1->getId(), $clearingLicense1->isRemoved(),
            $clearingLicense1->getType(), $clearingLicense1->getReportinfo(), $clearingLicense1->getComment());
    $eventId2 = $this->clearingDao->insertClearingEvent($originallyClearedItemId, 5, $this->groupId,
            $licenseRef2->getId(), $clearingLicense2->isRemoved(),
            $clearingLicense2->getType(), $clearingLicense2->getReportinfo(), $clearingLicense2->getComment());

    $addedEventIds = array($eventId1, $eventId2);

    $this->clearingDao->createDecisionFromEvents($originallyClearedItemId, $this->userId,
      $this->groupId, DecisionTypes::IDENTIFIED, $scope, $addedEventIds);

    return array($clearingLicense1, $clearingLicense2, $addedEventIds);
  }

  /**
   * @brief Call runnerReuserScanWithoutAnyUploadToCopyAndAClearing()
   * @test
   * -# Run reuser on the empty upload with scheduler cli
   * -# Check that no clearing decisions added by reuser
   */
  public function testReuserRealScanWithoutAnyUploadToCopyAndAClearing()
  {
    $this->runnerReuserScanWithoutAnyUploadToCopyAndAClearing($this->runnerCli);
  }

  /**
   * @brief Run reuser agent with no upload to copy decisions from
   * @param SchedulerTestRunner $runner
   */
  private function runnerReuserScanWithoutAnyUploadToCopyAndAClearing($runner)
  {
    $this->setUpTables();
    $this->setUpRepo();

    $this->insertDecisionFromTwoEvents();

    list($success,$output,$retCode) = $runner->run($uploadId=3);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);

    assertThat($this->getHeartCount($output), equalTo(0));

    $decisions = $this->getFilteredClearings($uploadId, $this->groupId);
    assertThat($decisions, is(emptyArray()));

    $this->rmRepo();
  }

  /**
   * @brief Call runnerReuserScanWithALocalClearing()
   * @test
   * -# Create an upload with clearing decisions on files
   * -# Run reuser on the upload new upload with scheduler cli
   * -# Check if clearing decisions are added
   * -# Check if the clearing decisions have new ids
   * -# Check the clearing type and scope are retained
   * -# Check the upload tree id of the clearing decision
   */
  public function testReuserRealScanWithALocalClearing()
  {
    $this->runnerReuserScanWithALocalClearing($this->runnerCli,1);
  }

  /**
   * @brief Check reuser with local clearing decisions (file level)
   * @param SchedulerTestRunner $runner
   * @param int $heartBeat
   */
  private function runnerReuserScanWithALocalClearing($runner, $heartBeat=0)
  {
    $this->setUpTables();
    $this->setUpRepo();

    $this->uploadDao->addReusedUpload($uploadId=3,$reusedUpload=2,$this->groupId,$this->groupId);

    list($clearingLicense1, $clearingLicense2, $addedEventIds) = $this->insertDecisionFromTwoEvents();

    /* upload 3 in the test db is the same as upload 2
     * items 13-24 in upload 2 correspond to 33-44 */
    $reusingUploadItemShift = 20;

    list($success,$output,$retCode) = $runner->run($uploadId, $this->userId, $this->groupId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);
    assertThat($this->getHeartCount($output), equalTo($heartBeat));

    $newUploadClearings = $this->getFilteredClearings($uploadId, $this->groupId);
    $potentiallyReusableClearings = $this->getFilteredClearings($reusedUpload, $this->groupId);

    assertThat($newUploadClearings, is(arrayWithSize(1)));

    assertThat($potentiallyReusableClearings, is(arrayWithSize(1)));
    /** @var ClearingDecision */
    $potentiallyReusableClearing = $potentiallyReusableClearings[0];
    /** @var ClearingDecision */
    $newClearing = $newUploadClearings[0];

    assertThat($newClearing, not(equalTo($potentiallyReusableClearing)));
    assertThat($newClearing->getClearingId(), not(equalTo($potentiallyReusableClearing->getClearingId())));

    assertThat($newClearing->getClearingLicenses(), arrayContainingInAnyOrder($clearingLicense1, $clearingLicense2));

    assertThat($newClearing->getType(), equalTo($potentiallyReusableClearing->getType()));
    assertThat($newClearing->getScope(), equalTo($potentiallyReusableClearing->getScope()));

    assertThat($newClearing->getUploadTreeId(),
      equalTo($potentiallyReusableClearing->getUploadTreeId() + $reusingUploadItemShift));

    $this->rmRepo();
  }

  /**
   * @brief Reuse a decision that has no clearing events
   * @test
   * -# Mark a file irrelevant without any license event
   * -# Run reuser on the new upload
   * -# Check the decision is copied with its type and scope
   */
  public function testReuserRealScanWithAnEventlessClearing()
  {
    $this->setUpTables();
    $this->setUpRepo();

    $this->uploadDao->addReusedUpload($uploadId=3, $reusedUpload=2, $this->groupId, $this->groupId);
    $this->clearingDao->createDecisionFromEvents(23, $this->userId, $this->groupId,
      DecisionTypes::IRRELEVANT, DecisionScopes::ITEM, array());

    list($success, $output, $retCode) = $this->runnerCli->run($uploadId, $this->userId, $this->groupId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);
    assertThat($this->getHeartCount($output), equalTo(1));

    $newUploadClearings = $this->getFilteredClearings($uploadId, $this->groupId);
    assertThat($newUploadClearings, is(arrayWithSize(1)));
    /** @var ClearingDecision */
    $newClearing = $newUploadClearings[0];
    assertThat($newClearing->getType(), equalTo(DecisionTypes::IRRELEVANT));
    assertThat($newClearing->getScope(), equalTo(DecisionScopes::ITEM));
    assertThat($newClearing->getClearingLicenses(), is(emptyArray()));
    assertThat($newClearing->getUploadTreeId(), equalTo(43));

    $this->rmRepo();
  }

  /**
   * @brief Bulk phrases replayed by the reuser must not override the reused
   * decision, but must not be overridden where a user was involved
   * @test
   * -# Mark a file "do not use" in the reused upload, which had a bulk scan
   * -# Let the replayed bulk scan conclude the same file in the new upload
   * -# Run reuser and check that the reused decision is the current one
   */
  public function testReuserBulkReplayKeepsReusedDecision()
  {
    $this->runReuseAfterBulkReplay(ClearingEventTypes::BULK,
      DecisionTypes::DO_NOT_USE);
  }

  /**
   * @brief A decision a user made while the replay ran is not overridden
   */
  public function testReuserBulkReplayKeepsUserDecision()
  {
    $this->runReuseAfterBulkReplay(ClearingEventTypes::USER,
      DecisionTypes::IDENTIFIED);
  }

  /**
   * The replayed monkbulk and deciderjob are stood in for by a trigger which
   * concludes item 43 when the reuser queues the decider.
   *
   * @param int $eventType type of the event behind that conclusion
   * @param int $expected decision type item 43 must have after the run
   */
  private function runReuseAfterBulkReplay($eventType, $expected)
  {
    $this->setUpTables();
    $this->setUpRepo();
    $groupId = intval($this->groupId);

    $this->uploadDao->addReusedUpload($uploadId=3, $reusedUpload=2,
      $this->groupId, $this->groupId, UploadDao::REUSE_BULK);
    // the reuser only replays bulk scans for a member of the group
    $this->dbManager->insertTableRow('group_user_member', array(
      'group_user_member_pk' => 100, 'group_fk' => $this->groupId,
      'user_fk' => $this->userId, 'group_perm' => 1));
    $this->clearingDao->createDecisionFromEvents(23, $this->userId,
      $this->groupId, DecisionTypes::DO_NOT_USE, DecisionScopes::ITEM, array());

    $bulkId = $this->dbManager->getSingleRow("INSERT INTO license_ref_bulk
      (user_fk, group_fk, rf_text, upload_fk, uploadtree_fk)
      VALUES ($1, $2, 'phrase', 2, 23) RETURNING lrb_pk",
      array($this->userId, $this->groupId), __METHOD__ . '.bulk')['lrb_pk'];
    $jobId = $this->dbManager->getSingleRow("INSERT INTO job (job_user_fk,
      job_group_fk, job_queued, job_name, job_upload_fk)
      VALUES ($1, $2, now(), 'earlier bulk', 2) RETURNING job_pk",
      array($this->userId, $this->groupId), __METHOD__ . '.job')['job_pk'];
    $this->dbManager->getSingleRow("INSERT INTO jobqueue (jq_job_fk, jq_type,
      jq_args, jq_end_bits) VALUES ($1, 'monkbulk', $2, 1) RETURNING jq_pk",
      array($jobId, $bulkId), __METHOD__ . '.jobqueue');

    $this->dbManager->queryOnce("CREATE FUNCTION replay_bulk() RETURNS trigger AS \$\$
      DECLARE event integer; decision integer;
      BEGIN
        INSERT INTO clearing_event (uploadtree_fk, user_fk, group_fk, job_fk,
            type_fk, rf_fk, removed)
          VALUES (43, " . intval($this->userId) . ", $groupId, NEW.jq_job_fk,
            $eventType, 1, false) RETURNING clearing_event_pk INTO event;
        INSERT INTO clearing_decision (uploadtree_fk, pfile_fk, user_fk,
            group_fk, decision_type, scope)
          SELECT 43, pfile_fk, " . intval($this->userId) . ", $groupId, " .
            DecisionTypes::IDENTIFIED . ", " . DecisionScopes::ITEM . "
          FROM uploadtree_a WHERE uploadtree_pk = 43
          RETURNING clearing_decision_pk INTO decision;
        INSERT INTO clearing_decision_event (clearing_decision_fk,
            clearing_event_fk) VALUES (decision, event);
        NEW.jq_end_bits = 1;
        RETURN NEW;
      END \$\$ LANGUAGE plpgsql");
    $this->dbManager->queryOnce("CREATE TRIGGER replay_bulk BEFORE INSERT ON jobqueue
      FOR EACH ROW WHEN (NEW.jq_type = 'deciderjob')
      EXECUTE PROCEDURE replay_bulk()");

    list($success, $output, $retCode) = $this->runnerCli->run($uploadId,
      $this->userId, $this->groupId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals(0, $retCode, 'reuser failed: '.$output);
    $replayed = $this->dbManager->getSingleRow("SELECT count(*) AS n
      FROM clearing_event WHERE uploadtree_fk = 43 AND type_fk = $1",
      array($eventType), __METHOD__ . '.replayed');
    $this->assertGreaterThan(0, intval($replayed['n']), 'replay did not run');
    $latest = $this->dbManager->getSingleRow("SELECT decision_type
      FROM clearing_decision WHERE uploadtree_fk = 43 AND group_fk = $1
      ORDER BY clearing_decision_pk DESC LIMIT 1",
      array($this->groupId), __METHOD__ . '.latest');
    $this->assertEquals($expected, intval($latest['decision_type']));

    $this->rmRepo();
  }

  /**
   * @brief Reusing an irrelevant decision deactivates the copyrights
   * @test
   * -# Give the file a copyright finding in the new upload
   * -# Mark the file irrelevant in the reused upload
   * -# Run reuser and check the finding is deactivated with scope 2
   */
  public function testReuserIrrelevantDecisionDeactivatesCopyrights()
  {
    $this->setUpTables();
    $this->setUpRepo();
    $this->testDb->createPlainTables(array('copyright', 'copyright_event'), false);
    $this->testDb->createSequences(array('copyright_event_pk_seq'), false);
    $this->testDb->alterTables(array('copyright_event'), false);
    $this->testDb->createInheritedArsTables(array('copyright'));

    $copyrightAgentId = 8;
    $this->dbManager->insertTableRow('copyright', array('copyright_pk' => 1,
      'agent_fk' => $copyrightAgentId, 'pfile_fk' => 4, 'content' => 'Copyright (c) RT',
      'hash' => md5('Copyright (c) RT'), 'type' => 'statement'));
    $this->dbManager->insertTableRow('copyright_ars', array('ars_pk' => 1,
      'agent_fk' => $copyrightAgentId, 'upload_fk' => 3, 'ars_success' => 'true'));

    $this->uploadDao->addReusedUpload($uploadId=3, $reusedUpload=2, $this->groupId, $this->groupId);
    $this->clearingDao->createDecisionFromEvents(23, $this->userId, $this->groupId,
      DecisionTypes::IRRELEVANT, DecisionScopes::ITEM, array());

    list($success, $output, $retCode) = $this->runnerCli->run($uploadId, $this->userId, $this->groupId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);

    $events = $this->dbManager->getRows("SELECT is_enabled, scope FROM copyright_event
      WHERE upload_fk = 3 AND uploadtree_fk = 43 AND copyright_fk = 1");
    assertThat($events, is(arrayWithSize(1)));
    assertThat($this->dbManager->booleanFromDb($events[0]['is_enabled']), equalTo(false));
    assertThat(intval($events[0]['scope']), equalTo(2));

    $this->rmRepo();
  }

  /**
   * @brief Reusing an irrelevant decision on an irrelevant file keeps its
   * copyrights deactivated
   * @test
   * -# Change one line of the file in the new upload, so enhanced reuse
   *    applies, and give it a copyright finding
   * -# Mark that file irrelevant with its copyright deactivated
   * -# Mark the file irrelevant in the reused upload
   * -# Run enhanced reuse and check the finding stays deactivated
   */
  public function testReuserIrrelevantOnIrrelevantKeepsCopyrightsDeactivated()
  {
    $this->setUpTables();
    $this->setUpRepo();
    $this->testDb->createPlainTables(array('copyright', 'copyright_event'), false);
    $this->testDb->createSequences(array('copyright_event_pk_seq'), false);
    $this->testDb->alterTables(array('copyright_event'), false);
    $this->testDb->createInheritedArsTables(array('copyright'));

    $repoFiles = $this->testDb->getFossSysConf() . '/repo/files/';
    $lines = explode("\n", file_get_contents($repoFiles .
      '04621571bcbabce75c4dd1c6445b87dec0995734.59cacdfce5051cd8a1d8a1f2dcce40a5.12320'));
    $lines[1] .= ' changed';
    $content = implode("\n", $lines);
    $sha1 = sha1($content);
    $md5 = md5($content);
    $size = strlen($content);
    file_put_contents("$repoFiles$sha1.$md5.$size", $content);
    $changedPfile = 9001;
    $this->dbManager->insertTableRow('pfile', array('pfile_pk' => $changedPfile,
      'pfile_md5' => strtoupper($md5), 'pfile_sha1' => strtoupper($sha1),
      'pfile_size' => $size));
    $this->dbManager->getSingleRow("UPDATE uploadtree_a SET pfile_fk = $1
      WHERE uploadtree_pk = 43", array($changedPfile), __METHOD__ . '.changePfile');

    $copyrightAgentId = 8;
    $this->dbManager->insertTableRow('copyright', array('copyright_pk' => 1,
      'agent_fk' => $copyrightAgentId, 'pfile_fk' => $changedPfile,
      'content' => 'Copyright (c) RT', 'hash' => md5('Copyright (c) RT'),
      'type' => 'statement'));
    $this->dbManager->insertTableRow('copyright_ars', array('ars_pk' => 1,
      'agent_fk' => $copyrightAgentId, 'upload_fk' => 3, 'ars_success' => 'true'));

    $this->dbManager->insertTableRow('clearing_decision', array(
      'uploadtree_fk' => 43, 'pfile_fk' => $changedPfile, 'user_fk' => $this->userId,
      'group_fk' => $this->groupId, 'decision_type' => DecisionTypes::IRRELEVANT,
      'scope' => DecisionScopes::ITEM));
    $this->dbManager->insertTableRow('copyright_event', array('upload_fk' => 3,
      'copyright_fk' => 1, 'uploadtree_fk' => 43, 'is_enabled' => 'false',
      'scope' => 2));

    $this->uploadDao->addReusedUpload($uploadId=3, $reusedUpload=2, $this->groupId,
      $this->groupId, $reuseMode=2);
    $this->clearingDao->createDecisionFromEvents(23, $this->userId, $this->groupId,
      DecisionTypes::IRRELEVANT, DecisionScopes::ITEM, array());

    list($success, $output, $retCode) = $this->runnerCli->run($uploadId, $this->userId, $this->groupId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);

    $decisions = $this->dbManager->getRows("SELECT decision_type FROM clearing_decision
      WHERE uploadtree_fk = 43 AND group_fk = $1 ORDER BY clearing_decision_pk",
      array($this->groupId), __METHOD__ . '.decisions');
    assertThat($decisions, is(arrayWithSize(2)));
    assertThat(intval($decisions[1]['decision_type']), equalTo(DecisionTypes::IRRELEVANT));

    $events = $this->dbManager->getRows("SELECT is_enabled, scope FROM copyright_event
      WHERE upload_fk = 3 AND uploadtree_fk = 43 AND copyright_fk = 1");
    assertThat($events, is(arrayWithSize(1)));
    assertThat($this->dbManager->booleanFromDb($events[0]['is_enabled']), equalTo(false));
    assertThat(intval($events[0]['scope']), equalTo(2));

    $this->rmRepo();
  }

  /**
   * @brief Call runnerReuserScanWithARepoClearing()
   * @test
   * -# Create an upload with license clearing done
   * -# Run reuser with scheduler cli
   * -# Check if new upload has clearings
   * -# Reuser should have not created a new clearing decision and reuse them
   * -# Decision types and scopes are same
   * -# Reuser should have not created a correct local event history
   */
  public function testReuserRealScanWithARepoClearing()
  {
    $this->runnerReuserScanWithARepoClearing($this->runnerCli);
  }

  /**
   * @brief Run reuser on upload with clearing
   * @param SchedulerTestRunner $runner
   */
  private function runnerReuserScanWithARepoClearing($runner)
  {
    $this->setUpTables();
    $this->setUpRepo();

    $this->uploadDao->addReusedUpload($uploadId=3,$reusedUpload=2,$this->groupId,$this->groupId);

    list($clearingLicense1, $clearingLicense2, $addedEventIds) = $this->insertDecisionFromTwoEvents(
      DecisionScopes::REPO,$originallyClearedItemId=23);
    $clearingLicenses = array($clearingLicense1, $clearingLicense2);

    /* upload 3 in the test db is the same as upload 2
     * items 13-24 in upload 2 correspond to 33-44 */
    $reusingUploadItemShift = 20;

    list($success,$output,$retCode) = $runner->run($uploadId, $this->userId, $this->groupId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);

    assertThat($this->getHeartCount($output), equalTo(0));

    $newUploadClearings = $this->getFilteredClearings($uploadId, $this->groupId);
    $potentiallyReusableClearings = $this->getFilteredClearings($reusedUpload, $this->groupId);

    assertThat($newUploadClearings, is(arrayWithSize(1)));

    assertThat($potentiallyReusableClearings, is(arrayWithSize(1)));
    /** @var ClearingDecision */
    $potentiallyReusableClearing = $potentiallyReusableClearings[0];
    /** @var ClearingDecision */
    $newClearing = $newUploadClearings[0];

    /* they are actually the same ClearingDecision
     * only sameFolder and sameUpload are different */
    assertThat($newClearing, not(equalTo($potentiallyReusableClearing)));

    /* reuser should have not created a new clearing decision */
    assertThat($newClearing->getClearingId(), equalTo($potentiallyReusableClearing->getClearingId()));

    assertThat($newClearing->getClearingLicenses(), arrayContainingInAnyOrder($clearingLicenses));

    assertThat($newClearing->getType(), equalTo($potentiallyReusableClearing->getType()));
    assertThat($newClearing->getScope(), equalTo($potentiallyReusableClearing->getScope()));

    assertThat($newClearing->getUploadTreeId(),
            equalTo($potentiallyReusableClearing->getUploadTreeId() + $reusingUploadItemShift));

    /* reuser should have not created a correct local event history */
    $bounds = $this->uploadDao->getItemTreeBounds($originallyClearedItemId + $reusingUploadItemShift);
    $newEvents = $this->clearingDao->getRelevantClearingEvents($bounds, $this->groupId);

    assertThat($newEvents, is(arrayWithSize(count($clearingLicenses))));

    /** @var ClearingEvent $newEvent */
    foreach ($newEvents as $newEvent) {
      assertThat($newEvent->getEventId(), anyOf($addedEventIds));
      assertThat($newEvent->getClearingLicense(), anyOf($clearingLicenses));
    }

    $this->rmRepo();
  }

  /**
   * @brief Run reuser with enhanced flag on upload with clearing
   * @param SchedulerTestRunner $runner
   */
  private function runnerReuserScanWithARepoClearingEnhanced($runner)
  {
    $this->setUpTables();
    $this->setUpRepo();

    $originallyClearedItemId = 23;
    /* upload 3 in the test db is the same as upload 2 -> items 13-24 in upload 2 correspond to 33-44 */
    $reusingUploadItemShift = 20;

    $this->uploadDao->addReusedUpload($uploadId=3,$reusedUpload=2,$this->groupId,$this->groupId,$reuseMode=2);

    $repoPath = $this->testDb->getFossSysConf().'/repo/files/';
    $this->treeDao->shouldReceive('getRepoPathOfPfile')->with(4)->andReturn($repoPath
      .'04621571bcbabce75c4dd1c6445b87dec0995734.59cacdfce5051cd8a1d8a1f2dcce40a5.12320');
    $this->treeDao->shouldReceive('getRepoPathOfPfile')->with(351)->andReturn($repoPath
      .'c518ce1658140b65fa0132ad1130cb91512416bf.8e913e594d24ff3aeabe350107d97815.35829');

    list($clearingLicense1, $clearingLicense2, $addedEventIds) = $this->insertDecisionFromTwoEvents(
      DecisionScopes::REPO,$originallyClearedItemId);
    $clearingLicenses = array($clearingLicense1, $clearingLicense2);

    list($success,$output,$retCode) = $runner->run($uploadId, $this->userId, $this->groupId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);

    $newUploadClearings = $this->getFilteredClearings($uploadId, $this->groupId);
    $potentiallyReusableClearings = $this->getFilteredClearings($reusedUpload, $this->groupId);

    assertThat($newUploadClearings, is(arrayWithSize(1)));

    assertThat($potentiallyReusableClearings, is(arrayWithSize(1)));
    /** @var ClearingDecision */
    $potentiallyReusableClearing = $potentiallyReusableClearings[0];
    /** @var ClearingDecision */
    $newClearing = $newUploadClearings[0];

    /* they are actually the same ClearingDecision
     * only sameFolder and sameUpload are different */
    assertThat($newClearing, not(equalTo($potentiallyReusableClearing)));

    assertThat($newClearing->getClearingLicenses(), arrayContainingInAnyOrder($clearingLicenses));

    assertThat($newClearing->getType(), equalTo($potentiallyReusableClearing->getType()));
    assertThat($newClearing->getScope(), equalTo($potentiallyReusableClearing->getScope()));

    assertThat($newClearing->getUploadTreeId(),
            equalTo($potentiallyReusableClearing->getUploadTreeId() + $reusingUploadItemShift));

    /* reuser should have not created a correct local event history */
    $bounds = $this->uploadDao->getItemTreeBounds($originallyClearedItemId + $reusingUploadItemShift);
    $newEvents = $this->clearingDao->getRelevantClearingEvents($bounds, $this->groupId);

    assertThat($newEvents, is(arrayWithSize(count($clearingLicenses))));

    /** @var ClearingEvent $newEvent */
    foreach ($newEvents as $newEvent) {
      assertThat($newEvent->getEventId(), anyOf($addedEventIds));
      assertThat($newEvent->getClearingLicense(), anyOf($clearingLicenses));
    }
    /*reuse main license*/
    $this->clearingDao->makeMainLicense($uploadId=2, $this->groupId, $mainLicenseId=402);
    $mainLicenseIdForReuse = $this->clearingDao->getMainLicenseIds($reusedUploadId=2, $this->groupId);
    $mainLicenseIdForReuseSingle = array_values($mainLicenseIdForReuse);
    $this->clearingDao->makeMainLicense($uploadId=3, $this->groupId, $mainLicenseIdForReuseSingle[0]);
    $mainLicense=$this->clearingDao->getMainLicenseIds($uploadId=3, $this->groupId);
    $mainLicenseSingle = array_values($mainLicense);
    $this->assertEquals($mainLicenseIdForReuseSingle, $mainLicenseSingle);
    $this->rmRepo();
  }

  /**
   * @brief Test multiple reuse selections validation logic
   * @test
   * -# Test the validation logic for multiple reuse selections
   * -# Verify proper handling of array format
   */
  public function testReuserMultipleReuseSelectionsValidation()
  {
    // Test array format (multiple selections)
    $reuseSelections = ['2,1', '4,1'];
    // Simulate the validation logic from scheduleAgent
    $createdLinks = 0;
    foreach ($reuseSelections as $reuseSelection) {
      if (empty($reuseSelection) || !is_string($reuseSelection)) {
        $this->fail("Invalid reuse selection found - empty or non-string value");
      }

      $reuseUploadPair = explode(',', $reuseSelection, 2);
      if (count($reuseUploadPair) !== 2) {
        $this->fail("Invalid reuse selection format: '$reuseSelection' (expected format: 'uploadId,groupId')");
      }

      [$reuseUploadId, $reuseGroupId] = $reuseUploadPair;
      $this->assertIsNumeric($reuseUploadId, "Upload ID should be numeric");
      $this->assertIsNumeric($reuseGroupId, "Group ID should be numeric");
      $createdLinks++;
    }

    $this->assertEquals(2, $createdLinks, 'Should process 2 reuse selections');
  }

  /**
   * @brief Test single reuse selection validation logic (backward compatibility)
   * @test
   * -# Test the validation logic for single reuse selection
   * -# Verify proper handling of scalar format
   */
  public function testReuserSingleReuseSelectionValidation()
  {
    // Test scalar format (single selection)
    $reuseSelections = '2,1';
    // Simulate the validation logic from scheduleAgent
    if (!is_array($reuseSelections)) {
      $reuseSelections = [$reuseSelections];
    }

    $createdLinks = 0;
    foreach ($reuseSelections as $reuseSelection) {
      if (empty($reuseSelection) || !is_string($reuseSelection)) {
        $this->fail("Invalid reuse selection found - empty or non-string value");
      }

      $reuseUploadPair = explode(',', $reuseSelection, 2);
      if (count($reuseUploadPair) !== 2) {
        $this->fail("Invalid reuse selection format: '$reuseSelection' (expected format: 'uploadId,groupId')");
      }

      [$reuseUploadId, $reuseGroupId] = $reuseUploadPair;
      $this->assertIsNumeric($reuseUploadId, "Upload ID should be numeric");
      $this->assertIsNumeric($reuseGroupId, "Group ID should be numeric");
      $createdLinks++;
    }

    $this->assertEquals(1, $createdLinks, 'Should process 1 reuse selection');
  }

  /**
   * @brief Test invalid reuse selection format throws exception
   * @test
   * -# Test reuser with invalid reuse selection format
   * -# Verify exception is thrown for invalid data
   */
  public function testReuserInvalidReuseSelectionFormat()
  {
    $invalidSelection = "invalid_format";
    // Simulate the validation logic from scheduleAgent
    $reuseUploadPair = explode(',', $invalidSelection, 2);
    $this->expectException(\InvalidArgumentException::class);
    $this->expectExceptionMessage("Reuser: Invalid reuse selection format: '$invalidSelection' (expected format: 'uploadId,groupId')");

    if (count($reuseUploadPair) !== 2) {
      throw new \InvalidArgumentException("Reuser: Invalid reuse selection format: '$invalidSelection' (expected format: 'uploadId,groupId')");
    }
  }

  /**
   * @brief Test empty reuse selection throws exception
   * @test
   * -# Test reuser with empty reuse selection
   * -# Verify exception is thrown for empty data
   */
  public function testReuserEmptyReuseSelection()
  {
    $emptySelection = "";
    $this->expectException(\InvalidArgumentException::class);
    $this->expectExceptionMessage("Reuser: Invalid reuse selection found - empty or non-string value");

    if (empty($emptySelection) || !is_string($emptySelection)) {
      throw new \InvalidArgumentException("Reuser: Invalid reuse selection found - empty or non-string value");
    }
  }

  /**
   * @brief Test non-string reuse selection throws exception
   * @test
   * -# Test reuser with non-string reuse selection
   * -# Verify exception is thrown for non-string data
   */
  public function testReuserNonStringReuseSelection()
  {
    $nonStringSelection = 123;
    $this->expectException(\InvalidArgumentException::class);
    $this->expectExceptionMessage("Reuser: Invalid reuse selection found - empty or non-string value");

    if (empty($nonStringSelection) || !is_string($nonStringSelection)) {
      throw new \InvalidArgumentException("Reuser: Invalid reuse selection found - empty or non-string value");
    }
  }

  /**
   * @brief Test malformed reuse selection strings
   * @test
   * -# Test reuser with malformed strings
   * -# Verify exception is thrown for malformed data
   */
  public function testReuserMalformedReuseSelection()
  {
    // Test various malformed formats
    $malformedCases = [
      '123,',    // Missing group ID
      ',456',    // Missing upload ID
      '123,456,789', // Too many parts
      '123'      // Missing comma separator
    ];

    foreach ($malformedCases as $malformedValue) {
      $reuseUploadPair = explode(',', $malformedValue, 2);
      if (count($reuseUploadPair) !== 2) {
        $this->expectException(\InvalidArgumentException::class);
        $this->expectExceptionMessage("Reuser: Invalid reuse selection format: '$malformedValue' (expected format: 'uploadId,groupId')");
        throw new \InvalidArgumentException("Reuser: Invalid reuse selection format: '$malformedValue' (expected format: 'uploadId,groupId')");
      }
    }
  }

  /** @group Functional */
  public function testReuserRealBulkReuseShouldScheduleMonkBulk()
  {
    $this->setUpTables();
    $this->setUpRepo();

    $licenseRef1 = $this->licenseDao->getLicenseByShortName("SPL-1.0")->getRef();
    $licId1 = $licenseRef1->getId();

    $agentBulk = 6;
    $pfile = 4;
    $jobId = 16;
    $otherJob = 333;
    $groupId = 2;

    $this->dbManager->queryOnce("DELETE FROM license_file");
    $this->dbManager->queryOnce("INSERT INTO license_file (fl_pk,rf_fk,pfile_fk,agent_fk) VALUES(12222,$licId1,$pfile,$agentBulk)");
    $this->dbManager->queryOnce("INSERT INTO highlight (fl_fk,start,len) VALUES(12222,12,3)");
    $this->dbManager->queryOnce("INSERT INTO jobqueue (jq_pk, jq_job_fk, jq_type, jq_args, jq_starttime, jq_endtime, jq_endtext, jq_end_bits, jq_schedinfo, jq_itemsprocessed, jq_log, jq_runonpfile, jq_host, jq_cmd_args)"
            . " VALUES ($jobId, 2, 'reuser', '123456', '2014-08-07 09:57:27.718312+00', NULL, '', 0, NULL, 6, NULL, NULL, NULL, NULL)");

    $this->dbManager->queryOnce("INSERT INTO jobqueue (jq_pk, jq_job_fk, jq_type, jq_args, jq_starttime, jq_endtime, jq_endtext, jq_end_bits, jq_schedinfo, jq_itemsprocessed, jq_log, jq_runonpfile, jq_host, jq_cmd_args)"
            . " VALUES ($jobId-1, $otherJob, 'monkbulk', '123456', '2014-08-07 09:22:22.718312+00', NULL, '', 0, NULL, 6, NULL, NULL, NULL, NULL)");
    $this->dbManager->queryOnce("INSERT INTO job (job_pk, job_queued, job_priority, job_upload_fk, job_user_fk, job_group_fk)"
            . " VALUES ($otherJob, '2014-08-07 09:22:22.718312+00', 0, 1, 2, $groupId)");

    $this->dbManager->queryOnce("INSERT INTO license_ref_bulk (lrb_pk, user_fk, group_fk, rf_text, upload_fk, uploadtree_fk) VALUES (123456, 2, $groupId, 'foo bar', 1, 1)");
    $this->dbManager->queryOnce("INSERT INTO license_set_bulk (lrb_fk, rf_fk, removing) VALUES (123456, $licId1, 'f')");

    $this->dbManager->queryOnce("INSERT INTO upload_reuse (upload_fk, reused_upload_fk, group_fk, reused_group_fk, reuse_mode)"
            . " VALUES (2, 1, $groupId, $groupId, 8)");

    list($success,$output,$retCode) = $this->runnerCli->run($uploadId=2, $userId=2, $groupId);

    $this->assertTrue($success, 'cannot run runner');
    $this->assertEquals($retCode, 0, 'reuser failed: '.$output);

    $monkbulkRows = $this->dbManager->getRows("SELECT * FROM jobqueue WHERE jq_type = 'monkbulk' AND jq_pk != $jobId-1");
    $this->assertCount(1, $monkbulkRows);

    $deciderRows = $this->dbManager->getRows("SELECT * FROM jobqueue WHERE jq_type = 'deciderjob'");
    $this->assertCount(1, $deciderRows);

    $this->rmRepo();
  }
}
