<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\UploadDao;
use Mockery as M;
use PHPUnit\Framework\TestCase;

class OtherGetterTest extends TestCase
{
  /** @var int */
  private $assertCountBefore;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var mixed */
  private $previousContainer;

  /** @var bool */
  private $hadContainer = false;

  protected function setUp() : void
  {
    $this->hadContainer = array_key_exists('container', $GLOBALS);
    $this->previousContainer = $this->hadContainer ? $GLOBALS['container'] : null;

    $this->uploadDao = M::mock(UploadDao::class);
    $container = M::mock('ContainerBuilder');
    $GLOBALS['container'] = $container;
    $container->shouldReceive('get')->with('dao.upload')->andReturn($this->uploadDao);
    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
  }

  protected function tearDown() : void
  {
    if ($this->hadContainer) {
      $GLOBALS['container'] = $this->previousContainer;
    } else {
      unset($GLOBALS['container']);
    }
    $this->addToAssertionCount(\Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    if ($mockeryContainer = M::getContainer()) {
      $this->addToAssertionCount($mockeryContainer->mockery_getExpectationCount());
    }
    M::close();
  }

  public function testGetReportDataReturnsUploadReportInfo()
  {
    $uploadId = 7;
    $reportInfo = array(
      'ri_department' => 'OSS Compliance',
      'ri_version' => '1.2.0',
      'ri_reviewed' => 'Alice'
    );
    $this->uploadDao
      ->shouldReceive('getReportInfo')
      ->with($uploadId)
      ->once()
      ->andReturn($reportInfo);

    $getter = new OtherGetter();
    $this->assertSame($reportInfo, $getter->getReportData($uploadId));
  }
}
