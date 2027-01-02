<?php
/*
 SPDX-FileCopyrightText: © 2027 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Util;

use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Db\DbManager;
use Mockery as M;

class CopyrightListerTest extends \PHPUnit\Framework\TestCase
{
  private const UPLOAD_ID = 7;
  private const ITEM_ID = 13;
  private const AGENT_ID = 42;
  private const UPLOADTREE_TABLE = 'uploadtree_a';
  private const OUTER_STMT = 'Fossology\Lib\Util\CopyrightLister::getCopyrightList.loopThroughAllRecordsInTree';

  /** @var DbManager|M\MockInterface */
  private $dbManager;
  /** @var UploadDao|M\MockInterface */
  private $uploadDao;
  /** @var TreeDao|M\MockInterface */
  private $treeDao;
  /** @var CopyrightDao|M\MockInterface */
  private $copyrightDao;
  /** @var AgentDao|M\MockInterface */
  private $agentDao;
  /** @var mixed */
  private $previousContainer;
  /** @var bool */
  private $hadContainer = false;

  protected function setUp() : void
  {
    global $container;
    $this->hadContainer = array_key_exists('container', $GLOBALS);
    if ($this->hadContainer) {
      $this->previousContainer = $container;
    }

    $container = M::mock('ContainerBuilder');
    $this->dbManager = M::mock(DbManager::class);
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);
    $this->copyrightDao = M::mock(CopyrightDao::class);
    $this->agentDao = M::mock(AgentDao::class);

    $container->shouldReceive('get')->with('db.manager')->andReturn($this->dbManager);
    $container->shouldReceive('get')->with('dao.upload')->andReturn($this->uploadDao);
    $container->shouldReceive('get')->with('dao.tree')->andReturn($this->treeDao);
    $container->shouldReceive('get')->with('dao.copyright')->andReturn($this->copyrightDao);
    $container->shouldReceive('get')->with('dao.agent')->andReturn($this->agentDao);
  }

  protected function tearDown() : void
  {
    global $container;
    if ($this->hadContainer) {
      $container = $this->previousContainer;
    } else {
      unset($GLOBALS['container']);
    }
    $this->addToAssertionCount(M::getContainer()->mockery_getExpectationCount());
    M::close();
  }

  /**
   * @param array<int, array<string, mixed>> $copyrightEntries
   * @param array<int, array<string, mixed>> $treeRows
   * @param string|null $expectedType
   * @param int $expectedModeMask
   * @param int $left
   * @param int $right
   * @return void
   */
  private function expectListingQueries(
    array $copyrightEntries,
    array $treeRows,
    $expectedType = null,
    $expectedModeMask = 3 << 28,
    $left = 1,
    $right = 20
  ) : void
  {
    $bounds = new ItemTreeBounds(self::ITEM_ID, self::UPLOADTREE_TABLE, self::UPLOAD_ID, $left, $right);
    $expectedExtraWhere = 'agent_fk=' . self::AGENT_ID . ' AND lft>' . $left . ' AND rgt<' . $right;
    $fakeResult = new \stdClass();

    $this->agentDao->shouldReceive('agentARSList')
      ->once()
      ->with('copyright_ars', self::UPLOAD_ID, 1)
      ->andReturn(array(array('agent_fk' => self::AGENT_ID)));

    $this->uploadDao->shouldReceive('getUploadtreeTableName')
      ->once()
      ->with(self::UPLOAD_ID)
      ->andReturn(self::UPLOADTREE_TABLE);

    $this->uploadDao->shouldReceive('getItemTreeBounds')
      ->once()
      ->with(self::ITEM_ID, self::UPLOADTREE_TABLE)
      ->andReturn($bounds);

    $this->copyrightDao->shouldReceive('getAllEntries')
      ->once()
      ->with(
        'copyright',
        self::UPLOAD_ID,
        self::UPLOADTREE_TABLE,
        $expectedType,
        false,
        null,
        $expectedExtraWhere
      )
      ->andReturn($copyrightEntries);

    $this->dbManager->shouldReceive('prepare')
      ->once()
      ->with(self::OUTER_STMT, M::on(function ($sql) {
        return is_string($sql)
          && strpos($sql, 'FROM ' . self::UPLOADTREE_TABLE) !== false
          && strpos($sql, 'upload_fk=$1') !== false
          && strpos($sql, 'lft>$2') !== false
          && strpos($sql, 'rgt<$3') !== false
          && strpos($sql, '(ufile_mode & $4) = 0') !== false
          && strpos($sql, 'ORDER BY uploadtree_pk') !== false;
      }));

    $this->dbManager->shouldReceive('execute')
      ->once()
      ->with(self::OUTER_STMT, array(self::UPLOAD_ID, $left, $right, $expectedModeMask))
      ->andReturn($fakeResult);

    $fetchReturns = $treeRows;
    $fetchReturns[] = false;
    $this->dbManager->shouldReceive('fetchArray')
      ->with($fakeResult)
      ->times(count($fetchReturns))
      ->andReturnValues($fetchReturns);

    $this->dbManager->shouldReceive('freeResult')
      ->once()
      ->with($fakeResult);

    foreach ($treeRows as $row) {
      $this->treeDao->shouldReceive('getFullPath')
        ->once()
        ->with($row['uploadtree_pk'], self::UPLOADTREE_TABLE, 0)
        ->andReturn('pkg/' . $row['ufile_name']);
    }
  }

  /**
   * @param CopyrightLister $lister
   * @param mixed $itemId
   * @return string
   */
  private function captureGetCopyrightList(CopyrightLister $lister, $itemId = self::ITEM_ID) : string
  {
    ob_start();
    try {
      $lister->getCopyrightList($itemId, self::UPLOAD_ID);
      return (string) ob_get_contents();
    } finally {
      ob_end_clean();
    }
  }

  /**
   * @return array<string, array{0: mixed}>
   */
  public static function emptyItemIdProvider() : array
  {
    return array(
      'null item id' => array(null),
      'zero item id' => array(0),
      'empty string item id' => array(''),
    );
  }

  /**
   * @dataProvider emptyItemIdProvider
   * @param mixed $emptyItemId
   */
  public function testGetCopyrightListResolvesParentWhenItemIdIsEmpty($emptyItemId) : void
  {
    $lister = new CopyrightLister();
    $this->uploadDao->shouldReceive('getUploadParent')
      ->once()
      ->with(self::UPLOAD_ID)
      ->andReturn(self::ITEM_ID);

    $rows = array(
      array('uploadtree_pk' => 101, 'ufile_name' => 'a.c', 'lft' => 2, 'rgt' => 3),
    );
    $entries = array(
      array('uploadtree_pk' => 101, 'content' => 'Copyright A'),
    );
    $this->expectListingQueries($entries, $rows);

    $output = $this->captureGetCopyrightList($lister, $emptyItemId);
    $this->assertSame("pkg/a.c: Copyright A\n", $output);
  }

  public function testGetCopyrightListReturnsErrorWhenNoAgentFound() : void
  {
    $lister = new CopyrightLister();
    $this->agentDao->shouldReceive('agentARSList')
      ->once()
      ->with('copyright_ars', self::UPLOAD_ID, 1)
      ->andReturn(false);

    $this->uploadDao->shouldNotReceive('getUploadParent');
    $this->uploadDao->shouldNotReceive('getUploadtreeTableName');
    $this->uploadDao->shouldNotReceive('getItemTreeBounds');
    $this->copyrightDao->shouldNotReceive('getAllEntries');
    $this->dbManager->shouldNotReceive('prepare');

    $output = $this->captureGetCopyrightList($lister);
    $this->assertSame("No data available \nno valid copyright agent found", $output);
  }

  public function testGetCopyrightListResolvesParentBeforeCheckingAgent() : void
  {
    $lister = new CopyrightLister();
    $this->uploadDao->shouldReceive('getUploadParent')
      ->once()
      ->with(self::UPLOAD_ID)
      ->andReturn(self::ITEM_ID);
    $this->agentDao->shouldReceive('agentARSList')
      ->once()
      ->with('copyright_ars', self::UPLOAD_ID, 1)
      ->andReturn(false);

    $this->uploadDao->shouldNotReceive('getUploadtreeTableName');
    $this->uploadDao->shouldNotReceive('getItemTreeBounds');
    $this->copyrightDao->shouldNotReceive('getAllEntries');
    $this->dbManager->shouldNotReceive('prepare');

    $output = $this->captureGetCopyrightList($lister, 0);
    $this->assertSame("No data available \nno valid copyright agent found", $output);
  }

  public function testGetCopyrightListJoinsMultipleEntriesAndHandlesEmptyResults() : void
  {
    $lister = new CopyrightLister();
    $rows = array(
      array('uploadtree_pk' => 101, 'ufile_name' => 'multi.c', 'lft' => 2, 'rgt' => 3),
      array('uploadtree_pk' => 102, 'ufile_name' => 'empty.c', 'lft' => 4, 'rgt' => 5),
    );
    $entries = array(
      array('uploadtree_pk' => 101, 'content' => 'Copyright A'),
      array('uploadtree_pk' => 101, 'content' => 'Copyright B'),
    );
    $this->expectListingQueries($entries, $rows);

    $output = $this->captureGetCopyrightList($lister);
    $this->assertSame("pkg/multi.c: Copyright A, Copyright B\npkg/empty.c: \n", $output);
  }

  public function testGetCopyrightListWithNoTreeRowsPrintsNothing() : void
  {
    $lister = new CopyrightLister();
    $this->expectListingQueries(array(), array());

    $output = $this->captureGetCopyrightList($lister);
    $this->assertSame('', $output);
  }

  /**
   * @return array<string, array{0: string, 1: string|null}>
   */
  public static function typeFilterProvider() : array
  {
    return array(
      'empty string maps to null' => array('', null),
      'all maps to null' => array('all', null),
      'statement passed through' => array('statement', 'statement'),
      'email passed through' => array('email', 'email'),
      'url passed through' => array('url', 'url'),
    );
  }

  /**
   * @dataProvider typeFilterProvider
   * @param string $configuredType
   * @param string|null $expectedDaoType
   */
  public function testSetTypeMapsFilterForCopyrightDao($configuredType, $expectedDaoType) : void
  {
    $lister = new CopyrightLister();
    $lister->setType($configuredType);
    $this->expectListingQueries(array(), array(), $expectedDaoType);

    $output = $this->captureGetCopyrightList($lister);
    $this->assertSame('', $output);
  }

  /**
   * @return array<string, array{0: mixed, 1: int}>
   */
  public static function containerInclusionProvider() : array
  {
    return array(
      'false excludes containers' => array(false, 3 << 28),
      'zero excludes containers' => array(0, 3 << 28),
      'true includes containers' => array(true, 1 << 28),
      'one includes containers' => array(1, 1 << 28),
    );
  }

  /**
   * @dataProvider containerInclusionProvider
   * @param mixed $includeContainer
   * @param int $expectedModeMask
   */
  public function testSetContainerInclusionSelectsModeMask($includeContainer, $expectedModeMask) : void
  {
    $lister = new CopyrightLister();
    $lister->setContainerInclusion($includeContainer);
    $this->expectListingQueries(array(), array(), null, $expectedModeMask);

    $output = $this->captureGetCopyrightList($lister);
    $this->assertSame('', $output);
  }

  /**
   * @return array<string, array{0: mixed, 1: mixed, 2: string}>
   */
  public static function copyrightFilterProvider() : array
  {
    return array(
      'default minus one values show all files' => array(
        -1,
        -1,
        "pkg/a.c: Copyright A\npkg/b.c: Copyright B\npkg/c.c: Copyright C\npkg/none.c: \n",
      ),
      'both empty strings show all files' => array(
        '',
        '',
        "pkg/a.c: Copyright A\npkg/b.c: Copyright B\npkg/c.c: Copyright C\npkg/none.c: \n",
      ),
      'empty include shows only files without copyright' => array(
        '',
        -1,
        "pkg/none.c: \n",
      ),
      'empty include with non-empty exclude shows empty and non-matching copyrights' => array(
        '',
        'a',
        "pkg/b.c: Copyright B\npkg/c.c: Copyright C\npkg/none.c: \n",
      ),
      'empty exclude shows only files with copyright' => array(
        -1,
        '',
        "pkg/a.c: Copyright A\npkg/b.c: Copyright B\npkg/c.c: Copyright C\n",
      ),
      'empty exclude overrides non-empty include' => array(
        'a',
        '',
        "pkg/a.c: Copyright A\npkg/b.c: Copyright B\npkg/c.c: Copyright C\n",
      ),
      'include matches case-insensitively' => array(
        'a',
        -1,
        "pkg/a.c: Copyright A\n",
      ),
      'exclude hides matching files case-insensitively and empty copyrights' => array(
        -1,
        'b',
        "pkg/a.c: Copyright A\npkg/c.c: Copyright C\n",
      ),
      'both include and exclude set keeps matching include without exclude' => array(
        'a',
        'b',
        "pkg/a.c: Copyright A\n",
      ),
    );
  }

  /**
   * @dataProvider copyrightFilterProvider
   * @param mixed $including
   * @param mixed $excluding
   * @param string $expectedOutput
   */
  public function testCopyrightIncludeAndExcludeFilters($including, $excluding, $expectedOutput) : void
  {
    $lister = new CopyrightLister();
    $lister->setIncludingCopyright($including);
    $lister->setExcludingCopyright($excluding);

    $rows = array(
      array('uploadtree_pk' => 101, 'ufile_name' => 'a.c', 'lft' => 2, 'rgt' => 3),
      array('uploadtree_pk' => 102, 'ufile_name' => 'b.c', 'lft' => 4, 'rgt' => 5),
      array('uploadtree_pk' => 103, 'ufile_name' => 'c.c', 'lft' => 6, 'rgt' => 7),
      array('uploadtree_pk' => 104, 'ufile_name' => 'none.c', 'lft' => 8, 'rgt' => 9),
    );
    $entries = array(
      array('uploadtree_pk' => 101, 'content' => 'Copyright A'),
      array('uploadtree_pk' => 102, 'content' => 'Copyright B'),
      array('uploadtree_pk' => 103, 'content' => 'Copyright C'),
    );
    $this->expectListingQueries($entries, $rows);

    $output = $this->captureGetCopyrightList($lister);
    $this->assertSame($expectedOutput, $output);
  }

  public function testCopyrightIncludeAndExcludeFiltersExcludeWhenBothTermsMatch() : void
  {
    $lister = new CopyrightLister();
    $lister->setIncludingCopyright('a');
    $lister->setExcludingCopyright('b');

    $rows = array(
      array('uploadtree_pk' => 101, 'ufile_name' => 'a.c', 'lft' => 2, 'rgt' => 3),
      array('uploadtree_pk' => 102, 'ufile_name' => 'ab.c', 'lft' => 4, 'rgt' => 5),
      array('uploadtree_pk' => 103, 'ufile_name' => 'b.c', 'lft' => 6, 'rgt' => 7),
      array('uploadtree_pk' => 104, 'ufile_name' => 'c.c', 'lft' => 8, 'rgt' => 9),
      array('uploadtree_pk' => 105, 'ufile_name' => 'none.c', 'lft' => 10, 'rgt' => 11),
    );
    $entries = array(
      array('uploadtree_pk' => 101, 'content' => 'Copyright A'),
      array('uploadtree_pk' => 102, 'content' => 'Copyright A'),
      array('uploadtree_pk' => 102, 'content' => 'Copyright B'),
      array('uploadtree_pk' => 103, 'content' => 'Copyright B'),
      array('uploadtree_pk' => 104, 'content' => 'Copyright C'),
    );
    $this->expectListingQueries($entries, $rows);

    $output = $this->captureGetCopyrightList($lister);
    $this->assertSame("pkg/a.c: Copyright A\n", $output);
  }
}
