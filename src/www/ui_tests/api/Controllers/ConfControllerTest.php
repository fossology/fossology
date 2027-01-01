<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @file
 * @brief Tests for ConfController
 */

namespace Fossology\UI\Api\Test\Controllers;

use Fossology\Lib\Dao\UploadDao;
use Fossology\UI\Api\Controllers\ConfController;
use Fossology\UI\Api\Exceptions\HttpForbiddenException;
use Fossology\UI\Api\Helper\DbHelper;
use Fossology\UI\Api\Helper\ResponseHelper;
use Fossology\UI\Api\Helper\RestHelper;
use Fossology\UI\Api\Models\Info;
use Fossology\UI\Api\Models\InfoType;
use Mockery as M;
use Slim\Psr7\Factory\StreamFactory;
use Slim\Psr7\Headers;
use Slim\Psr7\Request;
use Slim\Psr7\Uri;

/**
 * @class ConfControllerTest
 * @brief Unit tests for ConfController
 */
class ConfControllerTest extends \PHPUnit\Framework\TestCase
{
  /**
   * @var DbHelper|M\MockInterface $dbHelper
   * DbHelper mock
   */
  private $dbHelper;

  /**
   * @var RestHelper|M\MockInterface $restHelper
   * RestHelper mock
   */
  private $restHelper;

  /**
   * @var UploadDao|M\MockInterface $uploadDao
   * UploadDao mock
   */
  private $uploadDao;

  /**
   * @var ConfController $confController
   * ConfController object to test
   */
  private $confController;

  /**
   * @var StreamFactory $streamFactory
   * Stream factory to create body streams
   */
  private $streamFactory;

  protected function setUp(): void
  {
    $container = M::mock('ContainerBuilder');
    $this->dbHelper = M::mock(DbHelper::class);
    $this->restHelper = M::mock(RestHelper::class);
    $this->uploadDao = M::mock(UploadDao::class);

    $this->restHelper->shouldReceive('getDbHelper')->andReturn($this->dbHelper);
    $this->restHelper->shouldReceive('getUploadDao')->andReturn($this->uploadDao);
    $container->shouldReceive('get')
      ->withArgs(['helper.restHelper'])
      ->andReturn($this->restHelper);

    $this->streamFactory = new StreamFactory();
    $this->confController = new ConfController($container);
  }

  protected function tearDown(): void
  {
    $this->addToAssertionCount(
      M::getContainer()->mockery_getExpectationCount());
    M::close();
  }

  private function getResponseJson($response): array
  {
    $response->getBody()->seek(0);
    return json_decode($response->getBody()->getContents(), true);
  }

  /**
   * @test
   * -# Test ConfController::updateConfData() with a group that only has
   *    read-only permission (isEditable returns false).
   * -# Check if HttpForbiddenException is thrown and updateReportInfo is not called.
   */
  public function testUpdateConfDataForbiddenWithReadOnlyPermission(): void
  {
    $uploadPk = 5;
    $groupId = 4;
    $args = ['id' => $uploadPk];

    $this->dbHelper->shouldReceive('doesIdExist')
      ->withArgs(['upload', 'upload_pk', $uploadPk])->andReturn(true);
    $this->restHelper->shouldReceive('getGroupId')
      ->andReturn($groupId);
    $this->uploadDao->shouldReceive('isAccessible')
      ->withArgs([$uploadPk, $groupId])->andReturn(true);
    $this->uploadDao->shouldReceive('isEditable')
      ->withArgs([$uploadPk, $groupId])->andReturn(false);
    $this->uploadDao->shouldNotReceive('updateReportInfo');

    $requestHeaders = new Headers();
    $requestHeaders->setHeader('Content-Type', 'application/json');
    $body = $this->streamFactory->createStream(json_encode([
      'key' => 'footer',
      'value' => 'new footer',
    ]));
    $request = new Request('PUT', new Uri('HTTP', 'localhost'),
      $requestHeaders, [], [], $body);

    $this->expectException(HttpForbiddenException::class);
    $this->expectExceptionMessage(
      'You do not have write permission on this upload.');
    $this->confController->updateConfData($request, new ResponseHelper(), $args);
  }

  /**
   * @test
   * -# Test ConfController::updateConfData() with write permission
   *    (isEditable returns true).
   * -# Check if response is 200 with success Info payload.
   */
  public function testUpdateConfDataSuccessWithWritePermission(): void
  {
    $uploadPk = 5;
    $groupId = 4;
    $args = ['id' => $uploadPk];

    $this->dbHelper->shouldReceive('doesIdExist')
      ->withArgs(['upload', 'upload_pk', $uploadPk])->andReturn(true);
    $this->restHelper->shouldReceive('getGroupId')
      ->andReturn($groupId);
    $this->uploadDao->shouldReceive('isAccessible')
      ->withArgs([$uploadPk, $groupId])->andReturn(true);
    $this->uploadDao->shouldReceive('isEditable')
      ->withArgs([$uploadPk, $groupId])->andReturn(true);
    $this->uploadDao->shouldReceive('updateReportInfo')
      ->withArgs([$uploadPk, 'ri_footer', 'new footer'])
      ->andReturn(true);

    $requestHeaders = new Headers();
    $requestHeaders->setHeader('Content-Type', 'application/json');
    $body = $this->streamFactory->createStream(json_encode([
      'key' => 'footer',
      'value' => 'new footer',
    ]));
    $request = new Request('PUT', new Uri('HTTP', 'localhost'),
      $requestHeaders, [], [], $body);

    $actualResponse = $this->confController->updateConfData(
      $request, new ResponseHelper(), $args);
    $expectedInfo = new Info(200, 'Successfully updated footer', InfoType::INFO);

    $this->assertEquals(200, $actualResponse->getStatusCode());
    $this->assertEquals($expectedInfo->getArray(),
      $this->getResponseJson($actualResponse));
  }
}
