<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @file
 * @brief Tests for UploadHelper
 */

// The upload pages call the job functions from this namespace.
namespace Fossology\UI\Page;

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Plugin\AgentPlugin;
use Fossology\UI\Api\Helper\UploadHelper;
use Fossology\UI\Api\Helper\UploadHelper\HelperToUploadUrlPage;
use Symfony\Component\DependencyInjection\ContainerInterface;
use Symfony\Component\HttpFoundation\Request;
use Symfony\Component\HttpFoundation\Session\Session;
use Symfony\Component\HttpFoundation\Session\Storage\MockArraySessionStorage;

require_once(dirname(__DIR__, 4) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(__DIR__, 4) . '/lib/php/common-plugin.php');
require_once(dirname(__DIR__, 4) . '/lib/php/common-menu.php');

/**
 * @class UploadHelperTest
 * @brief Test that the excludefolder option reaches the ununpack arguments
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class UploadHelperTest extends \PHPUnit\Framework\TestCase
{
  protected function setUp(): void
  {
    $this->defineJobFunctions();

    $session = new Session(new MockArraySessionStorage());
    $GLOBALS['SysConf'] = [
      'SYSCONFIG' => ['ExcludeFolders' => 'node_modules, vendor/'],
      'auth' => [Auth::USER_ID => 1, Auth::GROUP_ID => 1]
    ];
    // The pages only use the session, the other services are just stored.
    $GLOBALS['container'] = $this->createStub(ContainerInterface::class);
    $GLOBALS['container']->method('get')->willReturn($session);
    $GLOBALS['MenuList'] = [];
    $GLOBALS['Plugins'] = [];
  }

  /**
   * Stand-ins for the job functions, so no database or scheduler is needed.
   * Defined on call to exist only in the process of the running test.
   */
  private function defineJobFunctions()
  {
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
  }

  /**
   * Expect ununpack to be queued once with the given arguments
   * @param string $expectedArgs
   */
  private function expectUnpackArgs($expectedArgs)
  {
    $adj2nest = $this->createMock(AgentPlugin::class);
    $adj2nest->expects($this->once())->method('AgentAdd')
      ->with(34, 12, $this->anything(), [[
        'name' => 'agent_unpack',
        'args' => $expectedArgs,
        AgentPlugin::PRE_JOB_QUEUE => ['wget_agent']
      ]]);
    $GLOBALS['Plugins']['agent_adj2nest'] = $adj2nest;
  }

  /**
   * @return array [excludefolder from the request body, expected arguments]
   */
  public static function apiProvider()
  {
    return [
      'true'                       => [true, ' -E node_modules/,vendor/'],
      'false'                      => [false, ''],
      'true from multipart form'   => ['true', ' -E node_modules/,vendor/'],
      'false from multipart form'  => ['false', ''],
    ];
  }

  /**
   * The API sends no folder list, so the configured one has to be used.
   * @dataProvider apiProvider
   */
  public function testApiUsesConfiguredFolders($excludefolder, $expectedArgs)
  {
    $uploadHelper = new UploadHelper();
    $this->expectUnpackArgs($expectedArgs);

    $response = $uploadHelper->createNewUpload(
      ['url' => 'https://example.com/a.tar.gz'], '1', '', 'private', 'false',
      'url', false, $excludefolder);

    $this->assertTrue($response[0]);
  }

  /**
   * With nothing configured, there is nothing to exclude.
   */
  public function testApiWithoutConfiguredFolders()
  {
    $GLOBALS['SysConf']['SYSCONFIG'] = [];
    $uploadHelper = new UploadHelper();
    $this->expectUnpackArgs('');

    $response = $uploadHelper->createNewUpload(
      ['url' => 'https://example.com/a.tar.gz'], '1', '', 'private', 'false',
      'url', false, true);

    $this->assertTrue($response[0]);
  }

  /**
   * @return array [fields sent by the upload form, expected arguments]
   */
  public static function formProvider()
  {
    return [
      'unticked' => [['excludefolderSpecific' => 'dist'], ''],
      'ticked, all folders removed' => [
        ['excludefolder' => '1', 'excludefolderSpecific' => ''], ''],
    ];
  }

  /**
   * The upload form always sends its own list. It must win over the configured
   * folders, even if it is empty.
   * @dataProvider formProvider
   */
  public function testFormListIsNotReplaced($fields, $expectedArgs)
  {
    $page = new HelperToUploadUrlPage();
    $this->expectUnpackArgs($expectedArgs);

    $request = new Request([], $fields + ['folder' => '1',
      'descriptionInputName' => '', 'geturl' => 'https://example.com/a.tar.gz',
      'name' => '', 'accept' => '', 'reject' => '', 'level' => '0']);

    $this->assertTrue($page->handleRequest($request)[0]);
  }
}
