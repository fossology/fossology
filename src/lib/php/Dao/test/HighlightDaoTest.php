<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Dao;

use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Test\TestPgDb;

class HighlightDaoTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb */
  private $testDb;
  /** @var DbManager */
  private $dbManager;
  /** @var HighlightDao */
  private $highlightDao;

  protected function setUp() : void
  {
    $this->testDb = new TestPgDb();
    $this->dbManager = $this->testDb->getDbManager();
    $this->testDb->createPlainTables(array('license_file', 'highlight',
      'uploadtree', 'license_ref', 'agent'));
    $this->highlightDao = new HighlightDao($this->dbManager);

    $this->dbManager->insertTableRow('uploadtree', array('uploadtree_pk' => 7,
      'upload_fk' => 1, 'pfile_fk' => 4, 'ufile_mode' => 0, 'lft' => 1,
      'rgt' => 2, 'ufile_name' => 'main.c'));
    foreach (array(array(29, 'Apache-2.0'), array(125, 'MIT')) as $license) {
      $this->dbManager->insertTableRow('license_ref', array('rf_pk' => $license[0],
        'rf_shortname' => $license[1], 'rf_text' => '', 'rf_detector_type' => 1));
    }
    foreach (array(array(2, 'nomos'), array(11, 'ojo')) as $agent) {
      $this->dbManager->insertTableRow('agent', array('agent_pk' => $agent[0],
        'agent_name' => $agent[1]));
    }
    $matches = array(
      array(6, 29, 2, 4),
      array(7, 125, 2, 4),
      array(3, 125, 11, 4),
      array(8, 29, 2, 5),
      array(9, null, 2, 4)
    );
    foreach ($matches as $match) {
      $this->dbManager->insertTableRow('license_file', array('fl_pk' => $match[0],
        'rf_fk' => $match[1], 'agent_fk' => $match[2], 'pfile_fk' => $match[3]));
    }
    $highlights = array(
      array(6, 'L', 102, 25),
      array(6, 'L', 266, 39),
      array(6, 'M ', 121, 27),
      array(6, 'K ', 90, 5),
      array(7, 'L', 1159, 23),
      array(3, 'L', 1179, 3),
      array(8, 'L', 0, 10)
    );
    foreach ($highlights as $highlight) {
      $this->dbManager->insertTableRow('highlight', array('fl_fk' => $highlight[0],
        'type' => $highlight[1], 'start' => $highlight[2], 'len' => $highlight[3]));
    }
  }

  protected function tearDown() : void
  {
    $this->testDb = null;
    $this->dbManager = null;
  }

  public function testGetLicenseMatchRegions()
  {
    $regions = $this->highlightDao->getLicenseMatchRegions(
      new ItemTreeBounds(7, 'uploadtree', 1, 1, 2), array(2, 11));

    $this->assertEquals(array(
      array('fl_pk' => 6, 'rf_fk' => 29, 'rf_shortname' => 'Apache-2.0',
        'agent_name' => 'nomos', 'start' => 102, 'end' => 305),
      array('fl_pk' => 7, 'rf_fk' => 125, 'rf_shortname' => 'MIT',
        'agent_name' => 'nomos', 'start' => 1159, 'end' => 1182),
      array('fl_pk' => 3, 'rf_fk' => 125, 'rf_shortname' => 'MIT',
        'agent_name' => 'ojo', 'start' => 1179, 'end' => 1182)
    ), $regions);
  }

  public function testGetLicenseMatchRegionsOnlyForGivenAgents()
  {
    $regions = $this->highlightDao->getLicenseMatchRegions(
      new ItemTreeBounds(7, 'uploadtree', 1, 1, 2), array(11));

    $this->assertCount(1, $regions);
    $this->assertEquals('ojo', $regions[0]['agent_name']);
  }

  public function testGetLicenseMatchRegionsWithoutAgents()
  {
    $this->assertEquals(array(), $this->highlightDao->getLicenseMatchRegions(
      new ItemTreeBounds(7, 'uploadtree', 1, 1, 2), array()));
  }
}
