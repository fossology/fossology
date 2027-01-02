<?php
/*
 SPDX-FileCopyrightText: © 2026 Denish Shiroya <denishshiroya22@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\UploadDao;
use Mockery as M;
use PHPUnit\Framework\TestCase;
use Twig\Environment;
use Twig\Loader\ArrayLoader;
use Twig\Loader\ChainLoader;
use Twig\Loader\FilesystemLoader;
use Twig\TwigFilter;

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class ReportCopyrightConfigTest extends TestCase
{
  protected function tearDown(): void
  {
    M::close();
    $_POST = [];
    $_GET = [];
  }

  /** @dataProvider sourceInputs */
  public function testServerValidatesSourceSelection($input, $expected, $invalid)
  {
    $srcDir = dirname(__DIR__, 4);
    $GLOBALS['SysConf'] = [];
    $GLOBALS['container'] = new class {
      public function get($name)
      {
        return new \stdClass();
      }
    };
    require_once $srcDir . '/lib/php/Plugin/FO_Plugin.php';
    require_once $srcDir . '/lib/php/common-plugin.php';
    require_once $srcDir . '/lib/php/common-menu.php';
    require_once $srcDir . '/lib/php/common-parm.php';
    require_once $srcDir . '/www/ui/ui-report-conf.php';
    $page = (new \ReflectionClass('ui_report_conf'))->newInstanceWithoutConstructor();
    $dao = M::mock(UploadDao::class);
    $dao->shouldReceive('getReportCopyrightSource')->with(7)->andReturn('scancode');
    $property = new \ReflectionProperty('ui_report_conf', 'uploadDao');
    $property->setValue($page, $dao);
    $_GET = [];
    $_POST = $input === null ? [] : ['copyrightSource' => $input];
    $method = new \ReflectionMethod('ui_report_conf', 'getCopyrightSourceFromRequest');
    $this->assertSame($expected, $method->invoke($page, 7));
    $vars = new \ReflectionProperty('ui_report_conf', 'vars');
    $this->assertSame($invalid, !empty($vars->getValue($page)['message']));
  }

  public static function sourceInputs(): array
  {
    return [
      'built-in selection' => ['fossology', 'fossology', false],
      'ScanCode selection' => ['scancode', 'scancode', false],
      'both sources' => ['both', 'both', false],
      'older form preserves stored source' => [null, 'scancode', false],
      'unknown source is rejected' => ['unknown', 'scancode', true],
      'array input is rejected' => [['scancode'], 'scancode', true]
    ];
  }

  public function testConfigurationShowsTheSavedSource()
  {
    $templates = dirname(__DIR__, 4) . '/www/ui/template';
    $twig = new Environment(new ChainLoader([
      new ArrayLoader(['include/base.html.twig' => '{% block content %}{% endblock %}']),
      new FilesystemLoader($templates)
    ]));
    $twig->addFilter(new TwigFilter('trans', function ($text) {
      return $text;
    }));
    foreach (['fossology', 'scancode', 'both'] as $source) {
      $html = $twig->render('ui-report-conf.html.twig', ['copyrightSource' => $source]);
      $dom = new \DOMDocument();
      @$dom->loadHTML($html);
      $selected = (new \DOMXPath($dom))->query('//select[@name="copyrightSource"]/option[@selected]');
      $this->assertCount(1, $selected);
      $this->assertSame($source, $selected->item(0)->getAttribute('value'));
    }
  }
}
