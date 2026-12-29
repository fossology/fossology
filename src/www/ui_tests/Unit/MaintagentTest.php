<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class MaintagentTest extends \PHPUnit\Framework\TestCase
{
  private $maintagent;

  protected function setUp(): void
  {
    $GLOBALS['SysConf'] = [
      'SYSCONFIG' => ['PATMaxPostExpiryRetention' => 30]
    ];
    $GLOBALS['Plugins'] = [];
    $GLOBALS['container'] = new class {
      public function get($name)
      {
        return new \stdClass();
      }
    };

    $srcDir = dirname(dirname(dirname(__DIR__)));
    require_once($srcDir . '/lib/php/Plugin/FO_Plugin.php');
    require_once($srcDir . '/lib/php/common-plugin.php');
    require_once($srcDir . '/maintagent/ui/maintagent.php');

    $this->maintagent = (new \ReflectionClass('maintagent'))
      ->newInstanceWithoutConstructor();
  }

  public static function optionsProvider()
  {
    return [
      'no value options' => [['T', 'D'], '-T -D'],
      'token cleanup first' => [['t', 'T', 'D'], '-t30 -T -D'],
      'token cleanup last' => [['T', 'D', 't'], '-T -D -t30'],
      'gold and log files' => [['o', 'l'], '-o2025-01-01 -l2025-02-02'],
      'nothing selected' => [[], '']
    ];
  }

  /**
   * @dataProvider optionsProvider
   */
  public function testGetAgentArguments($options, $expected)
  {
    $method = new \ReflectionMethod('maintagent', 'getAgentArguments');
    $method->setAccessible(true);
    $this->assertSame($expected, $method->invoke($this->maintagent, [
      'options' => array_combine($options, $options),
      'goldDate' => '2025-01-01',
      'logsDate' => '2025-02-02'
    ]));
  }
}
