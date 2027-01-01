<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors
 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Db\DbManager;
use Mockery as M;

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class UiBrowseTest extends \PHPUnit\Framework\TestCase
{
  private $browse;

  protected function setUp(): void
  {
    $GLOBALS['SysConf'] = ['auth' => ['GroupId' => 1]];
    $GLOBALS['Plugins'] = [];
    $_SERVER['REQUEST_URI'] = '/repo/';
    $GLOBALS['container'] = new class {
      public function get($name)
      {
        return new \stdClass();
      }
    };

    $srcDir = dirname(dirname(dirname(__DIR__)));
    require_once($srcDir . '/lib/php/Plugin/FO_Plugin.php');
    require_once($srcDir . '/lib/php/common-plugin.php');
    require_once($srcDir . '/lib/php/common-menu.php');
    require_once($srcDir . '/lib/php/common-parm.php');
    require_once($srcDir . '/lib/php/common-dir.php');
    require_once($srcDir . '/www/ui/ui-browse.php');

    $this->browse = (new \ReflectionClass('ui_browse'))
      ->newInstanceWithoutConstructor();
    $this->browse->Name = 'browse';
  }

  protected function tearDown(): void
  {
    M::close();
  }

  public function testItemActionLinksShareOneCellPerRow()
  {
    menu_insert("Browse-Pfile::View", 3, "view");
    menu_insert("Browse-Pfile::Compare", 2, "compare");
    menu_insert("Browse-Pfile::Tag", 1, "admin_tag");

    $dbManager = M::mock(DbManager::class);
    $dbManager->shouldReceive('prepare', 'execute', 'freeResult');
    $dbManager->shouldReceive('fetchArray')->andReturn(false);
    $dbManager->shouldReceive('fetchAll')->andReturn([
      ['uploadtree_pk' => 2, 'ufile_name' => 'file.c', 'ufile_mode' => 0],
      ['uploadtree_pk' => 3, 'ufile_name' => 'a.tar', 'ufile_mode' => 1 << 29],
      ['uploadtree_pk' => 4, 'ufile_name' => 'dir', 'ufile_mode' => 1 << 29 | 0040000],
    ]);
    $GLOBALS['container'] = M::mock();
    $GLOBALS['container']->shouldReceive('get')->with('db.manager')
      ->andReturn($dbManager);

    $html = $this->browse->ShowItem(1, 1, 'summary', 1, 'uploadtree');

    libxml_use_internal_errors(true);
    $document = new \DOMDocument();
    $document->loadHTML($html);
    $xpath = new \DOMXPath($document);
    $links = [];
    foreach ($xpath->query('//tr') as $row) {
      $cells = $xpath->query('td', $row);
      $this->assertCount(2, $cells);
      $links[] = array_map(function ($span) {
        return $span->textContent;
      }, iterator_to_array(
        $xpath->query("span[@class='text-nowrap']", $cells->item(1))));
    }

    $this->assertSame([
      ['[View]', '[Tag]'],
      ['[View]', '[Compare]', '[Tag]'],
      ['[Compare]', '[Tag]'],
    ], $links);
  }
}
