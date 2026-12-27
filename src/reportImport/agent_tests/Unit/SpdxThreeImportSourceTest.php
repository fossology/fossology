<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\ReportImport\Test;

use Fossology\ReportImport\ReportImportDataItem;
use Fossology\ReportImport\SpdxThreeImportSource;

require_once __DIR__ . '/../../../vendor/autoload.php';
require_once __DIR__ . '/../../agent/SpdxThreeImportSource.php';

/**
 * @brief Read license data from an SPDX 3 RDF/XML report
 *
 * Shared license URIs merge into one node, so a conclusion and an annotation
 * of the same license on different files look alike except for spdx:subject.
 */
class SpdxThreeImportSourceTest extends \PHPUnit\Framework\TestCase
{
  const DOC = 'http://localhost/repo/spdx3-minimal.spdx.rdf#';

  /** @var SpdxThreeImportSource */
  private $source;

  protected function setUp(): void
  {
    $this->source = new SpdxThreeImportSource(
      __DIR__ . '/testdata/spdx3-minimal.spdx.rdf');
    $this->assertTrue($this->source->parse());
  }

  /**
   * @param ReportImportDataItem[] $items
   * @return ReportImportDataItem[] Items keyed by license id
   */
  private function byLicenseId(array $items)
  {
    $out = [];
    foreach ($items as $item) {
      $out[$item->getLicenseId()] = $item;
    }
    ksort($out);
    return $out;
  }

  private function concluded($item)
  {
    return array_keys($this->byLicenseId(
      $this->source->getDataForFile(self::DOC . $item)->getLicensesConcluded()));
  }

  private function inFile($item)
  {
    return array_keys($this->byLicenseId(
      $this->source->getDataForFile(self::DOC . $item)->getLicenseInfosInFile()));
  }

  public function testGetAllFilesAndHashes()
  {
    $this->assertEquals('minimal/custom.c',
      $this->source->getAllFiles()[self::DOC . 'SPDXRef-item2']);
    $this->assertEquals(['sha1' => 'a9993e364706816aba3e25717850c26c9cd0d89d'],
      $this->source->getHashesMap(self::DOC . 'SPDXRef-item2'));
  }

  public function testCustomLicenseConclusion()
  {
    $data = $this->source->getDataForFile(self::DOC . 'SPDXRef-item2');
    $concluded = $this->byLicenseId($data->getLicensesConcluded());
    $this->assertEquals(['Custom-1.0'], array_keys($concluded));
    $this->assertEquals('custom text', $concluded['Custom-1.0']->getCustomText());
    $this->assertEquals('Custom License 1.0',
      $concluded['Custom-1.0']->getLicenseCandidate()->getFullName());
    $this->assertEquals(['Copyright (c) 2026 Example'], $data->getCopyrightTexts());
  }

  public function testListedLicenseIdComesFromUri()
  {
    $inFile = $this->byLicenseId($this->source->getDataForFile(
      self::DOC . 'SPDXRef-item2')->getLicenseInfosInFile());
    $this->assertEquals(['Autoconf-exception-generic', 'GPL-3.0-or-later'],
      array_keys($inFile));
    $candidate = $inFile['Autoconf-exception-generic']->getLicenseCandidate();
    $this->assertEquals('Autoconf generic exception', $candidate->getFullName());
    $this->assertEquals('https://example.org/autoconf', $candidate->getUrl());
  }

  public function testLicenseSetConclusion()
  {
    $this->assertEquals(['Autoconf-exception-generic', 'MIT'],
      $this->concluded('SPDXRef-item3'));
    $this->assertEquals(['MIT'], $this->inFile('SPDXRef-item3'));
  }

  public function testConclusionEqualToItsOnlyFinding()
  {
    $this->assertEquals(['GPL-3.0-or-later'], $this->concluded('SPDXRef-item4'));
    $this->assertEquals(['GPL-3.0-or-later'], $this->inFile('SPDXRef-item4'));
  }

  public function testUnclearedFileHasNoConclusion()
  {
    $this->assertEquals([], $this->concluded('SPDXRef-item5'));
    $this->assertEquals(['GPL-3.0-or-later'], $this->inFile('SPDXRef-item5'));
  }

  public function testUndecidableConclusionIsNotImported()
  {
    $this->assertEquals([], $this->concluded('SPDXRef-item6'));
    $this->assertEquals(['GPL-3.0-or-later', 'MIT'], $this->inFile('SPDXRef-item6'));
  }

  public function testRelationshipStatesTheConclusion()
  {
    $this->assertEquals(['MIT'], $this->concluded('SPDXRef-item7'));
    $this->assertEquals(['GPL-3.0-or-later', 'MIT'], $this->inFile('SPDXRef-item7'));
  }

  public function testRelationshipToLicenseSet()
  {
    $this->assertEquals(['Dual-license', 'GPL-3.0-or-later', 'MIT'],
      $this->concluded('SPDXRef-item8'));
  }
}
