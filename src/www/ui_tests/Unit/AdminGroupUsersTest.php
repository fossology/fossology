<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Dao\UserDao;
use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\Reflectory;
use Fossology\UI\Page\AdminGroupUsers;
use Mockery as M;
use Symfony\Component\HttpFoundation\Request;
use Symfony\Component\HttpFoundation\Response;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Test/Reflectory.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-menu.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-parm.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-active.php');

/**
 * @class AdminGroupUsersTest
 * @brief Test for AdminGroupUsers::handle(), covering the authorization of
 *        the group membership (gum_pk) to be changed
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 *
 * Regression coverage for: gum_pk is taken from the request, so handle() must
 * confirm it belongs to a group the caller can manage. Every user is admin of
 * their own group, so a non-empty group map alone authorizes nothing.
 */
class AdminGroupUsersTest extends \PHPUnit\Framework\TestCase
{
  const USER_ID = 3;
  const OWN_GROUP = 20;
  const FOREIGN_GROUP = 10;
  const GUM_PK = 7;

  /** @var int */
  private $assertCountBefore;
  /** @var M\MockInterface */
  private $userDao;
  /** @var M\MockInterface */
  private $dbManager;
  /** @var M\MockInterface */
  private $page;
  /** @var array Variables passed to the template */
  private $renderedVars;

  protected function setUp(): void
  {
    global $SysConf, $container, $MenuList, $Plugins;
    $SysConf = ['auth' => [Auth::USER_ID => self::USER_ID]];
    $MenuList = array();
    $Plugins = array();
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_WRITE;
    $_SERVER['REQUEST_URI'] = '/repo/';

    $this->userDao = M::mock(UserDao::class);
    $this->dbManager = M::mock(DbManager::class);
    $services = [
      'dao.user' => $this->userDao,
      'db.manager' => $this->dbManager
    ];
    $container = new class($services) {
      private $services;
      public function __construct($services)
      {
        $this->services = $services;
      }
      public function get($name)
      {
        return $this->services[$name] ?? new \stdClass();
      }
    };
    require_once(dirname(dirname(__DIR__)) . '/ui/page/AdminGroupUsers.php');

    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();

    $this->page = M::mock(AdminGroupUsers::class . '[render,mergeWithDefault,updateGUMPermission]')
      ->shouldAllowMockingProtectedMethods();
    $this->page->shouldReceive('mergeWithDefault')->andReturnArg(0);
    $this->page->shouldReceive('render')
      ->andReturnUsing(function ($template, $vars) {
        $this->renderedVars = $vars;
        return new Response();
      });
  }

  protected function tearDown(): void
  {
    $this->addToAssertionCount(\Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    M::close();
  }

  /**
   * Call handle() to change the permission of the membership GUM_PK
   *
   * @param array $groupMap   Groups the caller can manage
   * @param array|false $membership Row of the membership in DB
   * @param int $memberCount  Number of members in the group of the membership
   * @param array $query      Request parameters
   */
  private function changeMembership($groupMap, $membership, $memberCount, $query)
  {
    $this->userDao->shouldReceive('getAdminGroupMap')
      ->withArgs([self::USER_ID, $_SESSION[Auth::USER_LEVEL]])
      ->andReturn($groupMap);
    $this->dbManager->shouldReceive('getSingleRow')
      ->withArgs([M::pattern('/^SELECT group_fk /'), [self::GUM_PK], M::any()])
      ->andReturn($membership);
    $this->dbManager->shouldReceive('getSingleRow')
      ->withArgs([M::pattern('/^SELECT count/'), [self::GUM_PK], M::any()])
      ->andReturn(['cnt' => $memberCount]);
    $this->dbManager->shouldReceive('prepare', 'execute', 'freeResult');
    $this->dbManager->shouldReceive('fetchAll')->andReturn([]);

    Reflectory::invokeObjectsMethodnameWith($this->page, 'handle',
      [new Request($query + ['gum_pk' => self::GUM_PK])]);
  }

  /**
   * @test
   * -# Change, then remove, a membership of a group the caller does not manage
   * -# Check that nothing is updated and an error is shown, also if the group
   *    parameter names a group the caller does manage
   */
  public function testRejectsMembershipOfForeignGroup()
  {
    $this->page->shouldNotReceive('updateGUMPermission');

    foreach ([UserDao::ADMIN, -1] as $perm) {
      $this->changeMembership([self::OWN_GROUP => 'own'],
        ['group_fk' => self::FOREIGN_GROUP], 2,
        ['group' => self::OWN_GROUP, 'perm' => $perm]);
      $this->assertStringContainsString('no permission', $this->renderedVars['message']);
    }
  }

  /**
   * @test
   * -# Change a membership which does not exist
   * -# Check that nothing is updated and an error is shown
   */
  public function testRejectsUnknownMembership()
  {
    $this->page->shouldNotReceive('updateGUMPermission');

    $this->changeMembership([self::OWN_GROUP => 'own'], false, 0,
      ['perm' => UserDao::ADMIN]);
    $this->assertStringContainsString('no permission', $this->renderedVars['message']);
  }

  /**
   * @test
   * -# Change a membership of a group the caller manages
   * -# Check that the permission is updated without an error
   */
  public function testUpdatesMembershipOfManagedGroup()
  {
    $this->page->shouldReceive('updateGUMPermission')
      ->withArgs([self::GUM_PK, UserDao::ADVISOR, $this->dbManager])->once();

    $this->changeMembership([self::OWN_GROUP => 'own'],
      ['group_fk' => self::OWN_GROUP], 2, ['perm' => UserDao::ADVISOR]);
    $this->assertArrayNotHasKey('message', $this->renderedVars);
  }

  /**
   * @test
   * -# Remove the only member of a group the caller manages
   * -# Check that the existing last member guard still applies
   */
  public function testKeepsLastMemberOfManagedGroup()
  {
    $this->page->shouldNotReceive('updateGUMPermission');

    $this->changeMembership([self::OWN_GROUP => 'own'],
      ['group_fk' => self::OWN_GROUP], 1, ['perm' => -1]);
    $this->assertStringContainsString('atleast one user', $this->renderedVars['message']);
  }
}
