<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\ReportImport\Test;

use Fossology\ReportImport\ReportImportDataItem;
use Fossology\ReportImport\SpdxTwoImportSource;

require_once __DIR__ . '/../../../vendor/autoload.php';
require_once __DIR__ . '/../../agent/SpdxTwoImportSource.php';

/**
 * @brief Parse an SPDX 2 RDF/XML report through the RDF library
 */
class SpdxTwoImportSourceTest extends \PHPUnit\Framework\TestCase
{
  const FILE_ID = 'http://localhost/repo/spdx2-minimal.spdx.rdf#SPDXRef-item2';

  /** @var SpdxTwoImportSource */
  private $source;

  protected function setUp(): void
  {
    $this->source = new SpdxTwoImportSource(
      __DIR__ . '/testdata/spdx2-minimal.spdx.rdf');
  }

  private function licenseIds(array $items)
  {
    return array_map(function (ReportImportDataItem $item) {
      return $item->getLicenseId();
    }, $items);
  }

  public function testParseRdfXml()
  {
    $this->assertTrue($this->source->parse());
    $this->assertEquals('2.3', $this->source->getVersion());
  }

  public function testGetAllFiles()
  {
    $this->source->parse();
    $this->assertEquals([self::FILE_ID => 'minimal.tar.gz/minimal/main.c'],
      $this->source->getAllFiles());
  }

  public function testGetHashesMap()
  {
    $this->source->parse();
    $this->assertEquals([
      'sha1' => 'a9993e364706816aba3e25717850c26c9cd0d89d',
      'md5' => '900150983cd24fb0d6963f7d28e17f72'
    ], $this->source->getHashesMap(self::FILE_ID));
  }

  public function testGetDataForFile()
  {
    $this->source->parse();
    $data = $this->source->getDataForFile(self::FILE_ID);
    $this->assertEquals(['MIT'], $this->licenseIds($data->getLicensesConcluded()));
    $this->assertEquals(['MIT'], $this->licenseIds($data->getLicenseInfosInFile()));
    $this->assertEquals(['Copyright (c) 2026 Example'], $data->getCopyrightTexts());
  }
}
