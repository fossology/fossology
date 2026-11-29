<?php
/*
 SPDX-FileCopyrightText: © 2026 Ananya Singh <ananya.singh@siemens-healthineers.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @dir
 * @brief Source for Unified report Markdown agent
 * @file
 * @brief Source for Unified report Markdown agent
 * @page unifiedreportmarkdown Unified report Markdown agent
 * @tableofcontents
 * @section unifiedreportmarkdownabout About Unified report Markdown agent
 * Generates the unified clearing report as a GitHub flavoured Markdown (`.md`)
 * file. It collects the same data as the @ref unifiedreport agent and follows
 * the same section order and the same "Report Conf" section settings.
 *
 * @section unifiedreportmarkdownactions Supported actions
 * Currently, the agent does not support CLI commands and reads only from
 * scheduler.
 *
 * @section unifiedreportmarkdownsource Agent source
 *   - @link src/unifiedreportmarkdown/agent @endlink
 *   - @link src/unifiedreportmarkdown/ui @endlink
 *   - Unit test cases \link src/unifiedreportmarkdown/agent_tests/Unit @endlink
 */

/**
 * @var string REPORT_AGENT_NAME
 * Agent name
 */
define("REPORT_AGENT_NAME", "unifiedreportmarkdown");

use Fossology\Lib\Agent\Agent;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Dao\UserDao;
use Fossology\Lib\Report\BulkMatchesGetter;
use Fossology\Lib\Report\LicenseClearedGetter;
use Fossology\Lib\Report\LicenseDNUGetter;
use Fossology\Lib\Report\LicenseIrrelevantGetter;
use Fossology\Lib\Report\LicenseMainGetter;
use Fossology\Lib\Report\LicenseNonFunctionalGetter;
use Fossology\Lib\Report\ObligationsGetter;
use Fossology\Lib\Report\OtherGetter;
use Fossology\Lib\Report\ReportUtils;
use Fossology\Lib\Report\XpClearedGetter;
use Fossology\UnifiedReportMarkdown\MarkdownReportWriter;

include_once(__DIR__ . "/version.php");
include_once(__DIR__ . "/MarkdownReportWriter.php");

/**
 * @class UnifiedReportMarkdown
 * @brief Generates unified report in Markdown format
 */
class UnifiedReportMarkdown extends Agent
{
  /** @var LicenseClearedGetter $licenseClearedGetter */
  private $licenseClearedGetter;

  /** @var LicenseMainGetter $licenseMainGetter */
  private $licenseMainGetter;

  /** @var XpClearedGetter $cpClearedGetter */
  private $cpClearedGetter;

  /** @var XpClearedGetter $ipraClearedGetter */
  private $ipraClearedGetter;

  /** @var XpClearedGetter $eccClearedGetter */
  private $eccClearedGetter;

  /** @var LicenseIrrelevantGetter $licenseIrrelevantGetter */
  private $licenseIrrelevantGetter;

  /** @var LicenseIrrelevantGetter $licenseIrrelevantCommentGetter */
  private $licenseIrrelevantCommentGetter;

  /** @var LicenseDNUGetter $licenseDNUGetter */
  private $licenseDNUGetter;

  /** @var LicenseDNUGetter $licenseDNUCommentGetter */
  private $licenseDNUCommentGetter;

  /** @var LicenseNonFunctionalGetter $licenseNonFunctionalGetter */
  private $licenseNonFunctionalGetter;

  /** @var LicenseNonFunctionalGetter $licenseNonFunctionalCommentGetter */
  private $licenseNonFunctionalCommentGetter;

  /** @var BulkMatchesGetter $bulkMatchesGetter */
  private $bulkMatchesGetter;

  /** @var ObligationsGetter $obligationsGetter */
  private $obligationsGetter;

  /** @var OtherGetter $otherGetter */
  private $otherGetter;

  /** @var ReportUtils $reportutils */
  private $reportutils;

  /** @var MarkdownReportWriter $writer */
  private $writer;

  /** @var UploadDao $uploadDao */
  private $uploadDao;

  /** @var UserDao $userDao */
  private $userDao;

