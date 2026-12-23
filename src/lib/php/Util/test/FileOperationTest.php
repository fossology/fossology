<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Util;

class FileOperationTest extends \PHPUnit\Framework\TestCase
{
  /** @var string */
  private $base;
  /** @var int */
  private $umask;

  protected function setUp(): void
  {
    $this->umask = umask(022);
    $this->base = sys_get_temp_dir() . '/fo-fileop-' . uniqid();
    mkdir($this->base);
  }

  protected function tearDown(): void
  {
    umask($this->umask);
    exec('rm -rf ' . escapeshellarg($this->base));
  }

  private function mode($path)
  {
    clearstatcache();
    return fileperms($path) & 07777;
  }

  public function testCreatesGroupWritableDirDespiteUmask()
  {
    $dir = "$this->base/ReportImport/";
    $this->assertTrue(FileOperation::createRepositoryDir($dir));
    $this->assertEquals(02775, $this->mode($dir));
  }

  public function testKeepsAnExistingDir()
  {
    $dir = "$this->base/existing";
    mkdir($dir, 0700);
    $this->assertTrue(FileOperation::createRepositoryDir($dir));
    $this->assertEquals(0700, $this->mode($dir));
  }

  public function testReportsFailure()
  {
    $file = "$this->base/file";
    touch($file);
    $this->assertFalse(@FileOperation::createRepositoryDir("$file/sub"));
  }
}
