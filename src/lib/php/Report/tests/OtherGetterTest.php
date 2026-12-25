<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\UploadDao;
use Mockery as M;
use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/ReportGetterTestTrait.php';

class OtherGetterTest extends TestCase
{
  use ReportGetterTestTrait;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  protected function setUp() : void
  {
    $this->uploadDao = M::mock(UploadDao::class);
    $this->installContainer(array(
      'dao.upload' => $this->uploadDao
    ));
  }

  protected function tearDown() : void
  {
    $this->restoreContainer();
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
