<?php
/*
 SPDX-FileCopyrightText: © 2014 Siemens AG
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Agent\Agent;
use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Dao\UploadDao;
use Mockery as M;
use Mockery\MockInterface;

require_once __DIR__ . '/ReportGetterTestTrait.php';

include_once(dirname(dirname(__DIR__))."/common-string.php");

class TestClearedGetter extends ClearedGetterCommon
{
  public function __construct($groupBy = "content")
  {
    parent::__construct($groupBy);
  }

  protected function getStatements($uploadId, $uploadTreeTableName, $groupId = null)
  {
    return array(
      array("licenseId" => "371", "risk" => "5", "content" => "1", "text" => "t1", "comments" => "c1", "uploadtree_pk" => 1),
      array("licenseId" => "213", "risk" => "4", "content" => "1", "text" => "t2", "comments" => "c1", "uploadtree_pk" => 2),
      array("licenseId" => "243", "risk" => "4", "content" => "2", "text" => "t3", "comments" => "c3", "uploadtree_pk" => 3)
    );
  }

  protected function getHistogram($uploadId, $groupId)
  {
    return array(
      array(
        "scannerCount" => 2,
        "editedCount" => 1,
        "licenseShortname" => "MIT\f\x1b"
      )
    );
  }
}

class CachedPathClearedGetter extends ClearedGetterCommon
{
  protected function getStatements($uploadId, $uploadTreeTableName, $groupId = null)
  {
    return array(
      array("licenseId" => "10", "content" => "MIT", "text" => "MIT text", "comments" => "", "uploadtree_pk" => 5),
      array("licenseId" => "11", "content" => "ISC", "text" => "ISC text", "comments" => "", "uploadtree_pk" => 5)
    );
  }
}

class RepeatedStatementsClearedGetter extends ClearedGetterCommon
{
  /** @var int */
  private $count;
  /** @var array */
  private $statement;

  public function __construct($count, $statement = null)
  {
    $this->count = $count;
    $this->statement = $statement ?: array(
      "content" => "MIT",
      "text" => "MIT license",
      "comments" => "",
      "uploadtree_pk" => 5
    );
    parent::__construct();
  }

  protected function getStatements($uploadId, $uploadTreeTableName, $groupId = null)
  {
    return array_fill(0, $this->count, $this->statement);
  }
}

class WeirdCharClearedGetter extends ClearedGetterCommon
{
  public function __construct($groupBy = "content")
  {
    parent::__construct($groupBy);
  }

  protected function getStatements($uploadId, $uploadTreeTableName, $groupId = null)
  {
    return array();
  }

  public function getCleared($uploadId, $objectAgent, $groupId = null, $extended = true, $agentcall = null, $isUnifiedReport = false)
  {
    return array(
      array("good" => "漢", "esc" => "esc\x1bape", "uml" => ' ü ')
    );
  }
}

class GroupingClearedGetter extends ClearedGetterCommon
{
  protected function getStatements($uploadId, $uploadTreeTableName, $groupId = null)
  {
    return array();
  }

  public function group($statements, $agentCall, $isUnifiedReport, $objectAgent = null, $extended = true)
  {
    return $this->groupStatements($statements, $extended, $agentCall, $isUnifiedReport, $objectAgent);
  }
}

class ClearedGetterCommonTest extends \PHPUnit\Framework\TestCase
{
  use ReportGetterTestTrait;

  public $clearedGetterTest;

  /** @var UploadDao|MockInterface */
  private $uploadDao;
  /** @var TreeDao|MockInterface */
  private $treeDao;

  protected function setUp() : void
  {
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);

