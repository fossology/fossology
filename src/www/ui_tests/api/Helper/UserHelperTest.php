<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @file
 * @brief Tests for UserHelper
 */

namespace Fossology\UI\Api\Test\Helper;

use Fossology\Lib\Dao\UserDao;
use Fossology\UI\Api\Helper\RestHelper;
use Fossology\UI\Api\Helper\UserHelper;
use Fossology\UI\Api\Models\ApiVersion;
use Mockery as M;
use PHPUnit\Framework\TestCase;

/**
 * @class UserHelperTest
 * @brief Test cases for UserHelper
 */
class UserHelperTest extends TestCase
{
  public static $functions = null;
  private $assertCountBefore;
  private $restHelper;
  private $userDao;

  protected function setUp() : void
  {
    global $container;
    $container = M::mock('ContainerBuilder');
    $this->restHelper = M::mock(RestHelper::class);
    $this->userDao = M::mock(UserDao::class);
    $this->restHelper->shouldReceive('getUserDao')->andReturn($this->userDao);
    $container->shouldReceive('get')
      ->withArgs(['helper.restHelper'])
      ->andReturn($this->restHelper);
    self::$functions = M::mock(\stdClass::class);
    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
  }

  protected function tearDown() : void
  {
    $this->addToAssertionCount(
      \Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    self::$functions = null;
    M::close();
  }

  public function testCreateSymRequestSoftwareHeritageV1()
  {
    $this->assertSoftwareHeritageMapping(
      'agent_nomos',
      ['heritage' => true],
      ApiVersion::V1,
      1,
      'agent_shagent'
    );
  }

  public function testCreateSymRequestSoftwareHeritageV2()
  {
    $this->assertSoftwareHeritageMapping(
      'agent_nomos',
      ['softwareHeritage' => true],
      ApiVersion::V2,
      1,
      'agent_shagent'
    );
  }

  public function testCreateSymRequestDisableSoftwareHeritageV2()
  {
    $this->assertSoftwareHeritageMapping(
      'agent_nomos,agent_shagent',
      ['softwareHeritage' => 'false'],
      ApiVersion::V2,
      0,
      ''
    );
  }

  private function assertSoftwareHeritageMapping(
    $existingAgentList,
    $agentsPayload,
    $version,
    $expectedFlag,
    $expectedAgentList
  )
  {
    $this->userDao->shouldReceive('getUserByPk')
      ->withArgs([3])
      ->andReturn([
        'user_pk' => 3,
        'user_name' => 'alice',
        'root_folder_fk' => 2,
        'group_fk' => 2,
        'upload_visibility' => 'public',
        'default_folder_fk' => 2,
        'user_desc' => 'Alice',
        'user_status' => 'active',
        'user_email' => 'alice@example.com',
        'email_notify' => 'y',
        'default_bucketpool_fk' => 2,
        'user_perm' => 3,
        'user_agent_list' => $existingAgentList
      ]);

    self::$functions->shouldReceive('listAgents')
      ->once()
      ->andReturn(['agent_nomos' => true, 'agent_shagent' => true]);
    self::$functions->shouldReceive('userAgents')
      ->once()
      ->withArgs(function ($agents) use ($expectedFlag) {
        return isset($agents['Check_agent_shagent']) &&
          $agents['Check_agent_shagent'] === $expectedFlag;
      })
      ->andReturn($expectedAgentList);

    $helper = new UserHelper(3);
    $symReq = $helper->createSymRequest(
      ['agents' => $agentsPayload],
      $version
    );

    $this->assertEquals(
      $expectedAgentList,
      $symReq->request->get('user_agent_list')
    );
  }
}

namespace Fossology\UI\Api\Helper;

function listAgents()
{
  if (\Fossology\UI\Api\Test\Helper\UserHelperTest::$functions !== null) {
    return \Fossology\UI\Api\Test\Helper\UserHelperTest::$functions->listAgents();
  }
  return \listAgents();
}

function userAgents($agents = null)
{
  if (\Fossology\UI\Api\Test\Helper\UserHelperTest::$functions !== null) {
    return \Fossology\UI\Api\Test\Helper\UserHelperTest::$functions->userAgents($agents);
  }
  return \userAgents($agents);
}
