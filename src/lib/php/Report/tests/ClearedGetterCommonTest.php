<?php
/*
 SPDX-FileCopyrightText: © 2014 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Dao\UploadDao;
use Mockery as M;
use Mockery\MockInterface;

include_once(dirname(dirname(__DIR__))."/common-string.php");

class TestClearedGetter extends ClearedGetterCommon
{
  public function __construct($groupBy = "content")
  {
    parent::__construct($groupBy);
  }

  protected function getStatements($uploadId, $uploadTreeTableName, $userId = null, $groupId=null)
  {
    return array(
      array("licenseId" => "371", "risk" => "5", "content" => "1", "text" => "t1", "comments" => "c1", "uploadtree_pk" => 1),
      array("licenseId" => "213", "risk" => "4", "content" => "1", "text" => "t2", "comments" => "c1", "uploadtree_pk" => 2),
      array("licenseId" => "243", "risk" => "4", "content" => "2", "text" => "t3", "comments" => "c3", "uploadtree_pk" => 3),
    );
  }
}

class WeirdCharClearedGetter extends ClearedGetterCommon
{
  public function __construct($groupBy = "content")
  {
    parent::__construct($groupBy);
  }

  protected function getStatements($uploadId, $uploadTreeTableName, $userId = null, $groupId=null)
  {
  }

  public function getCleared($uploadId, $objectAgent, $groupId = null, $extended = true, $agentcall = null, $isUnifiedReport = false)
  {
    return array(
      array("good" => "漢", "esc" => "escape", "uml" => ' ü ')
    );
  }
}

class GroupingClearedGetter extends ClearedGetterCommon
{
  protected function getStatements($uploadId, $uploadTreeTableName, $groupId=null)
  {
  }

  public function group($statements, $agentCall, $isUnifiedReport)
  {
    return $this->groupStatements($statements, true, $agentCall, $isUnifiedReport, null);
  }
}

class ClearedGetterCommonTest extends \PHPUnit\Framework\TestCase
{
  public $assertCountBefore;
  public $clearedGetterTest;

  /** @var UploadDao|MockInterface */
  private $uploadDao;
  /** @var TreeDao|MockInterface */
  private $treeDao;

  protected function setUp() : void
  {
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);

    $container = M::mock('ContainerBuilder');
    $GLOBALS['container'] = $container;

    $container->shouldReceive('get')->with('dao.upload')->andReturn($this->uploadDao);
    $container->shouldReceive('get')->with('dao.tree')->andReturn($this->treeDao);
    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
  }

  protected function tearDown() : void
  {
    $this->addToAssertionCount(\Hamcrest\MatcherAssert::getCount()-$this->assertCountBefore);
  }

  public function testGetFileNames()
  {
    $this->clearedGetterTest = new TestClearedGetter();

    $uploadId = 1;
    $parentId = 112;
    $uploadTreeTableName = "ut";

    $this->uploadDao
         ->shouldReceive('getUploadtreeTableName')
         ->with($uploadId)
         ->andReturn($uploadTreeTableName);

    $this->treeDao
         ->shouldReceive('getMinimalCoveringItem')
         ->with($uploadId,$uploadTreeTableName)
         ->andReturn($parentId);

    $this->treeDao
         ->shouldReceive('getFullPath')
         ->with(1, $uploadTreeTableName, $parentId)
         ->andReturn("a/1");

    $this->treeDao
         ->shouldReceive('getItemHashes')
         ->with(1)
         ->andReturn(array('sha1'=> "9B12538E" ,'md5'=> "MD52538E"));

    $this->treeDao
         ->shouldReceive('getFullPath')
         ->with(2, $uploadTreeTableName, $parentId)
         ->andReturn("a/2");

    $this->treeDao
         ->shouldReceive('getItemHashes')
         ->with(2)
         ->andReturn(array('sha1'=> "8C2275AE" ,'md5'=> "MD5275AE"));

    $this->treeDao
         ->shouldReceive('getFullPath')
         ->with(3, $uploadTreeTableName, $parentId)
         ->andReturn("a/b/1");

    $this->treeDao
         ->shouldReceive('getItemHashes')
         ->with(3)
         ->andReturn(array('sha1'=> "CA10238C" ,'md5'=> "MD50238C"));

    $this->treeDao
         ->shouldReceive('getFullPath')
         ->with(4, $uploadTreeTableName, $parentId)
         ->andReturn("a/4");

    $this->treeDao
         ->shouldReceive('getItemHashes')
         ->with(4)
         ->andReturn(array('sha1'=> "AB12838A" ,'md5'=> "MD52838A"));

    $statements = $this->clearedGetterTest->getCleared($uploadId, null);
    $expected = array(
      "statements" => array(
        array(
          "licenseId" => "371",
          "risk" => "5",
          "content" => "1",
          "text" => "d1",
          "comments" => "c1",
          "files" => array("a/1", "a/2"),
          "hash" => array("9B12538E","8C2275AE")
        ),
        array(
          "licenseId" => "213",
          "risk" => "5",
          "content" => "tf1",
          "text" => "d1",
          "comments" => "c1",
          "files" => array("a/1"),
          "hash" => array("9B12538E")
        ),
        array(
          "licenseId" => "243",
          "risk" => "3",
          "content" => "tf1",
          "text" => "d2",
          "comments" => "c4",
          "files" => array("a/4"),
          "hash" => array("AB12838A")
        ),
        array(
          "licenseId" => "8",
          "risk" => "4",
          "content" => "2",
          "text" => "t3",
          "comments" => "c3",
          "files" => array("a/b/1"),
          "hash" => array("CA10238C")
        )
      )
    );
    assertThat(arsort($expected), equalTo($statements));
  }

  public function testGetFileNamesGroupByText()
  {
    $this->clearedGetterTest = new TestClearedGetter();
    $uploadId = 1;
    $parentId = 112;
    $uploadTreeTableName = "ut";

    $this->uploadDao
         ->shouldReceive('getUploadtreeTableName')
         ->with($uploadId)
         ->andReturn($uploadTreeTableName);

    $this->treeDao
         ->shouldReceive('getMinimalCoveringItem')
         ->with($uploadId,$uploadTreeTableName)
         ->andReturn($parentId);

    $this->treeDao
         ->shouldReceive('getFullPath')
         ->with(1, $uploadTreeTableName, $parentId)
         ->andReturn("a/1");

    $this->treeDao
         ->shouldReceive('getItemHashes')
         ->with(1)
         ->andReturn(array('sha1'=> "9B12538E" ,'md5'=> "MD52538E"));

    $this->treeDao
         ->shouldReceive('getFullPath')
         ->with(2, $uploadTreeTableName, $parentId)
         ->andReturn("a/2");

    $this->treeDao
         ->shouldReceive('getItemHashes')
         ->with(2)
         ->andReturn(array('sha1'=> "8C2275AE" ,'md5'=> "MD5275AE"));

    $this->treeDao
         ->shouldReceive('getFullPath')
         ->with(3, $uploadTreeTableName, $parentId)
         ->andReturn("a/b/1");

    $this->treeDao
         ->shouldReceive('getItemHashes')
         ->with(3)
         ->andReturn(array('sha1'=> "CA10238C" ,'md5'=> "MD50238C"));

    $this->treeDao
         ->shouldReceive('getFullPath')
         ->with(4, $uploadTreeTableName, $parentId)
         ->andReturn("a/4");

    $this->treeDao
         ->shouldReceive('getItemHashes')
         ->with(4)
         ->andReturn(array('sha1'=> "AB12838A" ,'md5'=> "MD52838A"));

    $tester = new TestClearedGetter("text");
    $statements = $tester->getCleared($uploadId, null);
    $expected = array(
      "statements" => array(
        array(
          "licenseId" => "371",
          "risk" => "5",
          "content" => "tf1",
          "text" => "d1",
          "comments" => "c1",
          "files" => array("a/1"),
          "hash" => array("9B12538E")
        ),
        array(
          "licenseId" => "243",
          "risk" => "4",
          "content" => "1",
          "text" => "t2",
          "comments" => "c1",
          "files" => array("a/2"),
          "hash" => array("8C2275AE")
        ),
        array(
          "licenseId" => "243",
          "risk" => "4",
          "content" => "2",
          "text" => "t3",
          "comments" => "c3",
          "files" => array("a/b/1"),
          "hash" => array("CA10238C")
        ),
        array(
          "licenseId" => "8",
          "risk" => "3",
          "content" => "tf1",
          "text" => "d1",
          "comments" => "c1",
          "files" => array("a/4"),
          "hash" => array("AB12838A")
        )
      )
    );
    assertThat(arsort($expected), equalTo($statements));
  }

  function testWeirdChars()
  {
    $weirdCharclearedGetter = new WeirdCharclearedGetter();
    $json = $weirdCharclearedGetter->cJson(0);
    assertThat($json, containsString('"good":"\\u6f22"'));
    assertThat($json, containsString('"esc":"escape"'));
    assertThat($json, containsString('"uml":" \\u00fc "'));
  }

  public function testGroupStatementsSkipsDuplicateFiles()
  {
    $mit = array("licenseId" => "MIT", "content" => "MIT", "text" => "mit text", "comments" => "");
    $statements = array(
      $mit + array("acknowledgement" => "ack1", "fileName" => "a/1", "fileHash" => "h1"),
      $mit + array("acknowledgement" => "ack2", "fileName" => "a/2", "fileHash" => "h2"),
      $mit + array("acknowledgement" => "ack1", "fileName" => "a/1", "fileHash" => "h1"),
      array("licenseId" => "BSD", "content" => "BSD", "text" => "bsd text", "comments" => "",
        "fileName" => "a/2", "fileHash" => "h2"),
    );

    $grouped = (new GroupingClearedGetter())->group($statements, "license", false);

    $this->assertSame(array(
      array("licenseId" => "MIT", "content" => "MIT", "text" => "mit text",
        "files" => array("a/1", "a/2"), "hash" => array("h1", "h2"),
        "acknowledgement" => array("ack1", "ack2"), "comments" => "", "risk" => 0),
      array("licenseId" => "BSD", "content" => "BSD", "text" => "bsd text",
        "files" => array("a/2"), "hash" => array("h2"),
        "acknowledgement" => array(""), "comments" => "", "risk" => 0),
    ), $grouped["statements"]);
  }

  public function testGroupStatementsMergesUserFindings()
  {
    $acme = array("licenseId" => "", "content" => "(c) Acme", "description" => "",
      "textfinding" => "Copyright Acme Inc.");
    $statements = array(
      $acme + array("comments" => "", "fileName" => "a/1", "fileHash" => "h1"),
      $acme + array("comments" => "edited", "fileName" => "a/2", "fileHash" => "h2"),
      $acme + array("comments" => "later", "fileName" => "a/3", "fileHash" => "h3"),
    );

    $grouped = (new GroupingClearedGetter())->group($statements, "copyright", true);

    $this->assertSame(array(
      array("licenseId" => "", "content" => "Copyright Acme Inc.", "text" => "",
        "files" => array("a/1", "a/3", "a/2"), "hash" => array("h1", "h3", "h2"),
        "comments" => "later"),
    ), $grouped["userFindings"]);
  }
}
