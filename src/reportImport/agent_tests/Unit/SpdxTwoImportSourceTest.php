<?php
/*
 SPDX-FileCopyrightText: © 2026 Utkarsh Sharma <utkarsh4.sharma005@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\ReportImport\Test;

use Fossology\ReportImport\ReportImportDataItem;
use Fossology\ReportImport\SpdxTwoImportSource;

require_once __DIR__ . '/../../../vendor/autoload.php';
require_once __DIR__ . '/../../agent/SpdxTwoImportSource.php';

class SpdxTwoImportSourceTest extends \PHPUnit\Framework\TestCase
{
  const FILE_ID = 'http://example.org/spdx#SPDXRef-item1';

  /** @var string[] */
  private $tempFiles = [];

  protected function tearDown(): void
  {
    foreach ($this->tempFiles as $file) {
      if (file_exists($file)) {
        unlink($file);
      }
    }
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
    $this->assertEquals([self::FILE_ID => './src/main.c'], $source->getAllFiles());
    $licenses = $source->getDataForFile(self::FILE_ID)->getLicensesConcluded();
    $this->assertEquals(['MIT'], array_map(function (ReportImportDataItem $item) {
      return $item->getLicenseId();
    }, $licenses));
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
