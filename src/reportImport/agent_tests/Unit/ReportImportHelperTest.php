<?php
/*
 SPDX-FileCopyrightText: © 2026 Apeksha Jain

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\ReportImport\Test;

use Fossology\ReportImport\ReportImportHelper;

require_once __DIR__ . '/../../../vendor/autoload.php';
require_once __DIR__ . '/../../agent/ReportImportHelper.php';

class ReportImportHelperTest extends \PHPUnit\Framework\TestCase
{
  private $pfile = array(
    'md5' => 'aaa',
    'sha1' => 'bbb',
    'sha256' => 'ccc'
  );

  public function testSha1IsPreferred()
  {
    $this->assertSame('sha1', ReportImportHelper::getCommonHashAlgo(
      $this->pfile, array('sha1' => 'bbb', 'sha256' => 'ccc')));
  }

  public function testSha256OnlyReport()
  {
    $this->assertSame('sha256', ReportImportHelper::getCommonHashAlgo(
      $this->pfile, array('sha256' => 'ccc')));
  }

  public function testMd5OnlyReport()
  {
    $this->assertSame('md5', ReportImportHelper::getCommonHashAlgo(
      $this->pfile, array('md5' => 'aaa')));
  }

  public function testNoCommonAlgo()
  {
    $this->assertNull(ReportImportHelper::getCommonHashAlgo(
      $this->pfile, array('sha512' => 'ddd')));
  }

  public function testEmptyHashIsSkipped()
  {
    $this->assertSame('sha256', ReportImportHelper::getCommonHashAlgo(
      $this->pfile, array('sha1' => '', 'sha256' => 'ccc')));
  }

  public function testMissingPfileHashIsSkipped()
  {
    $pfile = array('md5' => 'aaa', 'sha1' => 'bbb', 'sha256' => null);
    $this->assertSame('md5', ReportImportHelper::getCommonHashAlgo(
      $pfile, array('sha256' => 'ccc', 'md5' => 'aaa')));
  }
}
