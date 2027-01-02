<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors
 SPDX-FileCopyrightText: © 2026 Utkarsh Sharma <utkarsh4.sharma005@gmail.com>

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
  const VERSION_FILE_ID = 'http://example.org/spdx#SPDXRef-item1';

  /** @var SpdxTwoImportSource */
  private $source;

  /** @var string[] */
  private $tempFiles = [];

  protected function setUp(): void
  {
    $this->source = new SpdxTwoImportSource(
      __DIR__ . '/testdata/spdx2-minimal.spdx.rdf');
  }

  protected function tearDown(): void
  {
    foreach ($this->tempFiles as $file) {
      if (file_exists($file)) {
        unlink($file);
      }
    }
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

  private function writeDocument($specVersion)
  {
    $tempFile = tempnam(sys_get_temp_dir(), 'spdx2_test_');
    $file = $tempFile . '.ttl';
    $this->tempFiles[] = $tempFile;
    $this->tempFiles[] = $file;
    file_put_contents($file, <<<TTL
@prefix spdx: <http://spdx.org/rdf/terms#> .

<http://example.org/spdx#SPDXRef-DOCUMENT> a spdx:SpdxDocument ;
  spdx:specVersion "$specVersion" ;
  spdx:relationship [
    a spdx:Relationship ;
    spdx:relationshipType spdx:relationshipType_describes ;
    spdx:relatedSpdxElement <http://example.org/spdx#SPDXRef-upload1>
  ] .

<http://example.org/spdx#SPDXRef-upload1> a spdx:Package ;
  spdx:hasFile <http://example.org/spdx#SPDXRef-item1> .

<http://example.org/spdx#SPDXRef-item1> a spdx:File ;
  spdx:fileName "./src/main.c" ;
  spdx:licenseConcluded <http://spdx.org/licenses/MIT> .
TTL
    );
    return $file;
  }

  public static function provideSpdxTwoVersions()
  {
    return [
      ['SPDX-2.0', '2.0'],
      ['SPDX-2.1', '2.1'],
      ['SPDX-2.2', '2.2'],
      ['SPDX-2.3', '2.3'],
    ];
  }

  /**
   * @dataProvider provideSpdxTwoVersions
   */
  public function testSpdxTwoDocumentsAreSupported($specVersion, $version)
  {
    $source = new SpdxTwoImportSource($this->writeDocument($specVersion));
    $this->assertEquals($version, $source->getVersion());
    $this->assertTrue(SpdxTwoImportSource::isSupportedVersion($source->getVersion()));

    $this->assertTrue($source->parse());
    $this->assertEquals([self::VERSION_FILE_ID => './src/main.c'], $source->getAllFiles());
    $licenses = $source->getDataForFile(self::VERSION_FILE_ID)->getLicensesConcluded();
    $this->assertEquals(['MIT'], $this->licenseIds($licenses));
  }

  public function testIsSupportedVersionRejectsOtherVersions()
  {
    $this->assertFalse(SpdxTwoImportSource::isSupportedVersion(null));
    $this->assertFalse(SpdxTwoImportSource::isSupportedVersion(''));
    $this->assertFalse(SpdxTwoImportSource::isSupportedVersion('2'));
    $this->assertFalse(SpdxTwoImportSource::isSupportedVersion('3.0'));
    $this->assertFalse(SpdxTwoImportSource::isSupportedVersion('SPDX-2.3'));
  }
}
