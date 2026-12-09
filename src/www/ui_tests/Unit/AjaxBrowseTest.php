<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Dao\FolderDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Dao\UserDao;
use Fossology\Lib\Test\TestPgDb;
use Fossology\Lib\Util\DataTablesUtility;
use Fossology\UI\Ajax\AjaxBrowse;
use Mockery as M;
use Symfony\Component\HttpFoundation\Request;

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class AjaxBrowseTest extends \PHPUnit\Framework\TestCase
{
  private $testDb;
  private $dbManager;
  private $groupId = 401;
  private $ajaxBrowse;

  protected function setUp() : void
  {
    $this->testDb = new TestPgDb('ajaxbrowse');
    $this->dbManager = &$this->testDb->getDbManager();
    $this->testDb->createPlainTables([
      'folder',
      'foldercontents',
      'upload',
      'upload_clearing',
      'perm_upload',
      'uploadtree'
    ]);

    $GLOBALS['SysConf'] = ['auth' => [Auth::GROUP_ID => $this->groupId]];
    $GLOBALS['Plugins'] = [];
    $GLOBALS['container'] = new class {
      public function get($name)
      {
        return new \stdClass();
      }
    };

    if (!class_exists(AjaxBrowse::class, false)) {
      $srcDir = dirname(dirname(dirname(__DIR__)));
      require_once($srcDir . '/lib/php/Plugin/FO_Plugin.php');
      require_once($srcDir . '/lib/php/common-plugin.php');
      require_once($srcDir . '/lib/php/common-ui.php');
      require_once($srcDir . '/www/ui/async/AjaxBrowse.php');
    }

    $userDao = M::mock(UserDao::class);
    $uploadDao = M::mock(UploadDao::class);
    $folderDao = new FolderDao($this->dbManager, $userDao, $uploadDao);

    $dataTablesUtility = M::mock(DataTablesUtility::class);
    $dataTablesUtility->shouldReceive('getSortingString')
      ->andReturn('ORDER BY upload.upload_pk ASC');

    $this->ajaxBrowse = (new \ReflectionClass(AjaxBrowse::class))
      ->newInstanceWithoutConstructor();
    $this->setPrivateProperty('dbManager', $this->dbManager);
    $this->setPrivateProperty('folderDao', $folderDao);
    $this->setPrivateProperty('dataTablesUtility', $dataTablesUtility);
    $this->setPrivateProperty('userPerm', Auth::PERM_WRITE);

    $this->seedBrowseData();
  }

  protected function tearDown() : void
  {
    M::close();
    $this->testDb->fullDestruct();
    $this->testDb = null;
    $this->dbManager = null;
  }

  private function setPrivateProperty($name, $value)
  {
    $prop = new \ReflectionProperty(AjaxBrowse::class, $name);
    $prop->setAccessible(true);
    $prop->setValue($this->ajaxBrowse, $value);
  }

  private function callGetListOfUploadsOfFolder(array $query)
  {
    $request = new Request($query);
    $method = new \ReflectionMethod(AjaxBrowse::class, 'getListOfUploadsOfFolder');
    $method->setAccessible(true);
    list($res, $displayCount, $totalCount) = $method->invoke($this->ajaxBrowse, $request);
    $rows = $this->dbManager->fetchAll($res);
    $this->dbManager->freeResult($res);
    $uploadIds = array_map('intval', array_column($rows, 'upload_pk'));
    return array($uploadIds, intval($displayCount), intval($totalCount));
  }

  private function seedBrowseData()
  {
    $folders = [
      [1, 'Software Repository'],
      [10, 'Parent'],
      [11, 'Child'],
      [12, 'Grandchild'],
      [20, 'Other']
    ];
    foreach ($folders as [$folderPk, $name]) {
      $this->dbManager->insertTableRow('folder', [
        'folder_pk' => $folderPk,
        'folder_name' => $name,
        'folder_desc' => $name
      ]);
    }

    $folderEdges = [
      [1, 1, 10],
      [2, 10, 11],
      [3, 11, 12],
      [4, 1, 20]
    ];
    foreach ($folderEdges as [$fcPk, $parent, $child]) {
      $this->dbManager->insertTableRow('foldercontents', [
        'foldercontents_pk' => $fcPk,
        'parent_fk' => $parent,
        'foldercontents_mode' => FolderDao::MODE_FOLDER,
        'child_id' => $child
      ]);
    }

    $uploads = [
      [101, 'alpha.tar', 'First package', 201, 'alpha-view.tar', 10, 10],
      [102, 'beta.zip', 'Special compliance archive', 202, 'beta-view.zip', 11, 11],
      [103, 'gamma.tgz', 'Nested utility', 203, 'gamma-custom-name.tgz', 12, 12],
      [104, 'delta.tar', 'Sibling folder upload', 204, 'delta.tar', 20, 13]
    ];
    foreach ($uploads as [$uploadPk, $filename, $desc, $pfilePk, $ufileName, $folderPk, $fcPk]) {
      $this->dbManager->insertTableRow('upload', [
        'upload_pk' => $uploadPk,
        'upload_filename' => $filename,
        'upload_desc' => $desc,
        'user_fk' => 1,
        'upload_mode' => 104,
        'public_perm' => Auth::PERM_READ,
        'pfile_fk' => $pfilePk
      ]);
      $this->dbManager->insertTableRow('uploadtree', [
        'uploadtree_pk' => $uploadPk + 1000,
        'upload_fk' => $uploadPk,
        'pfile_fk' => $pfilePk,
        'ufile_name' => $ufileName,
        'ufile_mode' => 536888320,
        'lft' => 1,
        'rgt' => 2
      ]);
      $this->dbManager->insertTableRow('foldercontents', [
        'foldercontents_pk' => $fcPk,
        'parent_fk' => $folderPk,
        'foldercontents_mode' => FolderDao::MODE_UPLOAD,
        'child_id' => $uploadPk
      ]);
    }

    // Link upload 103 in both folder 12 and 11 to verify deduplication.
    $this->dbManager->insertTableRow('foldercontents', [
      'foldercontents_pk' => 14,
      'parent_fk' => 11,
      'foldercontents_mode' => FolderDao::MODE_UPLOAD,
      'child_id' => 103
    ]);
  }

  public function testIncludeSubfoldersFilter()
  {
    list($directIds, $directDisplay, $directTotal) = $this->callGetListOfUploadsOfFolder([
      'folder' => 10,
      'includeSubfolders' => 0,
      'iDisplayStart' => 0,
      'iDisplayLength' => 50
    ]);
    $this->assertSame([101], $directIds);
    $this->assertSame(1, $directDisplay);
    $this->assertSame(1, $directTotal);

    list($recIds, $recDisplay, $recTotal) = $this->callGetListOfUploadsOfFolder([
      'folder' => 10,
      'includeSubfolders' => 1,
      'iDisplayStart' => 0,
      'iDisplayLength' => 50
    ]);
    $this->assertSame([101, 102, 103], $recIds);
    $this->assertSame(3, $recDisplay);
    $this->assertSame(3, $recTotal);
  }

  public function testSearchMatchesFilenameDescriptionAndUfileName()
  {
    list($descIds, $descDisplay, $descTotal) = $this->callGetListOfUploadsOfFolder([
      'folder' => 10,
      'includeSubfolders' => 1,
      'sSearch' => 'compliance',
      'iDisplayStart' => 0,
      'iDisplayLength' => 50
    ]);
    $this->assertSame([102], $descIds);
    $this->assertSame(1, $descDisplay);
    $this->assertSame(3, $descTotal);

    list($ufileIds, $ufileDisplay) = $this->callGetListOfUploadsOfFolder([
      'folder' => 10,
      'includeSubfolders' => 1,
      'sSearch' => 'custom-name',
      'iDisplayStart' => 0,
      'iDisplayLength' => 50
    ]);
    $this->assertSame([103], $ufileIds);
    $this->assertSame(1, $ufileDisplay);

    list($fileIds, $fileDisplay) = $this->callGetListOfUploadsOfFolder([
      'folder' => 10,
      'includeSubfolders' => 1,
      'sSearch' => 'ALPHA',
      'iDisplayStart' => 0,
      'iDisplayLength' => 50
    ]);
    $this->assertSame([101], $fileIds);
    $this->assertSame(1, $fileDisplay);

    list($outsideIds, $outsideDisplay) = $this->callGetListOfUploadsOfFolder([
      'folder' => 10,
      'includeSubfolders' => 1,
      'sSearch' => 'Sibling',
      'iDisplayStart' => 0,
      'iDisplayLength' => 50
    ]);
    $this->assertSame([], $outsideIds);
    $this->assertSame(0, $outsideDisplay);
  }
}
