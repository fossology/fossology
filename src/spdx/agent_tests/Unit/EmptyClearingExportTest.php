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
use Fossology\Spdx\SpdxUtils;
use Mockery as M;
use PHPUnit\Framework\TestCase;
use Twig\Environment;
use Twig\Loader\FilesystemLoader;

require_once __DIR__ . '/../../../lib/php/Report/tests/ReportGetterTestTrait.php';
require_once __DIR__ . '/../../agent/spdxutils.php';

final class EmptyClearingExportTest extends TestCase
{
  use ReportGetterTestTrait;

  protected function tearDown(): void
  {
    $this->restoreContainer();
  }

  public static function reportInputs(): array
  {
    $spdx3Conclusions = [
      101 => 'NoneLicense', 102 => 'NoAssertionLicense', 103 => 'MIT',
      104 => 'NoneLicense', 106 => 'NoneLicense', 107 => 'NoneLicense',
    ];
    return [
      'JSON' => ['spdx3json', $spdx3Conclusions],
      'JSON-LD' => ['spdx3jsonld', $spdx3Conclusions],
      'RDF' => ['spdx3rdf', $spdx3Conclusions],
      'Tag/Value' => ['spdx3tv', $spdx3Conclusions],
      'SPDX 2 Tag/Value' => ['spdx2tv', [
        101 => 'NOASSERTION', 102 => 'NOASSERTION', 103 => 'MIT', 106 => 'NOASSERTION',
      ]],
    ];
  }

  /** @dataProvider reportInputs */
  public function testFileConclusions(string $format, array $expectedConclusions): void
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

