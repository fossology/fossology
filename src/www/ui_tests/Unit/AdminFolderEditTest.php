<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Dao\FolderDao;
use Fossology\Lib\Db\DbManager;
use Mockery as M;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-parm.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-folders.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-ui.php');

/**
 * @class AdminFolderEditTest
 * @brief Regression tests for folder access checks in folder_properties::Output()
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class AdminFolderEditTest extends \PHPUnit\Framework\TestCase
{
  /** @var M\MockInterface|FolderDao */
  private $folderDao;

  /** @var M\MockInterface|DbManager */
  private $dbManager;

  /** @var folder_properties */
  private $plugin;

  /** @var int */
  private $userId = 7;

  protected function setUp(): void
  {
    $this->folderDao = M::mock(FolderDao::class);
    $this->dbManager = M::mock(DbManager::class);

    $folderDao = $this->folderDao;
    $dbManager = $this->dbManager;

    $GLOBALS['SysConf'] = ['auth' => ['UserId' => $this->userId]];
    $GLOBALS['Plugins'] = [];
    $GLOBALS['container'] = new class($folderDao, $dbManager) {
      private $services;
      public function __construct($folderDao, $dbManager)
      {
        $this->services = [
          'dao.folder' => $folderDao,
          'db.manager' => $dbManager,
        ];
      }
      public function get($name)
      {
        return $this->services[$name] ?? new \stdClass();
      }
    };

    $_SESSION[Auth::USER_ID] = $this->userId;
    $_SESSION['Folder'] = 10;
    $_SERVER['REQUEST_URI'] = '/repo/?mod=folder_properties';
    $_GET = [];
    $_POST = [];

    if (!class_exists('folder_properties', false)) {
      require_once(__DIR__ . '/../../ui/admin-folder-edit.php');
    }

    $this->plugin = (new \ReflectionClass('folder_properties'))
      ->newInstanceWithoutConstructor();
    $prop = new \ReflectionProperty('folder_properties', 'dbManager');
    $prop->setValue($this->plugin, $this->dbManager);
  }

  protected function tearDown(): void
  {
    $_GET = [];
    $_POST = [];
    M::close();
  }

  public function testOutputRejectsInaccessibleOldFolderId(): void
  {
    $_POST = [
      'oldfolderid' => '99',
      'newname' => 'Renamed',
      'newdesc' => 'Tampered',
    ];
    $this->folderDao->shouldReceive('isFolderAccessible')
      ->once()
      ->with(99, $this->userId)
      ->andReturn(false);
    $this->dbManager->shouldNotReceive('getSingleRow');

    $result = $this->plugin->Output();

    $this->assertSame('<h2>Permission Denied</h2>', $result);
  }

  public function testOutputRejectsInaccessibleSelectFolderId(): void
  {
    $_GET = ['selectfolderid' => '42'];
    $this->folderDao->shouldReceive('isFolderAccessible')
      ->once()
      ->with(42, $this->userId)
      ->andReturn(false);
    $this->dbManager->shouldNotReceive('getSingleRow');

    $result = $this->plugin->Output();

    $this->assertSame('<h2>Permission Denied</h2>', $result);
  }

  public function testOutputRejectsNonExistentOldFolderIdWithSameError(): void
  {
    $_POST = [
      'oldfolderid' => '999999',
      'newname' => 'DoesNotExist',
    ];
    $this->folderDao->shouldReceive('isFolderAccessible')
      ->once()
      ->with(999999, $this->userId)
      ->andReturn(false);
    $this->dbManager->shouldNotReceive('getSingleRow');

    $result = $this->plugin->Output();

    $this->assertSame('<h2>Permission Denied</h2>', $result);
  }

  public function testOutputAllowsAccessibleOldFolderIdAndIgnoresForeignSelectFolderId(): void
  {
    $GLOBALS['Plugins'] = [];
    $plugin = M::mock('folder_properties[Edit,renderString]');
    $prop = new \ReflectionProperty('folder_properties', 'dbManager');
    $prop->setValue($plugin, $this->dbManager);

    $_GET = ['selectfolderid' => '42'];
    $_POST = [
      'oldfolderid' => '10',
      'newname' => 'ValidRename',
      'newdesc' => 'ValidDesc',
    ];
    $this->folderDao->shouldReceive('isFolderAccessible')
      ->once()
      ->with(10, $this->userId)
      ->andReturn(true);
    $this->folderDao->shouldReceive('getFolderTreeCte')
      ->once()
      ->with(10)
      ->andReturn('WITH RECURSIVE folder_tree AS (SELECT 1)');
    $plugin->shouldReceive('Edit')
      ->once()
      ->with(10, 'ValidRename', 'ValidDesc')
      ->andReturn(1);
    $this->dbManager->shouldReceive('getSingleRow')
      ->once()
      ->with(M::type('string'), [10], M::type('string'))
      ->andReturn([
        'folder_pk' => 10,
        'folder_name' => 'ValidRename',
        'folder_desc' => 'ValidDesc',
      ]);
    $this->dbManager->shouldReceive('prepare')->once();
    $this->dbManager->shouldReceive('execute')->once()->andReturn('res');
    $this->dbManager->shouldReceive('fetchArray')->once()->andReturn(false);
    $plugin->shouldReceive('renderString')
      ->once()
      ->with('admin-folder-edit-form.html.twig', M::on(function ($vars) {
        return $vars['folder_name'] === 'ValidRename'
          && $vars['folder_desc'] === 'ValidDesc';
      }))
      ->andReturn('rendered-form');

    $result = $plugin->Output();

    $this->assertSame('rendered-form', $result);
    $varsProp = new \ReflectionProperty('FO_Plugin', 'vars');
    $vars = $varsProp->getValue($plugin);
    $this->assertSame('Folder Properties changed', $vars['message']);
  }
}
