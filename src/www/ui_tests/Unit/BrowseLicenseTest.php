<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\Reflectory;
use Fossology\UI\Page\BrowseLicense;
use Mockery as M;
use Symfony\Component\HttpFoundation\RedirectResponse;

require_once(dirname(__DIR__, 3) . '/lib/php/Test/Reflectory.php');
require_once(dirname(__DIR__, 3) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(__DIR__, 3) . '/lib/php/common-plugin.php');
require_once(dirname(__DIR__, 3) . '/lib/php/common-parm.php');
require_once(dirname(__DIR__, 3) . '/lib/php/common-dir.php');

/**
 * @class BrowseLicenseTest
 * @brief Regression tests for BrowseLicense::getUploadHist()
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class BrowseLicenseTest extends \PHPUnit\Framework\TestCase
{
  /** @var int */
  private $assertCountBefore;

  /** @var BrowseLicense */
  private $browseLicense;

  /** @var M\MockInterface|UploadDao */
  private $uploadDao;

  /** @var M\MockInterface|AgentDao */
  private $agentDao;

  /** @var M\MockInterface|DbManager */
  private $dbManager;

  protected function setUp(): void
  {
    $GLOBALS['SysConf'] = ['auth' => ['GroupId' => 2]];
    $GLOBALS['Plugins'] = [];
    $_SERVER['REQUEST_URI'] = '/repo/';

    $this->dbManager = M::mock(DbManager::class);
    $this->dbManager->shouldReceive('prepare')->andReturnNull();
    $this->dbManager->shouldReceive('execute')->andReturn('res');
    $this->dbManager->shouldReceive('fetchArray')->andReturn(false);
    $this->dbManager->shouldReceive('freeResult')->andReturnNull();

    $dbManager = $this->dbManager;
    $container = new class($dbManager) {
      private $dbManager;

      public function __construct($dbManager)
      {
        $this->dbManager = $dbManager;
      }

      public function get($name)
      {
        if ($name === 'db.manager') {
          return $this->dbManager;
        }
        return new \stdClass();
      }
    };
    $GLOBALS['container'] = $container;

    if (!class_exists(BrowseLicense::class, false)) {
      require_once(__DIR__ . '/../../ui/page/BrowseLicense.php');
    }

    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
    $this->browseLicense = (new \ReflectionClass(BrowseLicense::class))
      ->newInstanceWithoutConstructor();

    $this->uploadDao = M::mock(UploadDao::class);
    $this->agentDao = M::mock(AgentDao::class);
    $this->agentDao->shouldReceive('arsTableExists')->andReturn(false);

    Reflectory::setObjectsProperty($this->browseLicense, 'container', $container);
    Reflectory::setObjectsProperty($this->browseLicense, 'uploadDao', $this->uploadDao);
    Reflectory::setObjectsProperty($this->browseLicense, 'agentDao', $this->agentDao);
  }

  protected function tearDown(): void
  {
    $this->addToAssertionCount(\Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    M::close();
  }

  /**
   * @test
   * -# Call getUploadHist() directly (REST API path) for a single-file upload
   *    where handle() was never invoked and uploadtree_tablename is empty.
   * -# Verify getUploadEntry() receives the table name from ItemTreeBounds
   *    and a RedirectResponse is returned for the single non-directory item.
   */
  public function testGetUploadHistUsesBoundsTableNameForSingleFile()
  {
    $bounds = new ItemTreeBounds(42, 'uploadtree_a', 7, 1, 2);

    $this->uploadDao->shouldReceive('countNonArtifactDescendants')
      ->with($bounds, false)->once()->andReturn(0);
    $this->uploadDao->shouldReceive('getUploadEntry')
      ->with(42, 'uploadtree_a')->once()
      ->andReturn([
        'uploadtree_pk' => 42,
        'ufile_mode' => 0100644,
        'tablename' => 'uploadtree_a'
      ]);

    $result = $this->browseLicense->getUploadHist($bounds);

    $this->assertInstanceOf(RedirectResponse::class, $result);
  }

  /**
   * @test
   * -# Call getUploadHist() directly for an empty directory item.
   * -# Verify getUploadEntry() receives the table name from ItemTreeBounds
   *    and no redirect is returned.
   */
  public function testGetUploadHistUsesBoundsTableNameForEmptyDirectory()
  {
    $bounds = new ItemTreeBounds(99, 'uploadtree_a', 7, 1, 2);

    $this->uploadDao->shouldReceive('countNonArtifactDescendants')
      ->with($bounds, false)->once()->andReturn(0);
    $this->uploadDao->shouldReceive('getUploadEntry')
      ->with(99, 'uploadtree_a')->once()
      ->andReturn([
        'uploadtree_pk' => 99,
        'ufile_mode' => (1 << 18) | 0040755,
        'tablename' => 'uploadtree_a'
      ]);

    $result = $this->browseLicense->getUploadHist($bounds);

    $this->assertIsArray($result);
    $this->assertSame(0, $result['iTotalRecords']);
  }
}
