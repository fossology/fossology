<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors
 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Dao\ShowJobsDao;
use Fossology\Lib\Test\Reflectory;
use Fossology\UI\Ajax\AjaxShowJobs;
use Mockery as M;

require_once __DIR__ . '/../../../lib/php/Plugin/FO_Plugin.php';
require_once __DIR__ . '/../../../lib/php/common-plugin.php';

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class AjaxShowJobsTest extends \PHPUnit\Framework\TestCase
{
  protected function setUp(): void
  {
    $GLOBALS['SysConf'] = array('auth' => array(Auth::USER_ID => 2));
    $GLOBALS['Plugins'] = array();
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_WRITE;
    $GLOBALS['container'] = new class {
      public function get($name)
      {
        return new \stdClass();
      }
    };
    require_once __DIR__ . '/../../ui/async/AjaxShowJobs.php';
  }

  protected function tearDown(): void
  {
    M::close();
  }

  /** @dataProvider reportLabelsProvider */
  public function testReportDownloadLabel($agent, $hasArtifact, $expectedLabel)
  {
    $showJobs = (new \ReflectionClass(AjaxShowJobs::class))->newInstanceWithoutConstructor();
    $dao = M::mock(ShowJobsDao::class);
    $dao->shouldReceive('getNumItemsPerSec')->once()->andReturn(1);
    $dao->shouldReceive('isJobIdPresentInReportGen')->with(7)->once()->andReturn($hasArtifact);
    Reflectory::setObjectsProperty($showJobs, 'showJobsDao', $dao);
    $jobs = array(7 => array(
      'job' => array('job_pk' => 7, 'job_name' => 'Clearing report', 'job_user_fk' => 2),
      'jobqueue' => array(array('jq_job_fk' => 7, 'jq_type' => $agent,
        'jq_starttime' => '2026-01-01 00:00:00', 'jq_endtime' => '2026-01-01 00:00:01',
        'jq_itemsprocessed' => 1, 'jq_end_bits' => 2))
    ));

    $result = $showJobs->getShowJobsForEachJob($jobs, true);

    $this->assertSame($expectedLabel, $result[0]['job']['jobQueue'][0]['download']);
  }

  public static function reportLabelsProvider()
  {
    return array(
      array('markdownreport', true, 'Markdown Report'),
      array('unifiedreport', true, 'Unified Report'),
      array('clixml', true, 'Clixml Report'),
      array('markdownreport', false, ''),
      array('unifiedreport', false, ''),
      array('clixml', false, '')
    );
  }
}