<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors
 SPDX-License-Identifier: GPL-2.0-only
*/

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

      $srcDir = dirname(dirname(dirname(__DIR__)));
      require_once($srcDir . '/lib/php/Plugin/FO_Plugin.php');
      require_once($srcDir . '/lib/php/common-plugin.php');
      require_once($srcDir . '/lib/php/common-ui.php');
      require_once($srcDir . '/www/ui/ajax-clearing-view.php');
    }

    $this->clearingView = (new \ReflectionClass('AjaxClearingView'))
      ->newInstanceWithoutConstructor();
  }

  /**
   * Get the text displayed inside the link of a clearing field.
   * @param string $text Stored text of the field
   * @return string
   */
  private function getPreview($text)
  {
    $method = new \ReflectionMethod('AjaxClearingView',
      'getBuildClearingsForSingleFile');
    $html = $method->invoke($this->clearingView, 1, 2, $text, 4);
    $this->assertSame(1, preg_match('/>([^<]*)<\/a>$/', $html, $matches));
    return $matches[1];
  }

  /**
   * @dataProvider previewProvider
   */
  public function testPreview($text, $expected)
  {
    $this->assertSame($expected, $this->getPreview($text));
  }

  public static function previewProvider()
  {
    return [
      'empty' => ['', 'Click to add'],
      'ascii' => ['plain English comment', 'plain English c...'],
      'japanese' => ["日本語\n改行", "日本語\n改行..."],
      'hindi' => ['यह एक परीक्षण टिप्पणी है', 'यह एक परीक्षण ट...'],
      'latin1' => ["\xe9t\xe9 caf\xe9 cr\xe8me br\xfbl\xe9e", 'été café crème ...'],
      'html' => ['<b>&</b> is escaped', '&lt;b&gt;&amp;&lt;/b&gt; is esc...'],
    ];
  }
}
