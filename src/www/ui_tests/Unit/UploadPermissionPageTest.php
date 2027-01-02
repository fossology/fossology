<?php
/*
 SPDX-FileCopyrightText: © 2026 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Dao\FolderDao;
use Fossology\Lib\Dao\UploadPermissionDao;
use Fossology\Lib\Test\Reflectory;
use Mockery as M;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Test/Reflectory.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-menu.php');

if (!function_exists('FolderListUploads_perm')) {
  function FolderListUploads_perm($folderId, $perm)
  {
    return $GLOBALS['__test_upload_list'] ?? [];
  }
}

/**
 * @class UploadPermissionPageTest
 * @brief Test for UploadPermissionPage::insertPermission(), covering the
 *        broken upload membership check fix
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 *
 * Regression coverage for: insertPermission() must confirm the target
 * upload id is actually present in the caller's accessible upload list,
 * not merely that the list is non-empty. Before the fix, the loop only
 * checked truthiness of each entry's own upload_pk, so any non-empty
 * but unrelated list let the caller change permissions on an arbitrary
 * upload id they were never shown to have access to.
 */
class UploadPermissionPageTest extends \PHPUnit\Framework\TestCase
{
  /** @var int */
  private $assertCountBefore;
  /** @var UploadPermissionPage */
  private $page;

  protected function setUp(): void
  {
    if (!class_exists('UploadPermissionPage', false)) {
      $GLOBALS['SysConf'] = [];
      $GLOBALS['container'] = new class {
        public function get($name)
        {
          return new \stdClass();
        }
      };
      require_once(__DIR__ . '/../../ui/page/UploadPermissionPage.php');
    }

    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();

    global $MenuList, $Plugins;
    $MenuList = array();
    $Plugins = array();

    // Bypass DefaultPlugin::__construct(): insertPermission() only needs
    // uploadPermDao, which is injected directly in each test below.
    $this->page = (new \ReflectionClass('UploadPermissionPage'))->newInstanceWithoutConstructor();
  }

