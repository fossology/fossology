<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\ReportImport\Test;

use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Dao\UserDao;
use Fossology\Lib\Data\License;
use Fossology\Lib\Db\DbManager;
use Fossology\ReportImport\ReportImportConfiguration;
use Fossology\ReportImport\ReportImportData;
use Fossology\ReportImport\ReportImportDataItem;
use Fossology\ReportImport\ReportImportSink;
use Mockery\Adapter\Phpunit\MockeryPHPUnitIntegration;
use Mockery as M;

require_once __DIR__ . '/../../../vendor/autoload.php';
require_once __DIR__ . '/../../agent/ReportImportSink.php';
require_once __DIR__ . '/../../agent/ReportImportData.php';
require_once __DIR__ . '/../../agent/ReportImportDataItem.php';
if (! defined('PLUGIN_DB_ADMIN')) {
  define('PLUGIN_DB_ADMIN', 10);
}

/**
 * @brief Licenses that cannot be resolved must never reach the database
 */
class ReportImportSinkTest extends \PHPUnit\Framework\TestCase
{
  use MockeryPHPUnitIntegration;

  const MIT_ID = 7;

  private $clearingDao;
  private $dbManager;
  private $sink;

  protected function setUp(): void
  {
    $userDao = M::mock(UserDao::class);
    $userDao->shouldReceive('getUserByPk')->andReturn(['user_perm' => 0]);

    $mit = M::mock(License::class);
    $mit->shouldReceive('getId')->andReturn(self::MIT_ID);
    $licenseDao = M::mock(LicenseDao::class);
    $licenseDao->shouldReceive('getLicenseByShortName')
      ->andReturnUsing(function ($shortName) use ($mit) {
        return $shortName === 'MIT' ? $mit : null;
      });
    $licenseDao->shouldReceive('isNewLicense')->andReturn(true);

    $configuration = M::mock(ReportImportConfiguration::class);
    $configuration->shouldReceive('isCreateLicensesInfosAsFindings')->andReturn(true);
    $configuration->shouldReceive('isCreateConcludedLicensesAsFindings')->andReturn(false);
    $configuration->shouldReceive('isCreateConcludedLicensesAsConclusions')->andReturn(true);
    $configuration->shouldReceive('isAddCopyrightInformation')->andReturn(false);
    $configuration->shouldReceive('shouldMatchLicenseNameWithSPDX')->andReturn(false);
    $configuration->shouldReceive('getConcludeLicenseDecisionType')->andReturn(5);

    $this->clearingDao = M::mock(ClearingDao::class);
    $this->dbManager = M::mock(DbManager::class);
    $this->sink = new ReportImportSink(1, $userDao, $licenseDao,
      $this->clearingDao, M::mock(CopyrightDao::class), $this->dbManager,
      3, 2, 9, $configuration);
  }

  private function handle(array $inFile, array $concluded)
  {
    $toItem = function ($id) {
      return new ReportImportDataItem($id);
    };
    $data = new ReportImportData(array_map($toItem, $inFile),
      array_map($toItem, $concluded));
    $data->setPfiles([['pfile_pk' => 11, 'uploadtree_pk' => 22]]);
    ob_start();
    $this->sink->handleData($data);
    return ob_get_clean();
  }

  public function testUnknownConclusionKeepsExistingDecision()
  {
    $this->dbManager->shouldNotReceive('getSingleRow');
    $this->clearingDao->shouldNotReceive('insertClearingEvent');
    $this->clearingDao->shouldNotReceive('createDecisionFromEvents');

    $output = $this->handle(['GPL-2.0+'], ['GPL-2.0+']);

    $this->assertStringContainsString("Unknown concluded license 'GPL-2.0+'", $output);
  }

  public function testPartlyUnknownConclusionIsNotImported()
  {
    $this->dbManager->shouldReceive('getSingleRow')->once()
      ->withArgs(function ($sql, $params) {
        return $params === [self::MIT_ID, 1, 11];
      });
    $this->clearingDao->shouldNotReceive('insertClearingEvent');
    $this->clearingDao->shouldNotReceive('createDecisionFromEvents');

    $this->handle(['MIT'], ['MIT', 'GPL-2.0+']);
  }

  public function testUnknownFindingDoesNotBlockKnownConclusion()
  {
    $this->dbManager->shouldNotReceive('getSingleRow');
    $this->clearingDao->shouldReceive('insertClearingEvent')->once()
      ->withArgs(function ($item, $user, $group, $licenseId, $removed) {
        return $licenseId === self::MIT_ID && $removed === false;
      })->andReturn(100);
    $this->clearingDao->shouldReceive('createDecisionFromEvents')->once();

    $this->handle(['GPL-2.0+'], ['MIT']);
  }
}
