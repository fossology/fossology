<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors
 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\BusinessRules\ClearingDecisionFilter;
use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Test\Reflectory;
use Mockery as M;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Test/Reflectory.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class UIExportListTest extends \PHPUnit\Framework\TestCase
{
  private $exportList;

  protected function setUp(): void
  {
    if (!class_exists('UIExportList', false)) {
      $GLOBALS['SysConf'] = ['auth' => ['GroupId' => 1]];
      $GLOBALS['Plugins'] = [];
      $GLOBALS['container'] = new class {
        public function get($name)
        {
          return new \stdClass();
        }
      };

      require_once(__DIR__ . '/../../ui/ui-export-list.php');
    }

    $GLOBALS['SysConf']['auth']['GroupId'] = 1;
    $this->exportList =
      (new \ReflectionClass('UIExportList'))->newInstanceWithoutConstructor();
  }

  protected function tearDown(): void
  {
    M::close();
  }

  public function testCopyrightExclusionMatchesFullPath()
  {
    $treeDao = M::mock(TreeDao::class);
    $paths = [
      41 => 'archive/tests/test.c',
      42 => 'archive/tests/unit/sample.c',
      43 => 'archive/src/main.c',
      44 => 'archive/src/tests.c',
      45 => 'archive/src/other.c',
    ];

    foreach ($paths as $id => $filePath) {
      $treeDao->shouldReceive('getFullPath')
        ->with($id, 'uploadtree')->once()
        ->andReturn($filePath);
    }

    Reflectory::setObjectsProperty($this->exportList, 'treeDao', $treeDao);

    $lines = [];
    $uploadtreePkToFilePath = [];

    Reflectory::invokeObjectsMethodnameWith(
      $this->exportList,
      'updateCopyrightList',
      [
        &$lines,
        &$uploadtreePkToFilePath,
        [
          ['uploadtree_pk' => 41, 'content' => 'Excluded file'],
          ['uploadtree_pk' => 43, 'content' => 'Included file'],
          ['uploadtree_pk' => 44, 'content' => 'Excluded filename'],
        ],
        -1,
        'uploadtree',
        'content',
        'tests',
      ]
    );

    Reflectory::invokeObjectsMethodnameWith(
      $this->exportList,
      'updateCopyrightList',
      [
        &$lines,
        &$uploadtreePkToFilePath,
        [
          ['uploadtree_pk' => 42, 'textfinding' => 'Excluded edited file'],
          ['uploadtree_pk' => 45, 'textfinding' => 'Included edited file'],
        ],
        -1,
        'uploadtree',
        'textfinding',
        'tests',
      ]
    );

    $this->assertSame(
      ['archive/src/main.c', 'archive/src/other.c'],
      array_keys($lines)
    );
    $this->assertSame(
      [
        43 => 'archive/src/main.c',
        45 => 'archive/src/other.c',
      ],
      $uploadtreePkToFilePath
    );
  }

  public function testNestedFolderFilterRemovesOnlyTheLicensedFile()
  {
    $bounds = new ItemTreeBounds(30, 'uploadtree', 1, 10, 20);

    $treeDao = M::mock(TreeDao::class);
    $treeDao->shouldReceive('getFullPath')
      ->with(41, 'uploadtree')->once()
      ->andReturn('archive/nested/ModernDbManager.php');
    $treeDao->shouldReceive('getFullPath')
      ->with(42, 'uploadtree')->once()
      ->andReturn('archive/nested/DbManager.php');
    Reflectory::setObjectsProperty($this->exportList, 'treeDao', $treeDao);

    $clearingDao = M::mock(ClearingDao::class);
    $clearingDao->shouldReceive('getFileClearingsFolder')->once()->andReturn([]);
    Reflectory::setObjectsProperty($this->exportList, 'clearingDao', $clearingDao);
    Reflectory::setObjectsProperty(
      $this->exportList,
      'clearingFilter',
      new ClearingDecisionFilter()
    );

    $licenseDao = M::mock(LicenseDao::class);
    $licenseDao->shouldReceive('getLicensesPerFileNameForAgentId')
      ->once()
      ->withArgs(function ($actualBounds, $agents, $includeSubfolders, $exclude,
        $ignore, $decisions, $includeTreeId) use ($bounds) {
        return $actualBounds === $bounds
          && $agents === []
          && $includeSubfolders === true
          && $exclude === ''
          && $ignore === true
          && $decisions === []
          && $includeTreeId === true;
      })
      ->andReturn([
        // The DAO path is relative to the selected nested folder.
        'DbManager.php' => [
          'scanResults' => ['MIT'],
          'uploadtree_pk' => [42],
        ],
      ]);
    Reflectory::setObjectsProperty($this->exportList, 'licenseDao', $licenseDao);

    $lines = [];
    $uploadtreePkToFilePath = [];
    // Keep the prefix-matching sibling first, as the old substring search did.
    $copyrights = [
      ['uploadtree_pk' => 41, 'content' => 'Modern file copyright'],
      ['uploadtree_pk' => 42, 'content' => 'Licensed file copyright'],
    ];

    Reflectory::invokeObjectsMethodnameWith(
      $this->exportList,
      'updateCopyrightList',
      [
        &$lines,
        &$uploadtreePkToFilePath,
        $copyrights,
        -1,
        'uploadtree',
        'content',
      ]
    );

    Reflectory::invokeObjectsMethodnameWith(
      $this->exportList,
      'removeCopyrightWithLicense',
      [
        &$lines,
        $uploadtreePkToFilePath,
        $bounds,
        [],
        '',
      ]
    );

    $this->assertArrayNotHasKey('archive/nested/DbManager.php', $lines);
    $this->assertArrayHasKey('archive/nested/ModernDbManager.php', $lines);
    $this->assertSame(
      'Modern file copyright',
      $lines['archive/nested/ModernDbManager.php'][0]['content']
    );
  }
}
