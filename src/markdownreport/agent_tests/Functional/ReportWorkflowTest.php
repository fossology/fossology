<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors
 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\MarkdownReport\Test;

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Test\Reflectory;
use Fossology\Lib\Test\TestInstaller;
use Fossology\Lib\Test\TestPgDb;
use Fossology\UI\Api\Controllers\ReportController;
use Fossology\UI\Api\Helper\ResponseHelper;
use Fossology\UI\Api\Models\ApiVersion;
use Mockery as M;
use Slim\Psr7\Factory\ServerRequestFactory;
use Symfony\Component\HttpFoundation\Request;
use Symfony\Component\HttpFoundation\Response;
use Symfony\Component\Process\Process;

/**
 * @group Functional
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class ReportWorkflowTest extends \PHPUnit\Framework\TestCase
{
  private $testDb;
  private $dbManager;
  private $installer;
  private $sysConf;
  private $schedulerSocket;
  private $testHome;
  private $savedEnvironment = array();

  protected function setUp(): void
  {
    $sourceRoot = dirname(__DIR__, 3);
    $buildRoot = getenv('FOSS_REPORT_TEST_BUILD_DIR') ?: dirname($sourceRoot) . '/build';
    foreach (array('markdownreport', 'unifiedreport', 'clixml') as $agent) {
      $this->assertFileExists($buildRoot . '/src/' . $agent . '/agent/gen/version.php',
        'Build markdownreport_version, unifiedreport_version and clixml_version before this test.');
    }
    $this->testHome = sys_get_temp_dir() . '/markdownreport-home-' . bin2hex(random_bytes(6));
    mkdir($this->testHome, 0700);
    foreach (array('HOME', 'PGPASSFILE', 'PGCONNECT_TIMEOUT') as $name) {
      $this->savedEnvironment[$name] = getenv($name);
    }
    putenv('HOME=' . $this->testHome);
    putenv('PGCONNECT_TIMEOUT=5');
    $this->testDb = new TestPgDb('mdworkflow' . getmypid());
    $this->dbManager = $this->testDb->getDbManager();
    $this->sysConf = $this->testDb->getFossSysConf();
    $this->testDb->createSequences(array(), true);
    $this->testDb->createPlainTables(array(), true);
    $this->testDb->createInheritedTables();
    $this->testDb->createInheritedArsTables(array('copyright', 'monk', 'nomos'));
    $this->testDb->createConstraints(array('agent_pkey', 'pfile_pkey', 'upload_pkey_idx',
      'FileLicense_pkey', 'clearing_event_pkey'), false);
    $this->testDb->alterTables(array('agent', 'pfile', 'upload', 'ars_master',
      'license_ref_bulk', 'clearing_event', 'clearing_decision', 'license_file', 'highlight'), false);
    $this->testDb->insertData(array('mimetype_ars', 'pkgagent_ars', 'ununpack_ars', 'decider_ars'),
      true, $sourceRoot . '/unifiedreport/agent_tests/Functional/fo_report.sql');
    $this->testDb->resetSequenceAsMaxOf('agent_agent_pk_seq', 'agent', 'agent_pk');
    $this->installer = new TestInstaller($this->sysConf);
    $this->installer->init();
    $this->installer->cpRepo();
    foreach (array('markdownreport', 'unifiedreport', 'clixml') as $agent) {
      $agentDir = $this->sysConf . '/inst/' . $agent . '/agent';
      mkdir($agentDir, 0755, true);
      foreach (glob($sourceRoot . '/' . $agent . '/agent/*.php') as $source) {
        copy($source, $agentDir . '/' . basename($source));
      }
      $templates = $sourceRoot . '/' . $agent . '/agent/template';
      if (is_dir($templates)) {
        symlink($templates, $agentDir . '/template');
      }
      copy($buildRoot . '/src/' . $agent . '/agent/gen/version.php', $agentDir . '/version.php');
      copy($sourceRoot . '/cli/fo_wrapper.php.in', $agentDir . '/' . $agent);
      mkdir($this->sysConf . '/mods-enabled/' . $agent, 0755, true);
      copy($buildRoot . '/src/' . $agent . '/VERSION', $this->sysConf . '/mods-enabled/' . $agent . '/VERSION');
    }
  }

  protected function tearDown(): void
  {
    if ($this->schedulerSocket !== null) {
      socket_close($this->schedulerSocket);
    }
    if ($this->installer !== null) {
      $this->installer->rmRepo();
      $this->installer->clear();
    }
    try {
      if ($this->testDb !== null) {
        $this->testDb->fullDestruct();
      }
    } finally {
      foreach ($this->savedEnvironment as $name => $value) {
        putenv($name . ($value === false ? '' : '=' . $value));
      }
      if ($this->testHome !== null) {
        if (is_file($this->testHome . '/.pgpass')) {
          unlink($this->testHome . '/.pgpass');
        }
        rmdir($this->testHome);
      }
      M::close();
    }
  }

  private function generateReport($agent, $jobId = 7)
  {
    $process = new Process(array(PHP_BINARY, $this->sysConf . '/inst/' . $agent . '/agent/' . $agent,
      '--userID=2', '--groupID=2', '--jobId=' . $jobId, '--scheduler_start', '-c', $this->sysConf));
    $process->setInput("1\n");
    $process->setTimeout(60);
    $process->run();
    $this->assertSame(0, $process->getExitCode(), $process->getOutput() . $process->getErrorOutput());
    $row = $this->dbManager->getSingleRow('SELECT upload_fk, filepath FROM reportgen WHERE job_fk = $1',
      array($jobId));
    $this->assertNotEmpty($row, $process->getOutput() . $process->getErrorOutput());
    $this->assertSame(1, (int) $row['upload_fk']);
    $this->assertFileExists($row['filepath']);
    return $row['filepath'];
  }

  /** @dataProvider reportFormatsProvider */
  public function testActualReportGeneration($agent, $extension)
  {
    $path = $this->generateReport($agent);
    $this->assertSame($extension, pathinfo($path, PATHINFO_EXTENSION));
    if ($extension === 'docx') {
      $archive = new \ZipArchive();
      $this->assertTrue($archive->open($path));
      $document = new \DOMDocument();
      $this->assertTrue($document->loadXML($archive->getFromName('word/document.xml')));
      $content = $document->textContent;
      $archive->close();
    } elseif ($extension === 'xml') {
      $document = new \DOMDocument();
      $this->assertTrue($document->load($path));
      $content = $document->textContent;
    } else {
      $content = file_get_contents($path);
      $this->assertStringContainsString('# OSS Component Clearing report', $content);
      $this->assertStringContainsString('## Assessment Summary', $content);
      $this->assertStringContainsString('## Main Licenses', $content);
    }
    $this->assertStringContainsString('Condor', $content);
    $this->assertStringContainsString('University of Chicago', $content);
  }

  public static function reportFormatsProvider()
  {
    return array(array('markdownreport', 'md'), array('unifiedreport', 'docx'), array('clixml', 'xml'));
  }

  private function setUpWebContext()
  {
    global $container, $SysConf;
    $sourceRoot = dirname(__DIR__, 3);
    require_once $sourceRoot . '/lib/php/common.php';
    require_once $sourceRoot . '/lib/php/Plugin/FO_Plugin.php';
    $SysConf = parse_ini_file($this->sysConf . '/fossology.conf', true);
    $SysConf['auth'] = array(Auth::USER_ID => 2, Auth::GROUP_ID => 2);
    $SysConf['DIRECTORIES']['LOGDIR'] = $this->sysConf;
    $this->schedulerSocket = socket_create(AF_INET, SOCK_STREAM, SOL_TCP);
    $this->assertTrue(socket_bind($this->schedulerSocket, '127.0.0.1', 0));
    socket_getsockname($this->schedulerSocket, $address, $port);
    $SysConf['FOSSOLOGY']['address'] = $address;
    $SysConf['FOSSOLOGY']['port'] = $port;
    $session = $container->get('session');
    $session->set(Auth::USER_ID, 2);
    $session->set(Auth::GROUP_ID, 2);
    $session->set(Auth::USER_LEVEL, Auth::PERM_WRITE);
    $_SESSION = $session->all();
    $_SERVER['HTTP_HOST'] = 'localhost';
    $_SERVER['SERVER_NAME'] = 'localhost';
    $_SERVER['SERVER_PORT'] = 80;
    $_SERVER['HTTPS'] = 'off';
    $_SERVER['SCRIPT_NAME'] = '/repo/index.php';
    $_SERVER['REQUEST_URI'] = '/repo/?mod=agent_fomarkdownreport&upload=1';
    $GLOBALS['Plugins'] = array();
    $renderer = $container->get('twig.environment');
    $renderer->setCache(false);
    $renderer->getLoader()->addPath($sourceRoot . '/www/ui/template');
    $this->testDb->alterTables(array('job', 'jobqueue'), false);
    $this->testDb->resetSequenceAsMaxOf('job_job_pk_seq', 'job', 'job_pk');
    $this->testDb->resetSequenceAsMaxOf('jobqueue_jq_pk_seq', 'jobqueue', 'jq_pk');
    require_once $sourceRoot . '/adj2nest/ui/agent_adj2nest.php';
    require_once $sourceRoot . '/markdownreport/ui/agent-report.php';
    require_once $sourceRoot . '/markdownreport/ui/agent-foreport.php';
    require_once $sourceRoot . '/www/ui/ui-download.php';
    $this->assertTrue(plugin_find('download')->PostInitialize());
    require_once $sourceRoot . '/www/ui/async/AjaxShowJobs.php';
  }

  /** @dataProvider markdownPathsProvider */
  public function testMarkdownSchedulingAndDownload($path)
  {
    global $container;
    $this->setUpWebContext();
    $controller = new ReportController($container);
    if ($path === 'ui') {
      $showJobs = M::mock(\FO_Plugin::class);
      $showJobs->shouldReceive('getName')->andReturn('showjobs');
      $showJobs->shouldReceive('OutputOpen')->once();
      $showJobs->shouldReceive('getResponse')->once()->andReturnUsing(function () {
        return new Response($_GET['injectedFoot']);
      });
      register_plugin($showJobs);
      $response = Reflectory::invokeObjectsMethodnameWith(plugin_find('agent_fomarkdownreport'),
        'handle', array(Request::create('http://localhost/repo/?mod=agent_fomarkdownreport&upload=1')));
      $this->assertStringContainsString('Markdown', $response->getContent());
      $this->assertStringContainsString('mod=download', $response->getContent());
    } else {
      $version = $path === 'api-v1' ? ApiVersion::V1 : ApiVersion::V2;
      $GLOBALS['apiBasePath'] = '/repo/api/v' . $version;
      $_SERVER['REQUEST_URI'] = $GLOBALS['apiBasePath'] . '/report';
      $request = (new ServerRequestFactory())->createServerRequest('GET',
        'http://localhost' . $GLOBALS['apiBasePath'] . '/report')
        ->withAttribute(ApiVersion::ATTRIBUTE_NAME, $version);
      if ($version === ApiVersion::V1) {
        $request = $request->withHeader('uploadId', '1')->withHeader('reportFormat', 'markdownreport');
      } else {
        $request = $request->withQueryParams(array('uploadId' => 1, 'reportFormat' => 'markdownreport'));
      }
      $response = $controller->getReport($request, new ResponseHelper(), array());
      $this->assertSame(201, $response->getStatusCode());
    }
    $queue = $this->dbManager->getSingleRow("SELECT * FROM jobqueue WHERE jq_type = 'markdownreport' ORDER BY jq_pk DESC LIMIT 1",
      array(), 'markdown.workflow.queue');
    $this->assertNotEmpty($queue);
    $jobId = (int) $queue['jq_job_fk'];
    $this->assertSame('1', $queue['jq_args']);
    $this->dbManager->getSingleRow('UPDATE jobqueue SET jq_starttime = now() WHERE jq_pk = $1',
      array($queue['jq_pk']), 'markdown.workflow.start');
    $reportPath = $this->generateReport('markdownreport', $jobId);
    $content = file_get_contents($reportPath);
    $this->assertStringContainsString('## Main Licenses', $content);
    $this->assertStringContainsString('Condor', $content);
    $this->assertStringContainsString('University of Chicago', $content);
    $this->dbManager->getSingleRow('UPDATE jobqueue SET jq_endtime = now(), jq_end_bits = 2 WHERE jq_pk = $1',
      array($queue['jq_pk']), 'markdown.workflow.finish');
    $job = $this->dbManager->getSingleRow('SELECT * FROM job WHERE job_pk = $1', array($jobId), 'markdown.workflow.job');
    $queue = $this->dbManager->getSingleRow('SELECT * FROM jobqueue WHERE jq_pk = $1', array($queue['jq_pk']), 'markdown.workflow.completed');
    $jobs = plugin_find('ajaxShowJobs')->getShowJobsForEachJob(array($jobId => array(
      'job' => $job, 'jobqueue' => array($queue))), true);
    $this->assertSame('Markdown Report', $jobs[0]['job']['jobQueue'][0]['download']);
    if ($path === 'ui') {
      $download = plugin_find('download')->getReport($jobId);
      $this->assertSame($content, file_get_contents($download->getFile()->getPathname()));
      $this->assertStringContainsString('attachment', $download->headers->get('Content-Disposition'));
    } else {
      $download = $controller->downloadReport(null, new ResponseHelper(), array('id' => $jobId));
      $this->assertSame($content, (string) $download->getBody());
      $this->assertStringContainsString('attachment', $download->getHeaderLine('Content-Disposition'));
    }
  }

  public static function markdownPathsProvider()
  {
    return array(array('ui'), array('api-v1'), array('api-v2'));
  }
}