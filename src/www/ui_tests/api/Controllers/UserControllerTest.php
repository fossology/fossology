<?php
/*
 SPDX-FileCopyrightText: © 2020 Siemens AG
 Author: Gaurav Mishra <mishra.gaurav@siemens.com>
 SPDX-FileCopyrightText: © 2026 Priya Sharma <priyasharma1001a@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @file
 * @brief Tests for UserController
 */

namespace Fossology\UI\Api\Test\Controllers;

require_once dirname(__DIR__, 4) . '/lib/php/Plugin/FO_Plugin.php';

use Fossology\Lib\Auth\Auth;
use Fossology\UI\Api\Exceptions\HttpBadRequestException;
use Fossology\UI\Api\Exceptions\HttpNotFoundException;
use Mockery as M;
use Fossology\UI\Api\Controllers\UserController;
use Fossology\UI\Api\Helper\DbHelper;
use Fossology\UI\Api\Helper\RestHelper;
use Fossology\UI\Api\Models\User;
use Fossology\UI\Api\Models\Info;
use Fossology\UI\Api\Models\InfoType;
use Fossology\UI\Api\Models\ApiVersion;
use Fossology\UI\Api\Helper\ResponseHelper;
use Fossology\Lib\Dao\UserDao;
use Slim\Psr7\Request;

/**
 * @class UserControllerTest
 * @brief Test cases for UserController
 */
class UserControllerTest extends \PHPUnit\Framework\TestCase
{
  public $userController;
  public $userDao;


  /**
   * @var integer $assertCountBefore
   * Assertions before running tests
   */
  private $assertCountBefore;

  /**
   * @var DbHelper $dbHelper
   * DbHelper mock
   */
  private $dbHelper;

  /**
   * @var RestHelper $restHelper
   * RestHelper mock
   */
  private $restHelper;

  /**
   * @var M\MockInterface $manageTokenPlugin
   * AjaxManageToken (manage-token) plugin mock
   */
  private $manageTokenPlugin;

  /**
   * @brief Setup test objects
   * @see PHPUnit_Framework_TestCase::setUp()
   */
  protected function setUp() : void
  {
    global $container;
    $container = M::mock('ContainerBuilder');
    $this->dbHelper = M::mock(DbHelper::class);
    $this->restHelper = M::mock(RestHelper::class);
    $this->userDao = M::mock(UserDao::class);
    $this->manageTokenPlugin = M::mock('AjaxManageToken');

    $this->restHelper->shouldReceive('getDbHelper')->andReturn($this->dbHelper);
    $this->restHelper->shouldReceive('getPlugin')
      ->withArgs(['manage-token'])->andReturn($this->manageTokenPlugin);
    $this->restHelper->shouldReceive('getUserDao')
      ->andReturn($this->userDao);

    $container->shouldReceive('get')->withArgs(array(
      'helper.restHelper'))->andReturn($this->restHelper);
    $this->userController = new UserController($container);
    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_ADMIN;
  }

