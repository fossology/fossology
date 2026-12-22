<?php
/*
 SPDX-FileCopyrightText: © 2026 Denish Shiroya <denishshiroya22@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\AgentRef;
use Mockery as M;
use PHPUnit\Framework\TestCase;
use Symfony\Component\DependencyInjection\ContainerBuilder;

class ReportCopyrightResultsTest extends TestCase
{
  protected function tearDown(): void
  {
    M::close();
    unset($GLOBALS['container']);
  }

  /** @dataProvider copyrightSources */
  public function testSelectedCopyrightSources($source, $agents, $internal,
    $scancode, $manual, $expected, $expectedTables)
  {
    $agentDao = M::mock(AgentDao::class);
    $agentDao->shouldReceive('arsTableExists')->andReturn(true);
    $agentDao->shouldReceive('getRunningAgentIds')->andReturn([]);
    foreach (['copyright', 'reso', 'scancode'] as $name) {
      $entries = isset($agents[$name]) ?
        [['agent_id' => $agents[$name], 'agent_rev' => 'test']] : [];
      $agentDao->shouldReceive('getSuccessfulAgentEntries')->with($name, 7)
        ->andReturn($entries);
      if ($entries) {
        $agentDao->shouldReceive('getCurrentAgentRef')->with($name)
          ->andReturn(new AgentRef($agents[$name], $name, 'test'));
      }
    }
    $uploadDao = M::mock(UploadDao::class);
    $uploadDao->shouldReceive('getReportCopyrightSource')->with(7)->andReturn($source);
    $uploadDao->shouldReceive('getUploadtreeTableName')->with(7)->andReturn('uploadtree_a');
    $copyrightDao = M::mock(CopyrightDao::class);
    $tables = [];
    foreach (['copyright' => ['statement', $internal],
      'scancode_copyright' => ['scancode_statement', $scancode]] as $table => $data) {
      $copyrightDao->shouldReceive('getScannerEntries')
        ->with($table, 'uploadtree_a', 7, $data[0], M::type('string'))
        ->andReturnUsing(function () use (&$tables, $table, $data) {
          $tables[] = $table;
          return array_map(function ($text) {
            return ['uploadtree_pk' => 101, 'content' => $text];
          }, $data[1]);
        });
    }
    $copyrightDao->shouldReceive('getEditedEntries')
      ->with('copyright_decision', 'uploadtree_a', 7, null)
      ->andReturn(array_map(function ($text) {
        return ['uploadtree_pk' => 101, 'textfinding' => $text];
      }, $manual));
    $container = M::mock(ContainerBuilder::class);
    $container->shouldReceive('get')->with('dao.agent')->andReturn($agentDao);
    $container->shouldReceive('get')->with('dao.upload')->andReturn($uploadDao);
    $container->shouldReceive('get')->with('dao.copyright')->andReturn($copyrightDao);
    foreach (['db.manager', 'dao.license', 'dao.clearing'] as $service) {
      $container->shouldReceive('get')->with($service)->andReturn(null);
    }
    $GLOBALS['container'] = $container;
    $files = [];
    (new ReportUtils())->addCopyrightResults($files, 7);
    $this->assertSame($expected, isset($files[101]) ? $files[101]->getCopyrights() : []);
    $this->assertSame($expectedTables, $tables);
  }

  public static function copyrightSources(): array
  {
    return [
      'default keeps built-in findings' => ['fossology', ['copyright' => 11, 'scancode' => 22],
        ['Internal'], ['ScanCode'], ['Manual'], ['Internal', 'Manual'], ['copyright']],
      'ScanCode-only upload' => ['scancode', ['scancode' => 22],
        [], ['ScanCode'], [], ['ScanCode'], ['scancode_copyright']],
      'ScanCode selection excludes built-in scanner' => ['scancode', ['copyright' => 11, 'scancode' => 22],
        ['Internal'], ['ScanCode'], ['Manual'], ['ScanCode', 'Manual'], ['scancode_copyright']],
      'both sources deduplicate per file' => ['both', ['copyright' => 11, 'scancode' => 22],
        ['Shared', 'Internal'], ['Shared', 'ScanCode'], ['Shared', 'Manual'],
        ['Shared', 'Internal', 'ScanCode', 'Manual'], ['copyright', 'scancode_copyright']],
      'manual findings survive without a scanner' => ['scancode', [],
        [], [], ['Manual'], ['Manual'], []],
      'default does not implicitly include ScanCode' => ['fossology', ['scancode' => 22],
        [], ['ScanCode'], [], [], []],
      'both works when only ScanCode ran' => ['both', ['scancode' => 22],
        [], ['ScanCode'], [], ['ScanCode'], ['scancode_copyright']],
      'REUSE scanner findings remain available' => ['fossology', ['copyright' => 11, 'reso' => 33],
        ['REUSE and internal'], [], [], ['REUSE and internal'], ['copyright']]
    ];
  }
}
