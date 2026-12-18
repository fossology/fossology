<?php
# SPDX-FileCopyrightText: © Fossology contributors

# SPDX-License-Identifier: GPL-2.0-only

namespace Fossology\Lib\Application;

function time()
{
  return 1535371200;
}

/**
 * @class RepositoryApiTest
 * @brief Test for RepositoryApi
 */
class RepositoryApiTest extends \PHPUnit\Framework\TestCase
{
  /** @var CurlRequest $mockCurlRequest
   * CurlRequest object for testing */
  private $mockCurlRequest;

  private $prevSysConf;

  /**
   * @brief One time setup for test
   *
   * Mock the CurlRequest class and set mockCurlRequest variable
   * @see PHPUnit::Framework::TestCase::setUp()
   */
  protected function setUp() : void
  {
    $this->prevSysConf = $GLOBALS['SysConf'] ?? null;
    $GLOBALS['SysConf'] = [];
  }

  private function createCurlRequestMock(string $userAgentHeader)
  {
    $mockCurlRequest = \Mockery::mock('CurlRequest');

    $mockCurlRequest->shouldReceive('setOptions')->once()->with(array(
      CURLOPT_HEADER         => true,
      CURLOPT_RETURNTRANSFER => true,
      CURLOPT_HTTPHEADER     => array($userAgentHeader),
      CURLOPT_TIMEOUT        => 2,
    ));
    $mockCurlRequest->shouldReceive('execute')->once()
      ->andReturn('HEADER{"key": "value"}');
    $mockCurlRequest->shouldReceive('getInfo')->once()
      ->with(CURLINFO_HEADER_SIZE)->andReturn(6);
    $mockCurlRequest->shouldReceive('close')->once();
    return $mockCurlRequest;
  }

  /**
   * @brief Tear down mock objects
   * @see PHPUnit::Framework::TestCase::tearDown()
   */
  public function tearDown() : void
  {
    if ($this->prevSysConf === null) {
      unset($GLOBALS['SysConf']);
    } else {
      $GLOBALS['SysConf'] = $this->prevSysConf;
    }
    \Mockery::close();
  }

  /**
   * @brief Test for RepositoryApi::getLatestRelease()
   * @test
   * -# Mock CurlRequestService object and pass to RepositoryApi
   * -# Get the result of RepositoryApi::getLatestRelease()
   * -# Check if you receive array `(key => value)`
   */
  public function testGetLatestRelease()
  {
    $mockCurlRequest = $this->createCurlRequestMock('User-Agent: fossology');
    $mockCurlRequestServer = \Mockery::mock('CurlRequestService');
    $mockCurlRequestServer->shouldReceive('create')->once()
      ->with('https://api.github.com/repos/fossology/fossology/releases/latest')
      ->andReturn($mockCurlRequest);
    $repositoryApi = new RepositoryApi($mockCurlRequestServer);

    $this->assertEquals(array('key' => 'value'), $repositoryApi->getLatestRelease());
  }

  /**
   * @brief Test for RepositoryApi::getCommitsOfLastDays()
   * @test
   * -# Mock CurlRequestService object and pass to RepositoryApi
   * -# Get the result of RepositoryApi::getCommitsOfLastDays()
   * -# Check if you receive array `(key => value)`
   */
  public function testGetCommitsOfLastDays()
  {
    $mockCurlRequest = $this->createCurlRequestMock('User-Agent: fossology');
    $mockCurlRequestServer = \Mockery::mock('CurlRequestServer');
    $mockCurlRequestServer->shouldReceive('create')->once()
      ->with('https://api.github.com/repos/fossology/fossology/commits?since=2018-06-28T12:00:00Z')
      ->andReturn($mockCurlRequest);
    $repositoryApi = new RepositoryApi($mockCurlRequestServer);

    $this->assertEquals(array('key' => 'value'), $repositoryApi->getCommitsOfLastDays(60));
  }

  public function testGetLatestReleaseUsesSysConfUserAgent() : void
  {
    $GLOBALS['SysConf'] = [
      'BUILD' => ['VERSION' => '4.4.0']
    ];
    $this->mockCurlRequest = $this->createCurlRequestMock('User-Agent: fossology/4.4.0');
    $mockCurlRequestServer = \Mockery::mock('CurlRequestService');
    $mockCurlRequestServer->shouldReceive('create')->once()
      ->with('https://api.github.com/repos/fossology/fossology/releases/latest')
      ->andReturn($this->mockCurlRequest);
    $repositoryApi = new RepositoryApi($mockCurlRequestServer);

    $this->assertEquals(array('key' => 'value'), $repositoryApi->getLatestRelease());
  }
}