    $bounds = new ItemTreeBounds(1, 'uploadtree', 14, 1, 16);
    $mitRef = new LicenseRef(42, 'MIT', 'MIT License', 'MIT');
    $mitClearing = new ClearingLicense($mitRef, false, ClearingEventTypes::USER);
    $mitEvent = new ClearingEvent(1, 103, 1700000000, 2, 3, ClearingEventTypes::USER, $mitClearing);
    $iscRef = new LicenseRef(43, 'ISC', 'ISC License', 'ISC');
    $removed = new ClearingLicense($iscRef, true, ClearingEventTypes::USER);
    $mixedEvent = new ClearingEvent(2, 103, 1700000000, 2, 3, ClearingEventTypes::USER, $removed);
    $removedWithFinding = new ClearingEvent(3, 106, 1700000000, 2, 3, ClearingEventTypes::USER, $removed);
    $removedWithoutFinding = new ClearingEvent(4, 107, 1700000000, 2, 3, ClearingEventTypes::USER, $removed);
    $clearingDao->shouldReceive('getFileClearingsFolder')->with($bounds, 3)->andReturn([
      $this->decision(101, DecisionTypes::IDENTIFIED, []),
      $this->decision(103, DecisionTypes::IDENTIFIED, [$mixedEvent, $mitEvent]),
      $this->decision(104, DecisionTypes::IDENTIFIED, []),
      $this->decision(105, DecisionTypes::DO_NOT_USE, []),
      $this->decision(106, DecisionTypes::IDENTIFIED, [$removedWithFinding]),
      $this->decision(107, DecisionTypes::IDENTIFIED, [$removedWithoutFinding]),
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
    $licenseDao->shouldReceive('getLicenseById')->with(43)
      ->andReturn(new License(43, 'ISC', 'ISC License', 0, 'ISC text', '', '', 'ISC'));
    $agentDao->shouldReceive('arsTableExists')->with('nomos')->andReturn(true);
    $agentDao->shouldReceive('arsTableExists')->andReturn(false)->byDefault();
    $agentDao->shouldReceive('getSuccessfulAgentEntries')->with('nomos', 14)
      ->andReturn([['agent_id' => 7, 'agent_rev' => 'test']]);
    $agentDao->shouldReceive('getCurrentAgentRef')->with('nomos')
      ->andReturn(new AgentRef(7, 'nomos', 'test'));
    $db->shouldReceive('getRows')->andReturn([
      ['uploadtree_pk' => 101, 'rf_fk' => 42],
      ['uploadtree_pk' => 102, 'rf_fk' => 42],
      ['uploadtree_pk' => 106, 'rf_fk' => 43],
    ]);

    $reportUtils = new ReportUtils();
    $licenses = [];
    $files = $reportUtils->getFilesWithLicensesFromClearings($bounds, 3, null, $licenses,
      SpdxUtils::isSpdx3Format($format));
    $reportUtils->addClearingStatus($files, $bounds, 3);
    $reportUtils->addScannerResults($files, $bounds, 3, $licenses);

    $twig = new Environment(new FilesystemLoader(__DIR__ . '/../../agent/template'),
      ['autoescape' => false]);
    $template = $format === 'spdx3rdf' ? "$format-file.xml.twig" : "$format-file.twig";
    $actual = [];
    foreach ($files as $fileId => $file) {
      $concludedLicenses = array_map(
        fn($id) => $licenses[$id]->getLicenseObj()->getSpdxId(),
        $file->getConcludedLicenses());
      $rendered = $twig->render($template, [
        'fileId' => $fileId, 'fileName' => "src/file$fileId.c", 'fileData' => $file,
        'sha1' => str_repeat('a', 40), 'md5' => str_repeat('b', 32), 'sha256' => str_repeat('c', 64),
        'uri' => 'http://localhost/test.json', 'licenseList' => $licenses,
        'licenseCommentState' => false, 'EnableOsselotExport' => false,
        'concludedLicensesString' => SpdxUtils::implodeLicenses($concludedLicenses),
      ]);
      $actual[$fileId] = $this->readConclusion($format, $fileId, $rendered);
    }
    ksort($actual);
    $this->assertSame($expectedConclusions, $actual);
  }

  private function readConclusion(string $format, int $fileId, string $rendered): string
  {
    $fileRef = "SPDXRef-item$fileId";
    if ($format === 'spdx3rdf') {
      $rdfNs = 'http://www.w3.org/1999/02/22-rdf-syntax-ns#';
      $spdxNs = 'https://spdx.org/rdf/3.0.0/terms#';
      $xml = new \SimpleXMLElement("<root xmlns:rdf=\"$rdfNs\" xmlns:spdx=\"$spdxNs\">$rendered</root>");
      $this->assertCount(1, $xml->xpath("spdx:File[@rdf:about='#$fileRef']"));
      $targets = $xml->xpath("spdx:Relationship[spdx:relationshipType='hasConcludedLicense' "
        . "and spdx:from/@rdf:resource='#$fileRef']/spdx:to/@rdf:resource");
      $this->assertCount(1, $targets);
      return basename(str_replace('#', '/', (string)$targets[0]));
    }
    if ($format === 'spdx3tv') {
      $this->assertMatchesRegularExpression("/^type: software_File\nspdxId: $fileRef$/m", $rendered);
      preg_match_all("/^type: (?:expandedlicensing_IndividualLicensingInfo|simplelicensing_AnyLicenseInfo)\n"
        . "spdxId: $fileRef#(\S+)$/m", $rendered, $matches);
      $this->assertCount(1, $matches[1]);
      return $matches[1][0];
    }
    if ($format === 'spdx2tv') {
      $this->assertMatchesRegularExpression("/^SPDXID: $fileRef$/m", $rendered);
      preg_match_all('/^LicenseConcluded: (\S+)$/m', $rendered, $matches);
      $this->assertCount(1, $matches[1]);
      return $matches[1][0];
    }

    $prefix = $format === 'spdx3jsonld' ? 'File:' : 'https://spdx.org/rdf/3.0.0/terms/Software/File#';
    $fileRef = $prefix . $fileRef;
    $elements = json_decode('[' . rtrim($rendered, " \n,") . ']', true, 512, JSON_THROW_ON_ERROR);
    $ids = array_column($elements, 'spdxId');
    $this->assertContains($fileRef, $ids);
    $relationships = array_values(array_filter($elements,
      fn($element) => ($element['relationshipType'] ?? null) === 'hasConcludedLicense'));
    $this->assertCount(1, $relationships);
    $this->assertSame($fileRef, $relationships[0]['from']);
    $this->assertCount(1, $relationships[0]['to']);
    $target = $relationships[0]['to'][0];
    $this->assertContains($target, $ids);
    $targetPrefix = "$fileRef-concludedLicense#";
    $this->assertStringStartsWith($targetPrefix, $target);
    return substr($target, strlen($targetPrefix));
  }

  private function decision(int $fileId, int $type, array $events): ClearingDecision
  {
    return new ClearingDecision(true, $fileId, $fileId, $fileId + 100, 'fossy', 2,
      $type, DecisionScopes::ITEM, 1700000000, $events);
  }
}
