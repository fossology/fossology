<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Dao\TreeDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\License;
use Fossology\Lib\Db\DbManager;
use Mockery as M;
use PHPUnit\Framework\TestCase;

class LicenseMainGetterTest extends TestCase
{
  /** @var int */
  private $assertCountBefore;

  /** @var ClearingDao|M\MockInterface */
  private $clearingDao;

  /** @var LicenseDao|M\MockInterface */
  private $licenseDao;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var TreeDao|M\MockInterface */
  private $treeDao;

  /** @var DbManager|M\MockInterface */
  private $dbManager;

  /** @var mixed */
  private $previousContainer;

  /** @var bool */
  private $hadContainer = false;

  /** @var string|false */
  private $tmpErrorLog = false;

  /** @var string|false|null */
  private $prevErrorLog = null;

  protected function setUp() : void
  {
    $this->hadContainer = array_key_exists('container', $GLOBALS);
    $this->previousContainer = $this->hadContainer ? $GLOBALS['container'] : null;

    $this->clearingDao = M::mock(ClearingDao::class);
    $this->licenseDao = M::mock(LicenseDao::class);
    $this->uploadDao = M::mock(UploadDao::class);
    $this->treeDao = M::mock(TreeDao::class);
    $this->dbManager = M::mock(DbManager::class);

    $container = M::mock('ContainerBuilder');
    $GLOBALS['container'] = $container;
    $container->shouldReceive('get')->with('dao.clearing')->andReturn($this->clearingDao);
    $container->shouldReceive('get')->with('dao.license')->andReturn($this->licenseDao);
    $container->shouldReceive('get')->with('dao.upload')->andReturn($this->uploadDao);
    $container->shouldReceive('get')->with('dao.tree')->andReturn($this->treeDao);
    $container->shouldReceive('get')->with('db.manager')->andReturn($this->dbManager);

    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
  }

  protected function tearDown() : void
  {
    if ($this->prevErrorLog !== null) {
      ini_set('error_log', $this->prevErrorLog !== false ? $this->prevErrorLog : '');
      $this->prevErrorLog = null;
    }
    if ($this->tmpErrorLog !== false && file_exists($this->tmpErrorLog)) {
      unlink($this->tmpErrorLog);
      $this->tmpErrorLog = false;
    }
    if ($this->hadContainer) {
      $GLOBALS['container'] = $this->previousContainer;
    } else {
      unset($GLOBALS['container']);
    }
    $this->addToAssertionCount(\Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    if ($mockeryContainer = M::getContainer()) {
      $this->addToAssertionCount($mockeryContainer->mockery_getExpectationCount());
    }
    M::close();
  }

  private function mockLicenseMapQuery(array $rows)
  {
    $this->dbManager->shouldReceive('prepare')->once();
    $this->dbManager->shouldReceive('execute')->once()->andReturn('res');
    $fetchExpectation = $this->dbManager->shouldReceive('fetchArray')->with('res');
    call_user_func_array(array($fetchExpectation, 'andReturn'), array_merge($rows, array(false)));
    $this->dbManager->shouldReceive('freeResult')->with('res')->once();
  }

  public function testGetClearedExtendedProjectsMainLicenses()
  {
    $uploadId = 10;
    $groupId = 3;

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn('uploadtree_a');

    $this->mockLicenseMapQuery(array(
      array(
        'rf_fk' => 100,
        'parent_shortname' => 'MIT',
        'parent_spdx_id' => 'MIT',
        'rf_parent' => 100,
        'parent_fullname' => 'MIT License'
      ),
      array(
        'rf_fk' => 200,
        'parent_shortname' => 'Apache-2.0',
        'parent_spdx_id' => 'Apache-2.0',
        'rf_parent' => 201,
        'parent_fullname' => 'Apache License 2.0'
      )
    ));

    $this->clearingDao
      ->shouldReceive('getMainLicenseIds')
      ->with($uploadId, $groupId)
      ->once()
      ->andReturn(array(100, 200));

    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(100, $groupId)
      ->once()
      ->andReturn(new License(100, 'MIT', 'MIT License', 1, 'MIT license text', '', 1, 'MIT'));
    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(200, $groupId)
      ->once()
      ->andReturn(new License(200, 'Apache-variant', 'Apache Variant', 2, 'Apache text', '', 1, ''));

    $getter = new LicenseMainGetter();
    $result = $getter->getCleared($uploadId, null, $groupId, true);

    $this->assertSame(array(
      'statements' => array(
        array(
          'licenseId' => 100,
          'risk' => 1,
          'content' => 'MIT',
          'text' => 'MIT license text',
          'name' => 'MIT'
        ),
        array(
          'licenseId' => 200,
          'risk' => 2,
          'content' => 'Apache-2.0',
          'text' => 'Apache text',
          'name' => 'Apache-2.0'
        )
      )
    ), $result);
  }

  public function testGetClearedNonExtendedStripsRiskAndIdAndSkipsMissingLicense()
  {
    $uploadId = 11;
    $groupId = 3;

    $this->uploadDao
      ->shouldReceive('getUploadtreeTableName')
      ->with($uploadId)
      ->once()
      ->andReturn('uploadtree_a');

    $this->mockLicenseMapQuery(array(
      array(
        'rf_fk' => 100,
        'parent_shortname' => 'MIT',
        'parent_spdx_id' => 'MIT',
        'rf_parent' => 100,
        'parent_fullname' => 'MIT License'
      )
    ));

    $this->clearingDao
      ->shouldReceive('getMainLicenseIds')
      ->with($uploadId, $groupId)
      ->once()
      ->andReturn(array(999, 100));

    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(999, $groupId)
      ->once()
      ->andReturn(null);
    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(100, $groupId)
      ->once()
      ->andReturn(new License(100, 'MIT', 'MIT License', 1, 'MIT license text', '', 1, 'MIT'));

    $this->tmpErrorLog = tempnam(sys_get_temp_dir(), 'fo_main_lic_test_');
    $this->prevErrorLog = ini_set('error_log', $this->tmpErrorLog);
    $getter = new LicenseMainGetter();
    $result = $getter->getCleared($uploadId, null, $groupId, false);

    $this->assertStringContainsString(
      'License ID 999 not found in the database.',
      (string) file_get_contents($this->tmpErrorLog)
    );
    $this->assertSame(array(
      'statements' => array(
        array(
          'content' => 'MIT',
          'text' => 'MIT license text',
          'name' => 'MIT'
        )
      )
    ), $result);
  }
}
