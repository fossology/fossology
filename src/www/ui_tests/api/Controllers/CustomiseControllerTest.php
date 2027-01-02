<?php
/*
 SPDX-FileCopyrightText: © 2027 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @file
 * @brief Tests for CustomiseController
 */

namespace Fossology\UI\Api\Test\Controllers;

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Dao\SysConfigDao;
use Fossology\UI\Api\Controllers\CustomiseController;
use Fossology\UI\Api\Exceptions\HttpBadRequestException;
use Fossology\UI\Api\Exceptions\HttpForbiddenException;
use Fossology\UI\Api\Helper\DbHelper;
use Fossology\UI\Api\Helper\ResponseHelper;
use Fossology\UI\Api\Helper\RestHelper;
use Fossology\UI\Api\Models\ApiVersion;
use Fossology\UI\Api\Models\Info;
use Fossology\UI\Api\Models\InfoType;
use Mockery as M;
use Slim\Psr7\Factory\StreamFactory;
use Slim\Psr7\Headers;
use Slim\Psr7\Request;
use Slim\Psr7\Uri;

/**
 * @class CustomiseControllerTest
 * @brief Unit tests for CustomiseController
 */
class CustomiseControllerTest extends \PHPUnit\Framework\TestCase
{
  /**
   * @var DbHelper|M\MockInterface
   */
  private $dbHelper;

  /**
   * @var RestHelper|M\MockInterface
   */
  private $restHelper;

  /**
   * @var SysConfigDao|M\MockInterface
   */
  private $sysConfigDao;

  /**
   * @var CustomiseController
   */
  private $customiseController;

  /**
   * @var StreamFactory
   */
  private $streamFactory;

  protected function setUp(): void
  {
    $container = M::mock('ContainerBuilder');
    $this->dbHelper = M::mock(DbHelper::class);
    $this->restHelper = M::mock(RestHelper::class);
    $this->sysConfigDao = M::mock(SysConfigDao::class);

    $this->restHelper->shouldReceive('getDbHelper')->andReturn($this->dbHelper);
    $container->shouldReceive('get')
      ->withArgs(['helper.restHelper'])
      ->andReturn($this->restHelper);
    $container->shouldReceive('get')
      ->withArgs(['dao.sys_config'])
      ->andReturn($this->sysConfigDao);

    $this->streamFactory = new StreamFactory();
    $this->customiseController = new CustomiseController($container);
  }

  protected function tearDown(): void
  {
    unset($_SESSION[Auth::USER_LEVEL]);
    $this->addToAssertionCount(
      M::getContainer()->mockery_getExpectationCount());
    M::close();
  }

  private function getResponseJson($response): array
  {
    $response->getBody()->seek(0);
    return json_decode($response->getBody()->getContents(), true);
  }

  private function createJsonRequest(string $method, ?array $payload = null, int $version = ApiVersion::V1): Request
  {
    $headers = new Headers();
    $headers->setHeader('Content-Type', 'application/json');
    $bodyContent = $payload === null ? '' : json_encode($payload);
    $body = $this->streamFactory->createStream($bodyContent);
    $request = new Request($method, new Uri('HTTP', 'localhost'), $headers, [], [], $body);
    return $request->withAttribute(ApiVersion::ATTRIBUTE_NAME, $version);
  }

  public static function provideApiVersions(): array
  {
    return [
      'v1' => [ApiVersion::V1],
      'v2' => [ApiVersion::V2],
    ];
  }

  /**
   * @test
   * @dataProvider provideApiVersions
   */
  public function testGetCustomiseDataAsAdmin(int $version): void
  {
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_ADMIN;
    $rawConfig = ['SupportEmailLabel' => 'Support'];
    $expected = [['key' => 'SupportEmailLabel', 'value' => 'Support']];

    $this->sysConfigDao->shouldReceive('getConfigData')
      ->once()->andReturn($rawConfig);
    $this->sysConfigDao->shouldReceive('getCustomiseData')
      ->once()->withArgs([$rawConfig, $version])->andReturn($expected);

    $request = $this->createJsonRequest('GET', null, $version);
    $response = $this->customiseController->getCustomiseData(
      $request, new ResponseHelper(), []);

    $this->assertEquals(200, $response->getStatusCode());
    $this->assertEquals($expected, $this->getResponseJson($response));
  }

