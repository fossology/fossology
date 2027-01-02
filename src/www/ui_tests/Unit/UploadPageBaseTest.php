<?php
/*
 SPDX-FileCopyrightText: Ac 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Dao\FolderDao;
use Mockery as M;
use Symfony\Component\HttpFoundation\Request;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-menu.php');
require_once(__DIR__ . '/../../ui/page/UploadPageBase.php');

/**
 * Minimal UploadPageBase implementation for testing folder validation.
 */
class TestUploadPage extends \Fossology\UI\Page\UploadPageBase
{
  protected function handleUpload(Request $request)
  {
    return array(true, '', '');
  }

  protected function handleView(Request $request, $vars)
  {
    return null;
  }

  public function isFolderAccessible(Request $request)
  {
    return $this->isUploadFolderAccessible($request);
  }
}

/**
 * @class UploadPageBaseTest
 * @brief Test folder accessibility validation for UI upload pages
 */
class UploadPageBaseTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestUploadPage */
  private $page;
  /** @var array|false */
  private $originalSysConf;

  protected function setUp(): void
  {
    $this->originalSysConf = array_key_exists('SysConf', $GLOBALS) ? $GLOBALS['SysConf'] : false;
    $GLOBALS['SysConf'] = array('auth' => array(Auth::USER_ID => 7));

    $this->page = (new \ReflectionClass(TestUploadPage::class))
      ->newInstanceWithoutConstructor();
    $folderDao = M::mock(FolderDao::class);
    $property = new \ReflectionProperty(\Fossology\UI\Page\UploadPageBase::class, 'folderDao');
    $property->setValue($this->page, $folderDao);
  }

  protected function tearDown(): void
  {
    if ($this->originalSysConf === false) {
      unset($GLOBALS['SysConf']);
    } else {
      $GLOBALS['SysConf'] = $this->originalSysConf;
    }
    M::close();
  }

  private function folderDao()
  {
    $property = new \ReflectionProperty(\Fossology\UI\Page\UploadPageBase::class, 'folderDao');
    return $property->getValue($this->page);
  }

  public function testEmptyFolderIsLeftToUploadPageValidation()
  {
    $this->folderDao()->shouldNotReceive('isFolderAccessible');

    $request = new Request(array(), array('folder' => ''));
    $this->assertTrue($this->page->isFolderAccessible($request));
  }

  public function testAccessibleFolderIsAccepted()
  {
    $this->folderDao()->shouldReceive('isFolderAccessible')
      ->once()->with(42, 7)->andReturn(true);

    $request = new Request(array(), array('folder' => '42'));
    $this->assertTrue($this->page->isFolderAccessible($request));
  }

  public function testInaccessibleFolderIsRejected()
  {
    $this->folderDao()->shouldReceive('isFolderAccessible')
      ->once()->with(42, 7)->andReturn(false);

    $request = new Request(array(), array('folder' => '42'));
    $this->assertFalse($this->page->isFolderAccessible($request));
  }
}
