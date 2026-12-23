<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Auth\Auth;
use Symfony\Component\HttpFoundation\Request;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-menu.php');

/**
 * @class ChangeLicenseBulkTest
 * @brief Test for ChangeLicenseBulk::isAddToCustomPhraseAllowed()
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 *
 * Custom phrases apply to every group, so a bulk scan may add one only for an
 * admin, also when a user who is not an admin sends the parameter.
 */
class ChangeLicenseBulkTest extends \PHPUnit\Framework\TestCase
{
  /** @var ChangeLicenseBulk */
  private $plugin;

  protected function setUp(): void
  {
    if (!class_exists('ChangeLicenseBulk', false)) {
      $GLOBALS['SysConf'] = [];
      $GLOBALS['container'] = new class {
        public function get($name)
        {
          return new \stdClass();
        }
      };
      global $MenuList, $Plugins;
      $MenuList = array();
      $Plugins = array();
      require_once(__DIR__ . '/../../ui/change-license-bulk.php');
    }
    // Bypass the plugin constructor, the check needs no state.
    $this->plugin = (new \ReflectionClass('ChangeLicenseBulk'))
      ->newInstanceWithoutConstructor();
  }

  protected function tearDown(): void
  {
    unset($_SESSION[Auth::USER_LEVEL]);
  }

  /**
   * @return array [user level, addToCustomPhrase, expected result]
   */
  public static function permissionProvider()
  {
    return [
      'admin asks' => [Auth::PERM_ADMIN, '1', true],
      'admin does not ask' => [Auth::PERM_ADMIN, '0', false],
      'admin, parameter missing' => [Auth::PERM_ADMIN, null, false],
      'clearing admin asks' => [Auth::PERM_CADMIN, '1', false],
      'write user asks' => [Auth::PERM_WRITE, '1', false],
      'no session level' => [null, '1', false],
    ];
  }

  /**
   * @dataProvider permissionProvider
   */
  public function testOnlyAdminsMayAddCustomPhrases($userLevel, $addToCustomPhrase, $expected)
  {
    if ($userLevel !== null) {
      $_SESSION[Auth::USER_LEVEL] = $userLevel;
    }
    $parameters = $addToCustomPhrase === null ? [] :
      ['addToCustomPhrase' => $addToCustomPhrase];
    $request = new Request([], $parameters);

    $this->assertSame($expected, $this->plugin->isAddToCustomPhraseAllowed($request));
  }
}
