<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\UI\Page;

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Plugin\AgentPlugin;
use Symfony\Component\HttpFoundation\Request;
use Symfony\Component\HttpFoundation\Session\Session;
use Symfony\Component\HttpFoundation\Session\Storage\MockArraySessionStorage;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-menu.php');

// Stand-ins for the job functions, so no database or scheduler is needed.
function JobAddUpload(...$args)
{
  return 12;
}

function JobAddJob(...$args)
{
  return 34;
}

function JobQueueAdd(...$args)
{
  return 56;
}

function checkedAgents()
{
  return [];
}

function AgentSchedule(...$args)
{
}

function GetRunnableJobList()
{
  return [1];
}

function Traceback_uri()
{
  return '';
}

/**
 * @class UploadExcludeFolderTest
 * @brief Test that VCS and server uploads pass the unpack options to ununpack
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class UploadExcludeFolderTest extends \PHPUnit\Framework\TestCase
{
  protected function setUp(): void
  {
    $GLOBALS['SysConf'] = [
      'SYSCONFIG' => ['UploadFromServerWhitelist' => __DIR__],
      'auth' => [Auth::USER_ID => 1, Auth::GROUP_ID => 1]
    ];
    $GLOBALS['container'] = new class {
      public function get($name)
      {
        return new \stdClass();
      }
    };
    $GLOBALS['MenuList'] = [];
    $GLOBALS['Plugins'] = [];
    require_once(__DIR__ . '/../../ui/page/UploadVcsPage.php');
    require_once(__DIR__ . '/../../ui/page/UploadSrvPage.php');
  }

  /**
   * @return array [page class, request fields, expected ununpack arguments]
   */
  public static function uploadProvider()
  {
    $vcs = ['geturl' => 'https://example.com/repo.git', 'vcstype' => 'Git'];
    $srv = ['sourceFiles' => __FILE__];
    $exclude = ['excludefolder' => '1', 'excludefolderSpecific' => 'node_modules'];
    $options = ['scm' => '1'] + $exclude;
    return [
      'vcs with options'       => [UploadVcsPage::class, $vcs + $options, '-I -E node_modules/'],
      'vcs exclude only'       => [UploadVcsPage::class, $vcs + $exclude, ' -E node_modules/'],
      'vcs without options'    => [UploadVcsPage::class, $vcs, ''],
      'server with options'    => [UploadSrvPage::class, $srv + $options, '-I -E node_modules/'],
      'server exclude only'    => [UploadSrvPage::class, $srv + $exclude, ' -E node_modules/'],
      'server without options' => [UploadSrvPage::class, $srv, ''],
    ];
  }

  /**
   * ununpack is queued once per upload and later requests are ignored, so the
   * first request must already carry the arguments.
   * @dataProvider uploadProvider
   */
  public function testUnpackOptionsReachUnunpack($pageClass, $fields, $expectedArgs)
  {
    $unpack = $this->createMock(AgentPlugin::class);
    $unpack->expects($this->never())->method('AgentAdd');
    $adj2nest = $this->createMock(AgentPlugin::class);
    $adj2nest->expects($this->once())->method('AgentAdd')
      ->with(34, 12, $this->anything(), [[
        'name' => 'agent_unpack',
        'args' => $expectedArgs,
        AgentPlugin::PRE_JOB_QUEUE => ['wget_agent']
      ]]);
    $GLOBALS['Plugins'] = [
      'agent_unpack' => $unpack,
      'agent_adj2nest' => $adj2nest
    ];

    $request = new Request([], $fields + ['folder' => '1',
      'descriptionInputName' => '', 'uploadformbuild' => 'test', 'name' => 'test',
      'branch' => '', 'username' => '', 'passwd' => '']);
    $request->setSession(new Session(new MockArraySessionStorage()));
    $request->getSession()->set('uploadformbuild', 'test');

    $page = (new \ReflectionClass($pageClass))->newInstanceWithoutConstructor();
    $handleUpload = new \ReflectionMethod($pageClass, 'handleUpload');

    $result = $handleUpload->invoke($page, $request);
    $this->assertTrue($result[0]);
    $this->assertStringContainsString('The file test has been uploaded', $result[1]);
  }
}