  protected function tearDown(): void
  {
    $this->addToAssertionCount(\Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    M::close();
  }

  private function accessibleUploadList()
  {
    return [
      ['upload_pk' => 11, 'name' => 'owned-upload-a.zip'],
      ['upload_pk' => 12, 'name' => 'owned-upload-b.zip'],
    ];
  }

  /**
   * @test
   * -# Call insertPermission() for an upload id that is not present in
   *    the caller's accessible upload list, only unrelated ids are.
   * -# Check that it throws instead of granting the permission. This is
   *    the exact scenario from the reported vulnerability, a non-empty
   *    but unrelated list must not authorize an arbitrary upload id.
   */
  public function testRejectsUploadNotInAccessibleList()
  {
    $unrelatedUploadId = 999;

    $uploadPermDao = M::mock(UploadPermissionDao::class);
    $uploadPermDao->shouldNotReceive('insertPermission');
    Reflectory::setObjectsProperty($this->page, 'uploadPermDao', $uploadPermDao);

    $this->expectException(\Exception::class);
    $this->expectExceptionMessage('This upload is missing or inaccessible');

    $this->page->insertPermission(4, $unrelatedUploadId, Auth::PERM_ADMIN,
      $this->accessibleUploadList());
  }

  /**
   * @test
   * -# Call insertPermission() for an upload id that genuinely is one of
   *    the entries in the accessible upload list.
   * -# Check that the permission is granted for that exact upload id.
   */
  public function testGrantsPermissionForUploadInAccessibleList()
  {
    $groupId = 4;
    $accessibleUploadId = 12;
    $permission = Auth::PERM_WRITE;

    $uploadPermDao = M::mock(UploadPermissionDao::class);
    $uploadPermDao->shouldReceive('insertPermission')
      ->withArgs([$accessibleUploadId, $groupId, $permission])->once();
    Reflectory::setObjectsProperty($this->page, 'uploadPermDao', $uploadPermDao);

    $this->page->insertPermission($groupId, $accessibleUploadId, $permission,
      $this->accessibleUploadList());
  }

  /**
   * @test
   * -# Call insertPermission() with an empty accessible upload list.
   * -# Check that it still throws, the pre-existing empty-list guard
   *    must keep working after the fix.
   */
  public function testRejectsWhenAccessibleListIsEmpty()
  {
    $uploadPermDao = M::mock(UploadPermissionDao::class);
    $uploadPermDao->shouldNotReceive('insertPermission');
    Reflectory::setObjectsProperty($this->page, 'uploadPermDao', $uploadPermDao);

    $this->expectException(\Exception::class);
    $this->expectExceptionMessage('This upload is missing or inaccessible');

    $this->page->insertPermission(4, 12, Auth::PERM_ADMIN, []);
  }

  private function setUpEditPermissionsPage(array $editableUploads)
  {
    $GLOBALS['SysConf']['auth'][Auth::USER_ID] = 2;
    $GLOBALS['__test_upload_list'] = $editableUploads;

    $rootFolder = new class {
      public function getId()
      {
        return 1;
      }
    };
    $folderDao = M::mock(FolderDao::class);
    $folderDao->shouldReceive('getRootFolder')->with(2)->andReturn($rootFolder);
    Reflectory::setObjectsProperty($this->page, 'folderDao', $folderDao);
  }

  /**
   * @test
   * -# Call editPermissionsForUpload() with a perm_upload_pk for an upload not
   *    present in the user's editable upload list.
   * -# Check that updatePermissionId() is never called and an exception is thrown.
   */
  public function testEditPermissionsRejectsUpdateForUneditableUpload()
  {
    $this->setUpEditPermissionsPage($this->accessibleUploadList());

    $uploadPermDao = M::mock(UploadPermissionDao::class);
    $uploadPermDao->shouldNotReceive('updatePermissionId');
    Reflectory::setObjectsProperty($this->page, 'uploadPermDao', $uploadPermDao);

    $this->expectException(\Exception::class);
    $this->expectExceptionMessage('This upload is missing or inaccessible');

    $this->page->editPermissionsForUpload(true, 1, 999, 0, 77, Auth::PERM_ADMIN, 0, 0, -1);
  }

  /**
   * @test
   * -# Call editPermissionsForUpload() with an editable upload but a perm_upload_pk
   *    that does not belong to that upload.
   * -# Check that updatePermissionId() is never called and an exception is thrown.
   */
  public function testEditPermissionsRejectsMismatchedPermUploadId()
  {
    $this->setUpEditPermissionsPage($this->accessibleUploadList());

    $uploadPermDao = M::mock(UploadPermissionDao::class);
    $uploadPermDao->shouldReceive('getPermissionGroups')->with(12)->once()->andReturn([
      4 => ['perm_upload_pk' => 55, 'perm' => Auth::PERM_READ],
    ]);
    $uploadPermDao->shouldNotReceive('updatePermissionId');
    Reflectory::setObjectsProperty($this->page, 'uploadPermDao', $uploadPermDao);

    $this->expectException(\Exception::class);
    $this->expectExceptionMessage('This permission entry does not belong to the selected upload');

    $this->page->editPermissionsForUpload(true, 1, 12, 0, 999, Auth::PERM_ADMIN, 0, 0, -1);
  }

  /**
   * @test
   * -# Call editPermissionsForUpload() to change public_perm on an upload not
   *    present in the user's editable upload list.
   * -# Check that setPublicPermission() is never called and an exception is thrown.
   */
  public function testEditPermissionsRejectsPublicPermForUneditableUpload()
  {
    $this->setUpEditPermissionsPage($this->accessibleUploadList());

    $uploadPermDao = M::mock(UploadPermissionDao::class);
    $uploadPermDao->shouldNotReceive('setPublicPermission');
    Reflectory::setObjectsProperty($this->page, 'uploadPermDao', $uploadPermDao);

    $this->expectException(\Exception::class);
    $this->expectExceptionMessage('This upload is missing or inaccessible');

    $this->page->editPermissionsForUpload(true, 1, 999, 0, 0, 0, 0, 0, Auth::PERM_ADMIN);
  }

  /**
   * @test
   * -# Call editPermissionsForUpload() with an editable upload and matching perm_upload_pk.
   * -# Check that updatePermissionId() is called with the expected arguments.
   */
  public function testEditPermissionsAllowsUpdateForEditableUpload()
  {
    $this->setUpEditPermissionsPage($this->accessibleUploadList());

    $uploadPermDao = M::mock(UploadPermissionDao::class);
    $uploadPermDao->shouldReceive('getPermissionGroups')->with(12)->once()->andReturn([
      4 => ['perm_upload_pk' => 55, 'perm' => Auth::PERM_READ],
    ]);
    $uploadPermDao->shouldReceive('updatePermissionId')->withArgs([55, Auth::PERM_ADMIN])->once();
    Reflectory::setObjectsProperty($this->page, 'uploadPermDao', $uploadPermDao);

    $res = $this->page->editPermissionsForUpload(true, 1, 12, 0, 55, Auth::PERM_ADMIN, 0, 0, -1);
    $this->assertEquals(12, $res['upload_pk']);
  }
}
