<?php
/*
 SPDX-FileCopyrightText: © 2027 Pranav Kaushik
 SPDX-License-Identifier: GPL-2.0-only
*/

use Mockery as M;

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class UiDownloadTest extends \PHPUnit\Framework\TestCase
{
  private $file;

  protected function setUp(): void
  {
    $session = M::mock('session');
    $session->shouldReceive('save');
    $logger = M::mock('logger');
    $logger->shouldReceive('pushHandler');
    $container = M::mock('container');
    $container->shouldReceive('get')->andReturnUsing(
      function ($name) use ($session, $logger) {
        $services = ['session' => $session, 'logger' => $logger];
        return $services[$name] ?? new \stdClass();
      });
    $GLOBALS['container'] = $container;
    $GLOBALS['Plugins'] = [];

    $srcDir = dirname(dirname(dirname(__DIR__)));
    require_once($srcDir . '/lib/php/Plugin/FO_Plugin.php');
    require_once($srcDir . '/lib/php/common-plugin.php');
    require_once($srcDir . '/www/ui/ui-download.php');

    $this->file = tempnam(sys_get_temp_dir(), 'download');
    file_put_contents($this->file, 'content');
  }

  protected function tearDown(): void
  {
    unlink($this->file);
    M::close();
  }

  private function getDisposition($name)
  {
    $plugin = (new \ReflectionClass('ui_download'))
      ->newInstanceWithoutConstructor();
    return $plugin->getDownload($this->file, $name)
      ->headers->get('Content-Disposition');
  }

  public function testAsciiNameIsUnchanged()
  {
    $this->assertSame('attachment; filename=report.txt',
      $this->getDisposition('report.txt'));
  }

  public function testNonAsciiNameHasAsciiFallback()
  {
    $this->assertSame(
      "attachment; filename=______.c; filename*=utf-8''" . rawurlencode('日本.c'),
      $this->getDisposition('日本.c'));
  }
}
