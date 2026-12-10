<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Db\DbManager;
use Mockery as M;
use Monolog\Handler\BrowserConsoleHandler;

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class DbMigrateEncodingTest extends \PHPUnit\Framework\TestCase
{
  protected function tearDown(): void
  {
    M::close();
  }

  public function testCommonContainerSkipsBrowserConsoleHandlerInCli()
  {
    if (!file_exists(dirname(__DIR__) . '/services.xml')) {
      $this->markTestSkipped('services.xml not generated');
    }
    require(dirname(__DIR__) . '/common-container.php');

    $logger = $GLOBALS['container']->get('logger');
    foreach ($logger->getHandlers() as $handler) {
      $this->assertNotInstanceOf(BrowserConsoleHandler::class, $handler);
    }
  }

  public function testStartRecodingTablesUsesKeysetPagination()
  {
    require_once(dirname(__DIR__, 4) . '/install/db/dbmigrate_3.7-3.8.php');

    $tmpDir = sys_get_temp_dir() . '/foss_unicode_test_' . uniqid();
    $agentDir = $tmpDir . '/copyright/agent';
    mkdir($agentDir, 0755, true);
    $mockTool = $agentDir . '/fo_unicode_clean';
    file_put_contents($mockTool, "#!/bin/sh\ncat\n");
    chmod($mockTool, 0755);

    try {
      $dbManager = M::mock(DbManager::class);
      $dbManager->shouldReceive('getSingleRow')
        ->with('SHOW client_encoding;', [], M::any())
        ->once()
        ->andReturn(['client_encoding' => 'UTF8']);
      $dbManager->shouldReceive('queryOnce')
        ->with("SET client_encoding = 'SQL_ASCII';")
        ->once();
      $dbManager->shouldReceive('queryOnce')
        ->with("SET client_encoding = 'UTF8';")
        ->once();

      foreach (ENCODE_TABLES as $table) {
        $dbManager->shouldReceive('getSingleRow')
          ->with(
            "SELECT count(*) AS cnt FROM $table  WHERE (content IS NOT NULL AND content != '');",
            [],
            M::any()
          )
          ->once()
          ->andReturn(['cnt' => $table === 'copyright' ? '3' : '0']);
      }

      $dbManager->shouldReceive('getRows')
        ->with(
          M::pattern('/copyright_pk > \$1 ORDER BY copyright_pk LIMIT \$2;/'),
          [0, MAX_ROW_SIZE],
          M::any()
        )
        ->once()
        ->andReturn([
          ['id' => '10', 'content' => 'Copyright A'],
          ['id' => '25', 'content' => 'Copyright B'],
        ]);

      $dbManager->shouldReceive('getRows')
        ->with(
          M::pattern('/copyright_pk > \$1 ORDER BY copyright_pk LIMIT \$2;/'),
          [25, MAX_ROW_SIZE],
          M::any()
        )
        ->once()
        ->andReturn([
          ['id' => '40', 'content' => 'Copyright C'],
        ]);

      $dbManager->shouldReceive('getRows')
        ->with(
          M::pattern('/copyright_pk > \$1 ORDER BY copyright_pk LIMIT \$2;/'),
          [40, MAX_ROW_SIZE],
          M::any()
        )
        ->once()
        ->andReturn([]);

      foreach (['author', 'ecc', 'keyword'] as $emptyTable) {
        $dbManager->shouldReceive('getRows')
          ->with(
            M::pattern('/' . $emptyTable . '_pk > \$1/'),
            [0, MAX_ROW_SIZE],
            M::any()
          )
          ->once()
          ->andReturn([]);
      }

      ob_start();
      startRecodingTables($dbManager, $tmpDir);
      $output = ob_get_clean();

      $this->assertStringContainsString('Recoding 3 records from copyright table', $output);
    } finally {
      @unlink($mockTool);
      @rmdir($agentDir);
      @rmdir($tmpDir . '/copyright');
      @rmdir($tmpDir);
    }
  }
}
