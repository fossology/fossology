<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Data;

use Fossology\Lib\Data\Report\SpdxLicenseInfo;
use PHPUnit\Framework\TestCase;

class SpdxLicenseInfoTest extends TestCase
{
  public function testDefaultsAndFluentSetters()
  {
    $info = new SpdxLicenseInfo();

    $this->assertFalse($info->isListedLicense());
    $this->assertFalse($info->isCustomText());
    $this->assertFalse($info->isTextPrinted());

    $license = new License(10, 'MIT', 'MIT License', 0, 'MIT text', 'https://opensource.org/licenses/MIT', 1, 'MIT');

    $returned = $info
      ->setLicenseObj($license)
      ->setListedLicense(true)
      ->setCustomText(true)
      ->setTextPrinted(true);

    $this->assertSame($info, $returned);
    $this->assertSame($license, $info->getLicenseObj());
    $this->assertTrue($info->isListedLicense());
    $this->assertTrue($info->isCustomText());
    $this->assertTrue($info->isTextPrinted());
  }
}
