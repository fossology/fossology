<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Agent\Copyright\UI\TextFindingsAjax;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Test\Reflectory;
use Fossology\Lib\Test\TestPgDb;
use Fossology\Lib\Util\DataTablesUtility;
use Mockery as M;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Test/Reflectory.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-parm.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/copyright/ui/HistogramBase.php');

/**
 * @class TextFindingsAjaxTest
 * @brief Test the User Findings tab in the Copyright Browser
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class TextFindingsAjaxTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb */
  private $testDb;
  /** @var TextFindingsAjax */
  private $textFindings;

  protected function setUp(): void
  {
    $this->testDb = new TestPgDb('textfindings');
    $this->testDb->createPlainTables(['uploadtree', 'copyright_decision']);
    $this->testDb->createInheritedTables(['uploadtree_a']);
    $dbManager = $this->testDb->getDbManager();
    $dbManager->insertTableRow('uploadtree_a', ['uploadtree_pk' => 2,
      'upload_fk' => 1, 'pfile_fk' => 4, 'lft' => 2, 'rgt' => 3,
      'ufile_mode' => 0, 'ufile_name' => 'a.c']);
    foreach (['Copyright Foo Inc', 'Copyright Bar Ltd'] as $key => $text) {
      $dbManager->insertTableRow('copyright_decision', [
        'copyright_decision_pk' => $key + 1, 'user_fk' => 1, 'pfile_fk' => 4,
        'clearing_decision_type_fk' => 5, 'textfinding' => $text,
        'hash' => hash('sha256', $text), 'is_enabled' => 'true']);
    }

    $uploadDao = M::mock(UploadDao::class);
    $uploadDao->shouldReceive('getLeftAndRight')->andReturn([1, 10]);
    $uploadDao->shouldReceive('isEditable')->andReturn(true);
    $container = M::mock('Container');
    $container->shouldReceive('get')->andReturnUsing(
      function ($name) use ($dbManager, $uploadDao) {
        $services = ['utils.data_tables_utility' => new DataTablesUtility(),
          'dao.upload' => $uploadDao, 'db.manager' => $dbManager];
        return $services[$name] ?? null;
      });
    $GLOBALS['container'] = $container;

    // Loading copyright-hist.php would register the plugin. Only the default
    // sort order it inherits from HistogramBase is needed here.
    if (!class_exists('CopyrightHistogram', false)) {
      class_alias(HistogramBase::class, 'CopyrightHistogram');
    }
    $this->textFindings = new TextFindingsAjax('uploadtree_a');
  }

  protected function tearDown(): void
  {
    $this->testDb->fullDestruct();
    $this->testDb = null;
    M::close();
  }

  private function search($pattern, $isInverse)
  {
    $_GET = ['sSearch' => $pattern, 'isInverse' => $isInverse,
      'iDisplayStart' => '0', 'iDisplayLength' => '10'];
    list($rows, $displayed, $total) = Reflectory::invokeObjectsMethodnameWith(
      $this->textFindings, 'getTextFindings',
      [1, 2, 'copyFindings', 'uploadtree_a', '', true]);
    $this->assertEquals(count($rows), $displayed);
    $this->assertEquals(2, $total);
    return array_column($rows, 'textfinding');
  }

  public function testSearchReturnsMatchingFindings()
  {
    $this->assertEquals(['Copyright Foo Inc'], $this->search('foo', 'false'));
  }

  public function testInverseSearchReturnsOtherFindings()
  {
    $this->assertEquals(['Copyright Bar Ltd'], $this->search('foo', 'true'));
  }

  public function testQueryCountDoesNotGrowWithPageSize()
  {
    $GLOBALS['SysConf'] = [];
    $_SERVER['REQUEST_URI'] = '/repo/';
    $dbManager = $this->testDb->getDbManager();
    $queryCount = fn() => array_sum(
      Reflectory::getObjectsProperty($dbManager, 'queryCount'));
    $counts = [];

    foreach ([1, 2] as $size) {
      $_GET = ['item' => '2', 'sEcho' => '1', 'iDisplayStart' => '0',
        'iDisplayLength' => (string) $size];
      $before = $queryCount();
      $response = $this->textFindings->doGetData('copyFindings', 1);
      $counts[$size] = $queryCount() - $before;
      $data = json_decode($response->getContent(), true);
      $this->assertCount($size, $data['aaData']);
    }
    $this->assertSame($counts[1], $counts[2]);
  }
}
