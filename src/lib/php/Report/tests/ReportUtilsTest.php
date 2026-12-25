<?php
/*
 SPDX-FileCopyrightText: © 2026 Samar Singla <samarsingla13@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Data\License;
use Mockery as M;
use Mockery\Adapter\Phpunit\MockeryPHPUnitIntegration;

class TestableReportUtils extends ReportUtils
{
  public function fetch($licenseId, $groupId = null)
  {
    return $this->getLicenseById($licenseId, $groupId);
  }
}

class ReportUtilsTest extends \PHPUnit\Framework\TestCase
{
  use MockeryPHPUnitIntegration;

  private $licenseDao;
  private $reportUtils;

  protected function setUp() : void
  {
    $this->licenseDao = M::mock(LicenseDao::class);

    $container = M::mock('ContainerBuilder');
    $GLOBALS['container'] = $container;
    $container->shouldReceive('get')->with('db.manager')
      ->andReturn(M::mock('Fossology\Lib\Db\DbManager'));
    $container->shouldReceive('get')->with('dao.upload')
      ->andReturn(M::mock('Fossology\Lib\Dao\UploadDao'));
    $container->shouldReceive('get')->with('dao.license')
      ->andReturn($this->licenseDao);
    $container->shouldReceive('get')->with('dao.clearing')
      ->andReturn(M::mock('Fossology\Lib\Dao\ClearingDao'));

    $this->reportUtils = new TestableReportUtils();
  }

  public function testGetLicenseByIdQueriesOncePerLicense()
  {
    $license = M::mock(License::class);
    $this->licenseDao->shouldReceive('getLicenseById')->with(5, 2)
      ->once()->andReturn($license);

    for ($i = 0; $i < 10; $i++) {
      $this->assertSame($license, $this->reportUtils->fetch(5, 2));
    }
  }

  public function testGetLicenseByIdKeepsLicenseAndGroupSeparate()
  {
    $noGroup = M::mock(License::class);
    $inGroup = M::mock(License::class);
    $other = M::mock(License::class);
    $this->licenseDao->shouldReceive('getLicenseById')->with(5, null)
      ->once()->andReturn($noGroup);
    $this->licenseDao->shouldReceive('getLicenseById')->with(5, 2)
      ->once()->andReturn($inGroup);
    $this->licenseDao->shouldReceive('getLicenseById')->with(6, 2)
      ->once()->andReturn($other);

    $this->assertSame($noGroup, $this->reportUtils->fetch(5));
    $this->assertSame($noGroup, $this->reportUtils->fetch(5));
    $this->assertSame($inGroup, $this->reportUtils->fetch(5, 2));
    $this->assertSame($inGroup, $this->reportUtils->fetch(5, 2));
    $this->assertSame($other, $this->reportUtils->fetch(6, 2));
  }

  public function testGetLicenseByIdCachesNullResult()
  {
    $this->licenseDao->shouldReceive('getLicenseById')->with(7, null)
      ->once()->andReturnNull();

    $this->assertNull($this->reportUtils->fetch(7));
    $this->assertNull($this->reportUtils->fetch(7));
    $this->assertNull($this->reportUtils->fetch(7));
  }
}