  function __construct()
  {
    $this->cpClearedGetter = new XpClearedGetter("copyright", "statement");
    $this->ipraClearedGetter = new XpClearedGetter("ipra", "ipra");
    $this->eccClearedGetter = new XpClearedGetter("ecc", "ecc");
    $this->licenseClearedGetter = new LicenseClearedGetter();
    $this->licenseMainGetter = new LicenseMainGetter();
    $this->bulkMatchesGetter = new BulkMatchesGetter();
    $this->licenseIrrelevantGetter = new LicenseIrrelevantGetter();
    $this->licenseIrrelevantCommentGetter = new LicenseIrrelevantGetter(false);
    $this->licenseDNUGetter = new LicenseDNUGetter();
    $this->licenseDNUCommentGetter = new LicenseDNUGetter(false);
    $this->licenseNonFunctionalGetter = new LicenseNonFunctionalGetter();
    $this->licenseNonFunctionalCommentGetter = new LicenseNonFunctionalGetter(false);
    $this->otherGetter = new OtherGetter();
    $this->obligationsGetter = new ObligationsGetter();
    $this->reportutils = new ReportUtils();
    $this->writer = new MarkdownReportWriter();

    parent::__construct(REPORT_AGENT_NAME, AGENT_VERSION, AGENT_REV);

    $this->uploadDao = $this->container->get("dao.upload");
    $this->userDao = $this->container->get("dao.user");
  }

  /**
   * @copydoc Fossology::Lib::Agent::Agent::processUploadId()
   * @see Fossology::Lib::Agent::Agent::processUploadId()
   */
  function processUploadId($uploadId)
  {
    $groupId = $this->groupId;

    $this->heartbeat(0);

    $licenses = $this->licenseClearedGetter->getCleared($uploadId, $this, $groupId, true, "license", false);
    $licensesMain = $this->licenseMainGetter->getCleared($uploadId, $this, $groupId, true, null, false);
    $licensesHist = $this->licenseClearedGetter->getLicenseHistogramForReport($uploadId, $groupId);
    $bulkLicenses = $this->bulkMatchesGetter->getCleared($uploadId, $this, $groupId, true, null, false);

    $this->licenseClearedGetter->setOnlyAcknowledgements(true);
    $licenseAcknowledgements = $this->licenseClearedGetter->getCleared($uploadId, $this, $groupId, true, "license", false);

    $this->licenseClearedGetter->setOnlyComments(true);
    $licenseComments = $this->licenseClearedGetter->getCleared($uploadId, $this, $groupId, true, null, false);

    $licensesIrre = $this->licenseIrrelevantGetter->getCleared($uploadId, $this, $groupId, true, null, false);
    $licensesIrreComment = $this->licenseIrrelevantCommentGetter->getCleared($uploadId, $this, $groupId, true, null, false);
    $licensesDNU = $this->licenseDNUGetter->getCleared($uploadId, $this, $groupId, true, null, false);
    $licensesDNUComment = $this->licenseDNUCommentGetter->getCleared($uploadId, $this, $groupId, true, null, false);
    $licensesNonFunctional = $this->licenseNonFunctionalGetter->getCleared($uploadId, $this, $groupId, true, null, false);
    $licensesNonFunctionalComment = $this->licenseNonFunctionalCommentGetter->getCleared($uploadId, $this, $groupId, true, null, false);

    // "copyright" mode splits scanner and user findings, the writer needs both for ECC and IPRA too
    $copyrights = $this->cpClearedGetter->getCleared($uploadId, $this, $groupId, true, "copyright", true);
    $ecc = $this->eccClearedGetter->getCleared($uploadId, $this, $groupId, true, "copyright", true);
    $ipra = $this->ipraClearedGetter->getCleared($uploadId, $this, $groupId, true, "copyright", true);

    $contents = array(
      "licenses" => $licenses,
      "bulkLicenses" => $bulkLicenses,
      "licenseAcknowledgements" => $licenseAcknowledgements,
      "licenseComments" => $licenseComments,
      "copyrights" => $copyrights,
      "ecc" => $ecc,
      "ipra" => $ipra,
      "licensesIrre" => $licensesIrre,
      "licensesIrreComment" => $licensesIrreComment,
      "licensesDNU" => $licensesDNU,
      "licensesDNUComment" => $licensesDNUComment,
      "licensesNonFunctional" => $licensesNonFunctional,
      "licensesNonFunctionalComment" => $licensesNonFunctionalComment,
      "licensesMain" => $licensesMain,
      "licensesHist" => $licensesHist
    );

    $this->writeReport($contents, $uploadId, $groupId, $this->userId);
    $this->heartbeat(1);
    return true;
  }

