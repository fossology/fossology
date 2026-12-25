<?php
/*
 SPDX-FileCopyrightText: © 2026 Denish Shiroya <denishshiroya22@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
namespace Fossology\Lib\Dao;

use Fossology\Lib\Db\DbManager;
use Mockery as M;
use Monolog\Logger;
use PHPUnit\Framework\TestCase;

class UploadCopyrightSourceTest extends TestCase
{
  protected function tearDown(): void
  {
    M::close();
  }

  private function makeDao($db): UploadDao
  {
    return new UploadDao($db, M::mock(Logger::class), M::mock(UploadPermissionDao::class));
  }

  /** @dataProvider storedSources */
  public function testStoredCopyrightSource($row, $expected)
  {
    $db = M::mock(DbManager::class);
    $db->shouldReceive('getSingleRow')->once()
      ->with(M::type('string'), [7], M::type('string'))->andReturn($row);
    $this->assertSame($expected, $this->makeDao($db)->getReportCopyrightSource(7));
  }

  public static function storedSources(): array
  {
    return [
      'no report settings' => [[], 'fossology'],
      'legacy null' => [['ri_copyright_source' => null], 'fossology'],
      'invalid stored setting' => [['ri_copyright_source' => 'invalid'], 'fossology'],
      'built-in source' => [['ri_copyright_source' => 'fossology'], 'fossology'],
      'ScanCode source' => [['ri_copyright_source' => 'scancode'], 'scancode'],
      'both sources' => [['ri_copyright_source' => 'both'], 'both']
    ];
  }

  public function testCopyrightSourceCanBeUpdated()
  {
    $db = M::mock(DbManager::class);
    $db->shouldReceive('getSingleRow')->once()
      ->with(M::type('string'), [7, 'scancode'], M::type('string'))->andReturn([]);
    $this->assertTrue($this->makeDao($db)->updateReportInfo(7, 'ri_copyright_source', 'scancode'));
  }

  public function testInvalidCopyrightSourceIsRejected()
  {
    $db = M::mock(DbManager::class);
    $db->shouldNotReceive('getSingleRow');
    $this->expectException(\UnexpectedValueException::class);
    $this->makeDao($db)->updateReportInfo(7, 'ri_copyright_source', 'invalid');
  }
}
