<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Test\Reflectory;
use Symfony\Component\HttpFoundation\JsonResponse;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Test/Reflectory.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class AjaxClearingViewTest extends \PHPUnit\Framework\TestCase
{
  private $clearingView;

  protected function setUp(): void
  {
    if (!class_exists('AjaxClearingView', false)) {
      $GLOBALS['SysConf'] = ['auth' => ['GroupId' => 1]];
      $GLOBALS['Plugins'] = [];
      $GLOBALS['container'] = new class {
        public function get($name)
        {
          return new \stdClass();
        }
      };

      require_once(__DIR__ . '/../../ui/ajax-clearing-view.php');
    }

    $this->clearingView =
      (new \ReflectionClass('AjaxClearingView'))->newInstanceWithoutConstructor();
  }

  public static function provideMultibyteValues()
  {
    return [
      'japanese with newline' => [
        "日本語\n改行",
        "日本語\n改行...",
        "日本語\n改行",
      ],
      'long multibyte truncated cleanly' => [
        "あいうえおかきくけこさしすせそたちつてと",
        "あいうえおかきくけこさしすせそ...",
        "あいうえおかきくけこさしすせそたちつてと",
      ],
      'latin1 bytes converted to utf8' => [
        "\xE9",
        "é...",
        "é",
      ],
      'html special characters' => [
        "It's <tag> & \"ok\"",
        "It&#039;s &lt;tag&gt; &amp; &quot;o...",
        "It&amp;#039;s &amp;lt;tag&amp;gt; &amp;amp; &amp;quot;ok&amp;quot;",
      ],
    ];
  }

  /**
   * @dataProvider provideMultibyteValues
   */
  public function testGetBuildClearingsForSingleFileProducesValidUtf8Json($input, $expectedLabel, $expectedTitle)
  {
    $html = Reflectory::invokeObjectsMethodnameWith(
      $this->clearingView,
      'getBuildClearingsForSingleFile',
      [10, 42, $input, 4]
    );

    $this->assertTrue(mb_check_encoding($html, 'UTF-8'));
    $this->assertStringContainsString(">$expectedLabel</a>", $html);
    $this->assertStringContainsString("title='$expectedTitle'", $html);

    $response = new JsonResponse(['aaData' => [[$html]]]);
    $this->assertJson((string) $response->getContent());
  }

  public function testGetBuildClearingsForSingleFileEmptyAndMissingLicenseText()
  {
    $html = Reflectory::invokeObjectsMethodnameWith(
      $this->clearingView,
      'getBuildClearingsForSingleFile',
      [10, 42, '', 2, 2]
    );

    $this->assertStringContainsString("style='color:red;font-weight:bold;'", $html);
    $this->assertStringContainsString("title=''", $html);
    $this->assertStringContainsString(">Click to add</a>", $html);
  }
}