  /**
   * @brief Render the Markdown report and save it in the repository
   * @param array $contents Data collected from report getters
   * @param int $uploadId
   * @param int $groupId
   * @param int $userId
   */
  private function writeReport($contents, $uploadId, $groupId, $userId)
  {
    global $SysConf;

    $packageName = $this->uploadDao->getUpload($uploadId)->getFilename();
    $reportInfo = $this->otherGetter->getReportData($uploadId);

    $jobInfo = $this->dbManager->getSingleRow("SELECT extract(epoch FROM jq_starttime) "
              ." AS ts, jq_cmd_args FROM jobqueue WHERE jq_job_fk=$1", array($this->jobId));
    $packageUri = "";
    if (!empty($jobInfo['jq_cmd_args'])) {
      $packageUri = trim($jobInfo['jq_cmd_args']);
      $packageUri = preg_replace("/api\/.*/i", "", $packageUri); // Remove api/v1/report
      $packageUri .= "?mod=showjobs&upload=" . $uploadId;
    }

    list($obligations, $whiteLists) = $this->obligationsGetter->getObligations($contents['licenses']['statements'],
      $contents['licensesMain']['statements'], $uploadId, $groupId);

    list($contents['licensesMain']['statements'], $contents['licenses']['statements']) = $this->licenseClearedGetter->updateIdentifiedGlobalLicenses($contents['licensesMain']['statements'], $contents['licenses']['statements']);

    $assignedToUserId = $this->uploadDao->getAssignee($uploadId, $groupId);
    $assignedToUserName = ($assignedToUserId != 1) ? $this->userDao->getUserName($assignedToUserId) : "";

    if (!empty($reportInfo['ri_unifiedcolumns'])) {
      $unifiedColumns = (array) json_decode($reportInfo['ri_unifiedcolumns'], true);
    } else {
      $unifiedColumns = UploadDao::UNIFIED_REPORT_HEADINGS;
    }

    $configuration = array();
    foreach (array('ReportHeaderText', 'CommonObligation', 'AdditionalObligation', 'ObligationAndRisk') as $key) {
      $configuration[$key] = array_key_exists($key, $SysConf['SYSCONFIG']) ? $SysConf['SYSCONFIG'][$key] : '';
    }

    $markdown = $this->writer->render(array(
      'timestamp' => (int) $jobInfo['ts'],
      'userName' => $this->userDao->getUserName($userId),
      'groupName' => $this->userDao->getGroupNameById($groupId),
      'packageName' => $packageName,
      'packageUri' => $packageUri,
      'assignedToUserName' => $assignedToUserName,
      'hashes' => $this->uploadDao->getUploadHashes($uploadId),
      'reportInfo' => $reportInfo,
      'unifiedColumns' => $unifiedColumns,
      'contents' => $contents,
      'obligations' => $obligations,
      'whiteLists' => $whiteLists,
      'configuration' => $configuration,
      'build' => $SysConf['BUILD']
    ));

    //replace '(',')',' ' with '_' to avoid conflict while creating report.
    $packageName = str_replace(array('(', ' ', ')'), '_', $packageName);

    $fileBase = $SysConf["FOSSOLOGY"]["path"]."/report/";
    if (!is_dir($fileBase)) {
      mkdir($fileBase, 0777, true);
    }
    umask(0022);
    $fileName = $fileBase. "Clearing_Report_".$packageName.".md";
    if (file_put_contents($fileName, $markdown) === false) {
      throw new \Exception("Cannot write report file $fileName");
    }

    $this->reportutils->updateOrInsertReportgenEntry($uploadId, $this->jobId, $fileName);
  }
}

$agent = new UnifiedReportMarkdown();
$agent->scheduler_connect();
$agent->run_scheduler_event_loop();
$agent->scheduler_disconnect(0);