  /**
   * @brief Remove test objects
   * @see PHPUnit_Framework_TestCase::tearDown()
   */
  protected function tearDown() : void
  {
    $this->addToAssertionCount(
      \Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    M::close();
    unset($_SESSION[Auth::USER_LEVEL]);
  }

  /**
   * Helper function to get JSON array from response
   *
   * @param Response $response
   * @return array Decoded response
   */
  private function getResponseJson($response)
  {
    $response->getBody()->seek(0);
    return json_decode($response->getBody()->getContents(), true);
  }

  /**
   * Generate array of users
   * @param array $userIds User ids to be generated
   * @return array[]
   */
  private function getUsers($userIds)
  {
    $userArray = array();
    foreach ($userIds as $userId) {
      if ($userId == 2) {
        $accessLevel = PLUGIN_DB_ADMIN;
      } elseif ($userId > 2 && $userId <= 4) {
        $accessLevel = PLUGIN_DB_WRITE;
      } elseif ($userId == 5) {
        $accessLevel = PLUGIN_DB_READ;
      } else {
        continue;
      }
      $user = new User($userId, "user$userId", "User $userId",
        "user$userId@example.com", $accessLevel, 2, 4, "");
      $userArray[] = $user;
    }
    return $userArray;
  }

  /**
   * @test
   * -# Test UserController::getUsers() for specific user id for version 1
   * -# Check if response contains only one user info
   */
  public function testGetSpecificUserV1()
  {
    $this->testGetSpecificUser(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::getUsers() for specific user id for version 2
   * -# Check if response contains only one user info
   */
  public function testGetSpecificUserV2()
  {
    $this->testGetSpecificUser();
  }
  /**
   * @param $version to test
   * @return void
   */
  private function testGetSpecificUser($version = ApiVersion::V2)
  {
    $userId = 2;
    $userName = 'fossy';
    $userArray = ['user_pk' => $userId];
    $user = $this->getUsers([$userId]);
    if ($version == ApiVersion::V2) {
      $userArray = ['user_pk' => $userId];
      $this->restHelper->getUserDao()->shouldReceive('getUserByName')
        ->withArgs([$userId])->andReturn($userArray);
    }
    $request = M::mock(Request::class);
    $this->restHelper->getUserDao()->shouldReceive('getUserByName')
      ->withArgs([$userName])->andReturn($userArray);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->dbHelper->shouldReceive('doesIdExist')
      ->withArgs(["users", "user_pk", $userId])->andReturn(true);
    $this->dbHelper->shouldReceive('getUsers')->withArgs([$userId])
      ->andReturn($user);
    $expectedResponse = (new ResponseHelper())->withJson($user[0]->getArray($version), 200);
    $actualResponse = $this->userController->getUsers($request, new ResponseHelper(),
      ['pathParam' => $userId]);
    $this->assertEquals($expectedResponse->getStatusCode(),
      $actualResponse->getStatusCode());
    $this->assertEquals($this->getResponseJson($expectedResponse),
      $this->getResponseJson($actualResponse));
  }

  /**
   * @test
   * -# Test UserController::getUsers() for invalid user id for version 1
   * -# Check if response status is 404
   */
  public function testGetSpecificUserNotFoundV1()
  {
    $this->testGetSpecificUserNotFound(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::getUsers() for invalid user id for version 2
   * -# Check if response status is 404
   */
  public function testGetSpecificUserNotFoundV2()
  {
    $this->testGetSpecificUserNotFound();
  }
  /**
   * @param $version to test
   * @return void
   */
  private function testGetSpecificUserNotFound($version = ApiVersion::V2)
  {
    $userId = 6;
    $request = M::mock(Request::class);
    if ($version == ApiVersion::V2) {
      $userArray = ['user_pk' => $userId];
      $this->restHelper->getUserDao()->shouldReceive('getUserByName')
        ->withArgs([$userId])->andReturn($userArray);
    }
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->dbHelper->shouldReceive('doesIdExist')
      ->withArgs(["users", "user_pk", $userId])->andReturn(false);
    $this->expectException(HttpNotFoundException::class);

    $this->userController->getUsers($request, new ResponseHelper(),
      ['pathParam' => $userId]);
  }

  /**
   * @test
   * -# Test UserController::getUsers() for all users for version 1
   * -# Check if the response is list of user info
   */
  public function testGetAllUsersV1()
  {
    $this->testGetAllUsers(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::getUsers() for all users for version 2
   * -# Check if the response is list of user info
   */
  public function testGetAllUsersV2()
  {
    $this->testGetAllUsers();
  }
  /**
   * @param $version to test
   * @return void
   */
  private function testGetAllUsers($version = ApiVersion::V2)
  {
    $userId = 2;
    $users = $this->getUsers([2, 3, 4]);
    if ($version == ApiVersion::V2) {
      $userArray = ['user_pk' => $userId];
      $this->restHelper->getUserDao()->shouldReceive('getUserByName')
        ->withArgs([$userId])->andReturn($userArray);
    }
    $request = M::mock(Request::class);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->dbHelper->shouldReceive('getUsers')->withArgs([null])
      ->andReturn($users);

    $allUsers = array();
    foreach ($users as $user) {
      $allUsers[] = $user->getArray($version);
    }

    $expectedResponse = (new ResponseHelper())->withJson($allUsers, 200);
    $actualResponse = $this->userController->getUsers($request, new ResponseHelper(), []);
    $this->assertEquals($expectedResponse->getStatusCode(),
      $actualResponse->getStatusCode());
    $this->assertEquals($this->getResponseJson($expectedResponse),
      $this->getResponseJson($actualResponse));
  }

  /**
   * @test
   * -# Test UserController::deleteUser() for valid delete request for version 1
   * -# Check if response status is 202
   */
  public function testDeleteUserV1()
  {
    $this->testDeleteUser(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::deleteUser() for valid delete request for version 2
   * -# Check if response status is 202
   */
  public function testDeleteUserV2()
  {
    $this->testDeleteUser();
  }
  /**
   * @param $version to test
   * @return void
   */
  private function testDeleteUser($version = ApiVersion::V2)
  {
    $userId = 4;
    $userArray = ['user_pk' => $userId];
    $request = M::mock(Request::class);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->restHelper->getUserDao()->shouldReceive('getUserByName')
      ->withArgs([$userId])->andReturn($userArray);
    $this->dbHelper->shouldReceive('doesIdExist')
      ->withArgs(["users", "user_pk", $userId])->andReturn(true);
    $this->dbHelper->shouldReceive('deleteUser')->withArgs([$userId]);
    $info = new Info(202, "User will be deleted", InfoType::INFO);
    $expectedResponse = (new ResponseHelper())->withJson($info->getArray(),
      $info->getCode());
    $actualResponse = $this->userController->deleteUser($request, new ResponseHelper(),
      ['pathParam' => $userId]);
    $this->assertEquals($expectedResponse->getStatusCode(),
      $actualResponse->getStatusCode());
    $this->assertEquals($this->getResponseJson($expectedResponse),
      $this->getResponseJson($actualResponse));
  }

  /**
   * @test
   * -# Test UserController::deleteUser() for invalid user id for version 1
   * -# Check if response status is 404
   */
  public function testDeleteUserDoesNotExistsV1()
  {
    $this->testDeleteUserDoesNotExists(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::deleteUser() for invalid user id for version 2
   * -# Check if response status is 404
   */
  public function testDeleteUserDoesNotExistsV2()
  {
    $this->testDeleteUserDoesNotExists();
  }
  /**
   * @param $version
   * @return void
   */
  private function testDeleteUserDoesNotExists($version = ApiVersion::V2)
  {
    $userId = 8;
    $userArray = ['user_pk' => $userId];
    $request = M::mock(Request::class);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->restHelper->getUserDao()->shouldReceive('getUserByName')
      ->withArgs([$userId])->andReturn($userArray);
    $this->dbHelper->shouldReceive('doesIdExist')
      ->withArgs(["users", "user_pk", $userId])->andReturn(false);
    $this->expectException(HttpNotFoundException::class);

    $this->userController->deleteUser($request, new ResponseHelper(),
      ['pathParam' => $userId]);
  }

  /**
   * @test
   * -# Test UserController::getCurrentUser() for version 1
   * -# Check if response contains current user's info
   */
  public function testGetCurrentUserV1()
  {
    $this->testGetCurrentUser(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::getCurrentUser() for version 2
   * -# Check if response contains current user's info
   */
  public function testGetCurrentUserV2()
  {
    $this->testGetCurrentUser();
  }
  /**
   * @param $version to test
   * @return void
   */
  private function testGetCurrentUser($version = ApiVersion::V2)
  {
    $userId = 2;
    $user = $this->getUsers([$userId]);
    $request = M::mock(Request::class);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->restHelper->shouldReceive('getUserId')->andReturn($userId);
    $this->dbHelper->shouldReceive('getUsers')->withArgs([$userId])
      ->andReturn($user);
    $this->userDao->shouldReceive('getUserAndDefaultGroupByUserName')->withArgs([$user[0]->getArray()["name"]])
      ->andReturn(["group_name" => "fossy"]);

    $expectedUser = $user[0]->getArray($version);
    if ($version == ApiVersion::V1) {
      $expectedUser["default_group"] = "fossy";
    }
    $expectedResponse = (new ResponseHelper())->withJson($expectedUser, 200);

    $actualResponse = $this->userController->getCurrentUser($request,
      new ResponseHelper(), []);
    $this->assertEquals($expectedResponse->getStatusCode(),
      $actualResponse->getStatusCode());
    $this->assertEquals($this->getResponseJson($expectedResponse),
      $this->getResponseJson($actualResponse));
  }

  /**
   * @test
   * -# Test UserController::addUser() with empty request body
   * -# Check if HttpBadRequestException is thrown
   */
  public function testAddUserEmptyBody()
  {
    $request = M::mock(Request::class);
    $request->shouldReceive('getHeaderLine')
      ->withArgs(['Content-Type'])->andReturn('');
    $request->shouldReceive('getAttribute')->andReturn(ApiVersion::V1);
    $request->shouldReceive('getParsedBody')->andReturn(null);

    $this->expectException(HttpBadRequestException::class);
    $this->expectExceptionMessage("Request body is empty or malformed.");

    $this->userController->addUser($request, new ResponseHelper(), []);
  }

  /**
   * @test
   * -# Test UserController::addUser() with missing username
   * -# Check if HttpBadRequestException is thrown
   */
  public function testAddUserMissingName()
  {
    $request = M::mock(Request::class);
    $request->shouldReceive('getHeaderLine')
      ->withArgs(['Content-Type'])->andReturn('');
    $request->shouldReceive('getAttribute')->andReturn(ApiVersion::V1);
    $request->shouldReceive('getParsedBody')->andReturn(['email' => 'test@test.com']);

    $this->expectException(HttpBadRequestException::class);
    $this->expectExceptionMessage("Username must be specified.");

    $this->userController->addUser($request, new ResponseHelper(), []);
  }

  /**
   * @test
   * -# Test UserController::revokeRestApiToken() for own token for version 1
   * -# Check if the token is invalidated and response status is 200
   */
  public function testRevokeRestApiTokenV1()
  {
    $this->testRevokeRestApiToken(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::revokeRestApiToken() for own token for version 2
   * -# Check if the token is invalidated and response status is 200
   */
  public function testRevokeRestApiTokenV2()
  {
    $this->testRevokeRestApiToken();
  }
  /**
   * @param int $version Version to test
   * @return void
   */
  private function testRevokeRestApiToken($version = ApiVersion::V2)
  {
    $request = M::mock(Request::class);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->restHelper->shouldReceive('getUserId')->andReturn(3);
    $this->manageTokenPlugin->shouldReceive('isTokenOwnedByUser')
      ->withArgs([12, 3])->andReturn(true);
    $this->manageTokenPlugin->shouldReceive('invalidateToken')
      ->withArgs([12])->once();
    $info = new Info(200, "Token revoked successfully", InfoType::INFO);
    $expectedResponse = (new ResponseHelper())->withJson($info->getArray(),
      $info->getCode());

    $actualResponse = $this->userController->revokeRestApiToken($request,
      new ResponseHelper(), ['id' => '12.3']);
    $this->assertEquals($expectedResponse->getStatusCode(),
      $actualResponse->getStatusCode());
    $this->assertEquals($this->getResponseJson($expectedResponse),
      $this->getResponseJson($actualResponse));
  }

  /**
   * @test
   * -# Test UserController::revokeRestApiToken() with malformed token ids for
   *    version 1
   * -# Check if HttpBadRequestException is thrown and no token is invalidated
   */
  public function testRevokeRestApiTokenMalformedIdV1()
  {
    $this->testRevokeRestApiTokenMalformedId(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::revokeRestApiToken() with malformed token ids for
   *    version 2
   * -# Check if HttpBadRequestException is thrown and no token is invalidated
   */
  public function testRevokeRestApiTokenMalformedIdV2()
  {
    $this->testRevokeRestApiTokenMalformedId();
  }
  /**
   * @param int $version Version to test
   * @return void
   */
  private function testRevokeRestApiTokenMalformedId($version = ApiVersion::V2)
  {
    $request = M::mock(Request::class);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->restHelper->shouldReceive('getUserId')->andReturn(3);
    $this->manageTokenPlugin->shouldNotReceive('isTokenOwnedByUser');
    $this->manageTokenPlugin->shouldNotReceive('invalidateToken');

    $malformedIds = ['abc', '12', '12.3.4', '0.3', '-1.3', '12.abc', '1e1.3',
      '2147483648.3', '12.2147483648'];
    foreach ($malformedIds as $tokenId) {
      try {
        $this->userController->revokeRestApiToken($request,
          new ResponseHelper(), ['id' => $tokenId]);
        $this->fail("No exception thrown for token id '$tokenId'");
      } catch (HttpBadRequestException $e) {
        $this->assertEquals(400, $e->getCode());
      }
    }
  }

  /**
   * @test
   * -# Test UserController::revokeRestApiToken() for a token which does not
   *    exist or is owned by another user for version 1
   * -# Check if HttpNotFoundException is thrown and no token is invalidated
   */
  public function testRevokeRestApiTokenNotFoundV1()
  {
    $this->testRevokeRestApiTokenNotFound(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::revokeRestApiToken() for a token which does not
   *    exist or is owned by another user for version 2
   * -# Check if HttpNotFoundException is thrown and no token is invalidated
   */
  public function testRevokeRestApiTokenNotFoundV2()
  {
    $this->testRevokeRestApiTokenNotFound();
  }
  /**
   * @param int $version Version to test
   * @return void
   */
  private function testRevokeRestApiTokenNotFound($version = ApiVersion::V2)
  {
    $request = M::mock(Request::class);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->restHelper->shouldReceive('getUserId')->andReturn(3);
    $this->manageTokenPlugin->shouldReceive('isTokenOwnedByUser')
      ->withArgs([999, 3])->andReturn(false);
    $this->manageTokenPlugin->shouldNotReceive('invalidateToken');
    $this->expectException(HttpNotFoundException::class);

    $this->userController->revokeRestApiToken($request, new ResponseHelper(),
      ['id' => '999.3']);
  }

  /**
   * @test
   * -# Test UserController::revokeRestApiToken() for a token id listing
   *    another user for version 1
   * -# Check if HttpNotFoundException is thrown and no token is invalidated
   */
  public function testRevokeRestApiTokenOtherUserIdV1()
  {
    $this->testRevokeRestApiTokenOtherUserId(ApiVersion::V1);
  }
  /**
   * @test
   * -# Test UserController::revokeRestApiToken() for a token id listing
   *    another user for version 2
   * -# Check if HttpNotFoundException is thrown and no token is invalidated
   */
  public function testRevokeRestApiTokenOtherUserIdV2()
  {
    $this->testRevokeRestApiTokenOtherUserId();
  }
  /**
   * @param int $version Version to test
   * @return void
   */
  private function testRevokeRestApiTokenOtherUserId($version = ApiVersion::V2)
  {
    $request = M::mock(Request::class);
    $request->shouldReceive('getAttribute')->andReturn($version);
    $this->restHelper->shouldReceive('getUserId')->andReturn(3);
    $this->manageTokenPlugin->shouldNotReceive('isTokenOwnedByUser');
    $this->manageTokenPlugin->shouldNotReceive('invalidateToken');
    $this->expectException(HttpNotFoundException::class);

    $this->userController->revokeRestApiToken($request, new ResponseHelper(),
      ['id' => '12.5']);
  }
}