  /**
   * @test
   */
  public function testGetCustomiseDataForbiddenForNonAdmin(): void
  {
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_WRITE;
    $this->sysConfigDao->shouldNotReceive('getConfigData');

    $request = $this->createJsonRequest('GET');
    $this->expectException(HttpForbiddenException::class);
    $this->customiseController->getCustomiseData(
      $request, new ResponseHelper(), []);
  }

  /**
   * @test
   */
  public function testUpdateCustomiseDataAsAdminSuccess(): void
  {
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_ADMIN;
    $payload = ['key' => 'SupportEmailLabel', 'value' => 'Help'];

    $this->sysConfigDao->shouldReceive('UpdateConfigData')
      ->once()->withArgs([$payload])->andReturn([true, 'SupportEmailLabel']);

    $request = $this->createJsonRequest('PUT', $payload);
    $response = $this->customiseController->updateCustomiseData(
      $request, new ResponseHelper(), []);
    $expectedInfo = new Info(200, 'Successfully updated SupportEmailLabel.', InfoType::INFO);

    $this->assertEquals(200, $response->getStatusCode());
    $this->assertEquals($expectedInfo->getArray(), $this->getResponseJson($response));
  }

  /**
   * @test
   */
  public function testUpdateCustomiseDataForbiddenForNonAdmin(): void
  {
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_WRITE;
    $this->sysConfigDao->shouldNotReceive('UpdateConfigData');

    $request = $this->createJsonRequest('PUT', ['key' => 'k', 'value' => 'v']);
    $this->expectException(HttpForbiddenException::class);
    $this->customiseController->updateCustomiseData(
      $request, new ResponseHelper(), []);
  }

  public static function provideInvalidPayloads(): array
  {
    return [
      'empty body' => [[]],
      'missing value' => [['key' => 'SupportEmailLabel']],
      'missing key' => [['value' => 'Help']],
    ];
  }

  /**
   * @test
   * @dataProvider provideInvalidPayloads
   */
  public function testUpdateCustomiseDataInvalidBodyThrowsBadRequest(array $payload): void
  {
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_ADMIN;
    $this->sysConfigDao->shouldNotReceive('UpdateConfigData');

    $request = $this->createJsonRequest('PUT', $payload);
    $this->expectException(HttpBadRequestException::class);
    $this->expectExceptionMessage('Invalid request body.');
    $this->customiseController->updateCustomiseData(
      $request, new ResponseHelper(), []);
  }

  /**
   * @test
   */
  public function testUpdateCustomiseDataDaoFailureThrowsBadRequest(): void
  {
    $_SESSION[Auth::USER_LEVEL] = Auth::PERM_ADMIN;
    $payload = ['key' => 'InvalidKey', 'value' => 'x'];

    $this->sysConfigDao->shouldReceive('UpdateConfigData')
      ->once()->withArgs([$payload])->andReturn([false, 'Invalid configuration key.']);

    $request = $this->createJsonRequest('PUT', $payload);
    $this->expectException(HttpBadRequestException::class);
    $this->expectExceptionMessage('Invalid configuration key.');
    $this->customiseController->updateCustomiseData(
      $request, new ResponseHelper(), []);
  }

  /**
   * @test
   */
  public function testGetBannerMessageSuccess(): void
  {
    $banner = ['message' => 'Scheduled maintenance tonight'];
    $this->sysConfigDao->shouldReceive('getBannerData')
      ->once()->andReturn($banner);

    $request = $this->createJsonRequest('GET');
    $response = $this->customiseController->getBannerMessage(
      $request, new ResponseHelper(), []);

    $this->assertEquals(200, $response->getStatusCode());
    $this->assertEquals($banner, $this->getResponseJson($response));
  }
}