    $this->installContainer(array(
      'dao.upload' => $this->uploadDao,
      'dao.tree' => $this->treeDao
    ));
  }

  protected function tearDown() : void
  {
    $this->restoreContainer();
  }

  private function mockTreePaths($uploadId, $uploadTreeTableName, $parentId)
  {
    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn($uploadTreeTableName);

    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, $uploadTreeTableName)
      ->once()
      ->andReturn($parentId);

    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(1, $uploadTreeTableName, $parentId)
      ->once()
      ->andReturn("a/1");

    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(1)
      ->once()
      ->andReturn(array('sha1' => "9B12538E", 'md5' => "MD52538E"));

    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(2, $uploadTreeTableName, $parentId)
      ->once()
      ->andReturn("a/2");

    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(2)
      ->once()
      ->andReturn(array('sha1' => "8C2275AE", 'md5' => "MD5275AE"));

    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(3, $uploadTreeTableName, $parentId)
      ->once()
      ->andReturn("a/b/1");

    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(3)
      ->once()
      ->andReturn(array('sha1' => "CA10238C", 'md5' => "MD50238C"));
  }

  public function testGetFileNames()
  {
    $this->clearedGetterTest = new TestClearedGetter();
    $uploadId = 1;
    $this->mockTreePaths($uploadId, "ut", 112);

    $statements = $this->clearedGetterTest->getCleared($uploadId, null);
    // Without a license call, findings are merged by content, so license 213
    // shares the "1" entry of license 371. This is the current behaviour.
    $expected = array(
      "statements" => array(
        array(
          "licenseId" => "371",
          "content" => "1",
          "text" => "t1",
          "files" => array("a/1", "a/2"),
          "hash" => array("9b12538e", "8c2275ae"),
          "comments" => "c1"
        ),
        array(
          "licenseId" => "243",
          "content" => "2",
          "text" => "t3",
          "files" => array("a/b/1"),
          "hash" => array("ca10238c"),
          "comments" => "c3"
        )
      )
    );
    $this->assertSame($expected, $statements);
  }

  public function testGetFileNamesLicenseCallGroupsByTextAndContent()
  {
    $tester = new TestClearedGetter();
    $uploadId = 1;
    $this->mockTreePaths($uploadId, "ut", 112);

    $statements = $tester->getCleared($uploadId, null, null, true, "license");
    $expected = array(
      "statements" => array(
        array(
          "licenseId" => "371",
          "content" => "1",
          "text" => "t1",
          "files" => array("a/1"),
          "hash" => array("9b12538e"),
          "acknowledgement" => array(""),
          "comments" => "c1",
          "risk" => "5"
        ),
        array(
          "licenseId" => "243",
          "content" => "2",
          "text" => "t3",
          "files" => array("a/b/1"),
          "hash" => array("ca10238c"),
          "acknowledgement" => array(""),
          "comments" => "c3",
          "risk" => "4"
        ),
        array(
          "licenseId" => "213",
          "content" => "1",
          "text" => "t2",
          "files" => array("a/2"),
          "hash" => array("8c2275ae"),
          "acknowledgement" => array(""),
          "comments" => "c1",
          "risk" => "4"
        )
      )
    );
    $this->assertSame($expected, $statements);
  }

  public function testChangeTreeIdsToPathsCachesRepeatedItems()
  {
    $uploadId = 2;
    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn("uploadtree_a");
    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, "uploadtree_a")
      ->once()
      ->andReturn(10);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(5, "uploadtree_a", 10)
      ->once()
      ->andReturn("src/shared.c");
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(5)
      ->once()
      ->andReturn(array('sha1' => "ABCDEF01"));

    $getter = new CachedPathClearedGetter();
    $result = $getter->getCleared($uploadId, null, null, false, "license");

    $this->assertCount(2, $result["statements"]);
    foreach ($result["statements"] as $statement) {
      $this->assertSame(array("src/shared.c"), $statement["files"]);
      $this->assertSame(array("abcdef01"), $statement["hash"]);
      $this->assertArrayNotHasKey("risk", $statement);
      $this->assertArrayNotHasKey("comments", $statement);
    }
  }

  public function testWeirdChars()
  {
    $weirdCharClearedGetter = new WeirdCharClearedGetter();
    $json = $weirdCharClearedGetter->cJson(0);
    assertThat($json, containsString('"good":"\\u6f22"'));
    assertThat($json, containsString('"esc":"escape"'));
    assertThat($json, containsString('"uml":" \\u00fc "'));
  }

  public function testGroupStatementsSendsHeartbeatEvery500Rows()
  {
    $statements = array();
    for ($i = 0; $i < 500; $i++) {
      $statements[] = array("licenseId" => "1", "content" => "C$i", "text" => "T$i",
        "comments" => "", "fileName" => "f$i", "fileHash" => "h$i");
    }

    $agent = M::mock(Agent::class);
    $agent->shouldReceive('heartbeat')->with(0)->once();
    $agent->shouldReceive('heartbeat')->with(500)->once();
    $grouped = (new GroupingClearedGetter())->group($statements, "license", false, $agent);
    $this->assertCount(500, $grouped["statements"]);
  }

  public function testCJsonHistStripsControlCharacters()
  {
    $getter = new TestClearedGetter();
    $jsonHist = $getter->cJsonHist(1, 2);

    $this->assertSame(
      '{"statements":[{"scannerCount":2,"editedCount":1,"licenseShortname":"MIT"}]}',
      $jsonHist
    );
  }

  public function testGroupStatementsSkipsDuplicateFiles()
  {
    $mit = array("licenseId" => "MIT", "content" => "MIT", "text" => "mit text", "comments" => "");
    $statements = array(
      $mit + array("acknowledgement" => "ack1", "fileName" => "a/1", "fileHash" => "h1"),
      $mit + array("acknowledgement" => "ack2", "fileName" => "a/2", "fileHash" => "h2"),
      $mit + array("acknowledgement" => "ack1", "fileName" => "a/1", "fileHash" => "h1"),
      array("licenseId" => "BSD", "content" => "BSD", "text" => "bsd text", "comments" => "",
        "fileName" => "a/2", "fileHash" => "h2")
    );

    $grouped = (new GroupingClearedGetter())->group($statements, "license", false);

    $this->assertSame(array(
      array("licenseId" => "MIT", "content" => "MIT", "text" => "mit text",
        "files" => array("a/1", "a/2"), "hash" => array("h1", "h2"),
        "acknowledgement" => array("ack1", "ack2"), "comments" => "", "risk" => 0),
      array("licenseId" => "BSD", "content" => "BSD", "text" => "bsd text",
        "files" => array("a/2"), "hash" => array("h2"),
        "acknowledgement" => array(""), "comments" => "", "risk" => 0)
    ), $grouped["statements"]);
  }

  public function testGroupStatementsSeparatesDistinctCustomTextsForSameLicense()
  {
    $statements = array(
      array("licenseId" => "10", "content" => "MIT", "text" => "Custom variant A",
        "comments" => "", "fileName" => "a/1", "fileHash" => "h1"),
      array("licenseId" => "10", "content" => "MIT", "text" => "Custom variant B",
        "comments" => "", "fileName" => "a/2", "fileHash" => "h2")
    );

    $agent = M::mock(Agent::class);
    $agent->shouldReceive('heartbeat')->with(2)->once();

    $grouped = (new GroupingClearedGetter())->group($statements, "license", false, $agent);
    $this->assertSame(array(
      array(
        "licenseId" => "10",
        "content" => "MIT",
        "text" => "Custom variant B",
        "files" => array("a/2"),
        "hash" => array("h2"),
        "acknowledgement" => array(""),
        "comments" => "",
        "risk" => 0
      ),
      array(
        "licenseId" => "10",
        "content" => "MIT",
        "text" => "Custom variant A",
        "files" => array("a/1"),
        "hash" => array("h1"),
        "acknowledgement" => array(""),
        "comments" => "",
        "risk" => 0
      )
    ), $grouped["statements"]);
  }

  public function testGroupStatementsMergesUserFindings()
  {
    $acme = array("licenseId" => "", "content" => "(c) Acme", "description" => "",
      "textfinding" => "Copyright Acme Inc.");
    $statements = array(
      $acme + array("comments" => "", "fileName" => "a/1", "fileHash" => "h1"),
      $acme + array("comments" => "edited", "fileName" => "a/2", "fileHash" => "h2"),
      $acme + array("comments" => "later", "fileName" => "a/3", "fileHash" => "h3")
    );

    $agent = M::mock(Agent::class);
    $agent->shouldReceive('heartbeat')->with(6)->once();

    $grouped = (new GroupingClearedGetter())->group($statements, "copyright", true, $agent);

    $this->assertSame(array(
      array("licenseId" => "", "content" => "Copyright Acme Inc.", "text" => "",
        "files" => array("a/1", "a/3", "a/2"), "hash" => array("h1", "h3", "h2"),
        "comments" => "later")
    ), $grouped["userFindings"]);
  }

  public function testGroupStatementsUnifiedReportReturnsScannerAndUserFindings()
  {
    $statements = array(
      array(
        "licenseId" => "",
        "content" => "(c) 2026 Scanner Corp",
        "description" => "scanner desc",
        "textfinding" => "Copyright 2026 User Corp",
        "comments" => "",
        "fileName" => "src/a.c",
        "fileHash" => "h1"
      )
    );

    $grouped = (new GroupingClearedGetter())->group($statements, "copyright", true, null, false);

    $this->assertSame(array(
      "userFindings" => array(
        array(
          "licenseId" => "",
          "content" => "Copyright 2026 User Corp",
          "text" => "scanner desc",
          "files" => array("src/a.c"),
          "hash" => array("h1"),
          "comments" => null
        )
      ),
      "scannerFindings" => array(
        "(c) 2026 Scanner Corp" => array(
          "licenseId" => "",
          "content" => "(c) 2026 Scanner Corp",
          "text" => "scanner desc",
          "files" => array("src/a.c"),
          "hash" => array("h1"),
          "acknowledgement" => array("")
        )
      )
    ), $grouped);
  }

  public function testGroupStatementsUsesTextFindingAsContentWhenAgentCallEmptyAndHandlesNullDescription()
  {
    $statements = array(
      array(
        "licenseId" => "",
        "content" => "(c) Raw",
        "description" => "desc",
        "textfinding" => "Edited Finding",
        "comments" => "",
        "fileName" => "src/a.c",
        "fileHash" => "h1"
      ),
      array(
        "licenseId" => "",
        "content" => "(c) NullDesc",
        "description" => null,
        "textfinding" => "",
        "comments" => "",
        "fileName" => "src/b.c",
        "fileHash" => "h2"
      )
    );

    $grouped = (new GroupingClearedGetter())->group($statements, null, false, null, false);

    $this->assertCount(2, $grouped["statements"]);
    $byFile = array();
    foreach ($grouped["statements"] as $stmt) {
      $byFile[$stmt["files"][0]] = $stmt;
    }
    $this->assertSame("Edited Finding", $byFile["src/a.c"]["content"]);
    $this->assertSame("desc", $byFile["src/a.c"]["text"]);
    $this->assertSame("(c) NullDesc", $byFile["src/b.c"]["content"]);
    $this->assertSame("", $byFile["src/b.c"]["text"]);
  }

  public function testGetLicenseHistogramForReportWrapsHistogramInStatementsKey()
  {
    $getter = new TestClearedGetter();
    $result = $getter->getLicenseHistogramForReport(1, 2);

    $this->assertSame(array(
      "statements" => array(
        array(
          "scannerCount" => 2,
          "editedCount" => 1,
          "licenseShortname" => "MIT\f\x1b"
        )
      )
    ), $result);
  }

  private function assertCJsonGroupedResult($rowCount)
  {
    $uploadId = 2;
    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn("uploadtree_a");
    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, "uploadtree_a")
      ->once()
      ->andReturn(10);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(5, "uploadtree_a", 10)
      ->once()
      ->andReturn("src/shared.c");
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(5)
      ->once()
      ->andReturn(array('sha1' => "ABCDEF01"));

    $getter = new RepeatedStatementsClearedGetter($rowCount);
    $decoded = json_decode($getter->cJson($uploadId), true);

    $this->assertIsArray($decoded);
    $this->assertCount(1, $decoded);
    $this->assertSame("MIT", $decoded[0]["content"]);
    $this->assertSame(array("src/shared.c"), $decoded[0]["files"]);
    $this->assertSame(array("abcdef01"), $decoded[0]["hash"]);
  }

  public function testCJsonHandles500RowsWithNullAgent()
  {
    $this->assertCJsonGroupedResult(500);
  }

  public function testCJsonPreservesNestedFilesAndHashesBelow500Rows()
  {
    $this->assertCJsonGroupedResult(499);
  }

  public function testCJsonPreservesBackslashesAndStripsControlCharacters()
  {
    $uploadId = 2;
    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn("uploadtree_a");
    $this->treeDao
      ->shouldReceive('getMinimalCoveringItem')
      ->with($uploadId, "uploadtree_a")
      ->once()
      ->andReturn(10);
    $this->treeDao
      ->shouldReceive('getFullPath')
      ->with(5, "uploadtree_a", 10)
      ->once()
      ->andReturn('C:\foo\bar');
    $this->treeDao
      ->shouldReceive('getItemHashes')
      ->with(5)
      ->once()
      ->andReturn(array('sha1' => "ABCDEF01"));

    $getter = new RepeatedStatementsClearedGetter(1, array(
      "content" => 'C:\foo \f \frac{1}{2} "quoted" a/b',
      "text" => "clean\fme\x1bnow",
      "comments" => "",
      "uploadtree_pk" => 5
    ));
    $json = $getter->cJson($uploadId);
    $decoded = json_decode($json, true);

    $this->assertSame(JSON_ERROR_NONE, json_last_error());
    $this->assertSame('C:\foo \f \frac{1}{2} "quoted" a/b', $decoded[0]["content"]);
    $this->assertSame("cleanmenow", $decoded[0]["text"]);
    $this->assertSame(array('C:\foo\bar'), $decoded[0]["files"]);
  }
}
