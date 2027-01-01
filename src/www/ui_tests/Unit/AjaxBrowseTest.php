<?php
/*
 SPDX-FileCopyrightText: © 2026 Ritik Ahirwar
 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\Reflectory;
use Fossology\Lib\Util\DataTablesUtility;
use Fossology\UI\Ajax\AjaxBrowse;
use PHPUnit\Framework\TestCase;
use Psr\Container\ContainerInterface;
use Symfony\Component\HttpFoundation\Request;

require_once __DIR__ . '/../../../lib/php/common-plugin.php';

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class AjaxBrowseTest extends TestCase
{
  /** @dataProvider folderFilters */
  public function testFolderCounts($filters, $expectedQueries, $expectedDisplayed)
  {
    $countQueries = 0;
    $dbManager = $this->createStub(DbManager::class);
    $dbManager->method('getSingleRow')->willReturnCallback(
      function ($sql) use (&$countQueries) {
        if (stripos($sql, 'SELECT count(*)') === 0) {
          return ['count' => ++$countQueries === 1 ? 12 : 3];
        }
      }
    );

    $GLOBALS['SysConf'] = ['auth' => [Auth::GROUP_ID => 1]];
    $GLOBALS['Plugins'] = [];
    $GLOBALS['container'] = $this->createStub(ContainerInterface::class);
    $GLOBALS['container']->method('get')->willReturnMap([
      ['db.manager', $dbManager],
      ['utils.data_tables_utility', $this->createStub(DataTablesUtility::class)]
    ]);
    require_once __DIR__ . '/../../ui/async/AjaxBrowse.php';

    $request = new Request(['folder' => 1, 'iDisplayLength' => 10] + $filters);
    [, $displayed, $total] = Reflectory::invokeObjectsMethodnameWith(
      $GLOBALS['Plugins'][AjaxBrowse::NAME], 'getListOfUploadsOfFolder', [$request]
    );

    $this->assertSame($expectedQueries, $countQueries);
    $this->assertSame(12, $total);
    $this->assertSame($expectedDisplayed, $displayed);
  }

  public static function folderFilters()
  {
    return [
      'no filters' => [[], 1, 12],
      'cleared filters' => [['sSearch' => '', 'assigneeSelected' => '0', 'statusSelected' => '0'], 1, 12],
      'search' => [['sSearch' => 'example'], 2, 3],
      'assignee' => [['assigneeSelected' => '2'], 2, 3],
      'status' => [['statusSelected' => '1'], 2, 3]
    ];
  }
}
