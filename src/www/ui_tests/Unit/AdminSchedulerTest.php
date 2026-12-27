<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors
 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class AdminSchedulerTest extends \PHPUnit\Framework\TestCase
{
  protected function setUp(): void
  {
    $GLOBALS['Plugins'] = [];
    $GLOBALS['container'] = new class {
      public function get($name)
      {
        return new \stdClass();
      }
    };
    $src = dirname(__DIR__, 3);
    require_once "$src/lib/php/Auth/Auth.php";
    require_once "$src/lib/php/Plugin/Plugin.php";
    require_once "$src/lib/php/Plugin/FO_Plugin.php";
    require_once "$src/lib/php/common-plugin.php";
    require_once "$src/lib/php/common-parm.php";
    require_once "$src/lib/php/common-active.php";
    require_once "$src/www/ui/admin-scheduler.php";
  }

  private function statusMessage($response)
  {
    $_SERVER['REQUEST_URI'] = '/?mod=admin_scheduler';
    $_GET = ['operation' => 'status', 'job_list' => '0'];
    $plugin = $this->getMockBuilder(admin_scheduler::class)
      ->disableOriginalConstructor()
      ->onlyMethods(['OperationSubmit', 'JobListOption'])
      ->getMock();
    $plugin->operation_array = [];
    $plugin->method('OperationSubmit')->willReturn($response);
    $plugin->method('JobListOption')->willReturn('');
    $plugin->Output();
    $vars = new ReflectionProperty($plugin, 'vars');
    return $vars->getValue($plugin)['message'];
  }

  public function testSchedulerLevels()
  {
    $header = 'scheduler:10446 revision:6b2305 daemon:1 jobs:1 log:/tmp/log port:24693';
    $job = "job:12 verbose:7\n<br>";
    foreach ([3 => 7, 2 => 3, 1 => 1] as $level => $mask) {
      $this->assertStringEndsWith("$header verbose:$level (mask $mask)\n<br>$job",
        $this->statusMessage("$header verbose:$mask\n<br>$job"));
    }
  }

  public function testOtherStatusValuesAreUnchanged()
  {
    foreach (["scheduler:10446 jobs:0 port:24693 verbose:952", "scheduler:10446 jobs:0 port:24693 verbose:31",
              "scheduler:10446 jobs:0 port:24693 verbose:0", "job:12 verbose:7"] as $line) {
      $response = "$line\n<br>";
      $this->assertStringEndsWith($response, $this->statusMessage($response));
    }
  }
}
