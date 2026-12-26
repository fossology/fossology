<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Spdx\Test;

use Fossology\Lib\Dao\{AgentDao, ClearingDao, LicenseDao, UploadDao};
use Fossology\Lib\Data\{AgentRef, ClearingDecision, DecisionScopes, DecisionTypes, License, LicenseRef};
use Fossology\Lib\Data\Clearing\{ClearingEvent, ClearingEventTypes, ClearingLicense};
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Db\DbManager;
use Fossology\Lib\Report\ReportGetterTestTrait;
use Fossology\Lib\Report\ReportUtils;
use Mockery as M;
use PHPUnit\Framework\TestCase;
use Twig\Environment;
use Twig\Loader\FilesystemLoader;

require_once __DIR__ . '/../../../lib/php/Report/tests/ReportGetterTestTrait.php';

final class EmptyClearingExportTest extends TestCase
{
  use ReportGetterTestTrait;

  protected function tearDown(): void
  {
    $this->restoreContainer();
  }

  public static function reportInputs(): array
  {
    $jsonPrefix = 'https://spdx.org/rdf/3.0.0/terms/Software/File#SPDXRef-item';
    return [
      'JSON' => ['spdx3json-file.twig', $jsonPrefix, true, [
        101 => 'NoneLicense', 102 => 'NoAssertionLicense', 103 => 'MIT', 104 => 'NoneLicense',
      ]],
      'JSON-LD' => ['spdx3jsonld-file.twig', 'File:SPDXRef-item', true, [
        101 => 'NoneLicense', 102 => 'NoAssertionLicense', 103 => 'MIT', 104 => 'NoneLicense',
      ]],
      'Default clearing collection' => ['spdx3json-file.twig', $jsonPrefix, false, [
        101 => 'NoAssertionLicense', 102 => 'NoAssertionLicense', 103 => 'MIT',
      ]],
    ];
  }

  /** @dataProvider reportInputs */
  public function testFileConclusions(
    string $template,
    string $filePrefix,
    bool $includeEmptyIdentifiedClearings,
    array $expectedConclusions
  ): void
  {
    $db = M::mock(DbManager::class);
    $clearingDao = M::mock(ClearingDao::class);
    $uploadDao = M::mock(UploadDao::class);
    $licenseDao = M::mock(LicenseDao::class);
    $agentDao = M::mock(AgentDao::class);
    $this->installContainer([
      'db.manager' => $db, 'dao.clearing' => $clearingDao,
      'dao.upload' => $uploadDao, 'dao.license' => $licenseDao, 'dao.agent' => $agentDao,
    ]);

    $bounds = new ItemTreeBounds(1, 'uploadtree', 14, 1, 12);
    $mitRef = new LicenseRef(42, 'MIT', 'MIT License', 'MIT');
    $mitClearing = new ClearingLicense($mitRef, false, ClearingEventTypes::USER);
    $mitEvent = new ClearingEvent(1, 103, 1700000000, 2, 3, ClearingEventTypes::USER, $mitClearing);
    $clearingDao->shouldReceive('getFileClearingsFolder')->with($bounds, 3)->andReturn([
      $this->decision(101, DecisionTypes::IDENTIFIED, []),
      $this->decision(103, DecisionTypes::IDENTIFIED, [$mitEvent]),
      $this->decision(104, DecisionTypes::IDENTIFIED, []),
      $this->decision(105, DecisionTypes::DO_NOT_USE, []),
    ]);
    $uploadDao->shouldReceive('getGlobalDecisionSettingsFromInfo')->with(14)->andReturn(false);
    $db->shouldReceive('prepare');
    $db->shouldReceive('execute')->andReturn('license-map', 'uncleared-files');
    $db->shouldReceive('fetchArray')->with('license-map')->andReturn(false);
    $db->shouldReceive('fetchArray')->with('uncleared-files')
      ->andReturn(['uploadtree_pk' => 102], false);
    $db->shouldReceive('freeResult')->with(M::anyOf('license-map', 'uncleared-files'));
    $db->shouldReceive('queryOnce');

    $licenseDao->shouldReceive('getLicenseByShortName')->andReturn(null);
    $mit = new License(42, 'MIT', 'MIT License', 0, 'MIT text', '', '', 'MIT');
    $licenseDao->shouldReceive('getLicenseById')->with(42, 3)->andReturn($mit);
    $licenseDao->shouldReceive('getLicenseById')->with(42)->andReturn($mit);
    $agentDao->shouldReceive('arsTableExists')->with('nomos')->andReturn(true);
    $agentDao->shouldReceive('arsTableExists')->andReturn(false)->byDefault();
    $agentDao->shouldReceive('getSuccessfulAgentEntries')->with('nomos', 14)
      ->andReturn([['agent_id' => 7, 'agent_rev' => 'test']]);
    $agentDao->shouldReceive('getCurrentAgentRef')->with('nomos')
      ->andReturn(new AgentRef(7, 'nomos', 'test'));
    $db->shouldReceive('getRows')->andReturn([
      ['uploadtree_pk' => 101, 'rf_fk' => 42],
      ['uploadtree_pk' => 102, 'rf_fk' => 42],
    ]);

    $reportUtils = new ReportUtils();
    $licenses = [];
    $files = $includeEmptyIdentifiedClearings
      ? $reportUtils->getFilesWithLicensesFromClearings($bounds, 3, null, $licenses, true)
      : $reportUtils->getFilesWithLicensesFromClearings($bounds, 3, null, $licenses);
    $reportUtils->addClearingStatus($files, $bounds, 3);
    $reportUtils->addScannerResults($files, $bounds, 3, $licenses);

    $twig = new Environment(new FilesystemLoader(__DIR__ . '/../../agent/template'),
      ['autoescape' => false]);
    $actual = [];
    foreach ($files as $fileId => $file) {
      $rendered = $twig->render($template, [
        'fileId' => $fileId, 'fileName' => "src/file$fileId.c", 'fileData' => $file,
        'sha1' => str_repeat('a', 40), 'md5' => str_repeat('b', 32), 'sha256' => str_repeat('c', 64),
        'uri' => 'http://localhost/test.json', 'licenseList' => $licenses,
        'licenseCommentState' => false,
      ]);
      $elements = json_decode('[' . rtrim($rendered, " \n,") . ']', true, 512, JSON_THROW_ON_ERROR);
      foreach ($elements as $element) {
        if (($element['relationshipType'] ?? null) === 'hasConcludedLicense') {
          $actual[$element['from']][] = $element['to'];
          $this->assertContains($element['to'][0], array_column($elements, 'spdxId'));
        }
      }
    }

    $expected = [];
    foreach ($expectedConclusions as $fileId => $conclusion) {
      $fileRef = $filePrefix . $fileId;
      $expected[$fileRef] = [["$fileRef-concludedLicense#$conclusion"]];
    }
    ksort($actual);
    $this->assertSame($expected, $actual);
  }

  private function decision(int $fileId, int $type, array $events): ClearingDecision
  {
    return new ClearingDecision(true, $fileId, $fileId, $fileId + 100, 'fossy', 2,
      $type, DecisionScopes::ITEM, 1700000000, $events);
  }
}
