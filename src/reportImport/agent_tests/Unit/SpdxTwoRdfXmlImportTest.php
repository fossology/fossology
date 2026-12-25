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

class SpdxTwoRdfXmlImportTest extends \PHPUnit\Framework\TestCase
{
  const FILE_ID = 'http://example.org/spdx#SPDXRef-item1';

  const RDF = <<<'RDF'
<?xml version="1.0" encoding="UTF-8"?>
<rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#"
  xmlns:rdfs="http://www.w3.org/2000/01/rdf-schema#"
  xmlns:spdx="http://spdx.org/rdf/terms#">
  <spdx:SpdxDocument rdf:about="http://example.org/spdx#SPDXRef-DOCUMENT">
    <spdx:specVersion>SPDX-2.3</spdx:specVersion>
    <spdx:relationship>
      <spdx:Relationship>
        <spdx:relationshipType rdf:resource="http://spdx.org/rdf/terms#relationshipType_describes"/>
        <spdx:relatedSpdxElement>
          <spdx:Package rdf:about="http://example.org/spdx#SPDXRef-upload1">
            <spdx:hasFile>
              <spdx:File rdf:about="http://example.org/spdx#SPDXRef-item1">
                <spdx:fileName>./src/main.c</spdx:fileName>
                <spdx:checksum>
                  <spdx:Checksum>
                    <spdx:algorithm rdf:resource="http://spdx.org/rdf/terms#checksumAlgorithm_sha1"/>
                    <spdx:checksumValue>a9993e364706816aba3e25717850c26c9cd0d89d</spdx:checksumValue>
                  </spdx:Checksum>
                </spdx:checksum>
                <spdx:licenseConcluded>
                  <spdx:DisjunctiveLicenseSet>
                    <spdx:member rdf:resource="http://spdx.org/licenses/MIT"/>
                    <spdx:member rdf:resource="http://spdx.org/licenses/Apache-2.0"/>
                  </spdx:DisjunctiveLicenseSet>
                </spdx:licenseConcluded>
                <spdx:licenseInfoInFile>
                  <spdx:ExtractedLicensingInfo rdf:about="http://example.org/spdx#LicenseRef-Custom">
                    <spdx:licenseId>LicenseRef-Custom</spdx:licenseId>
                    <spdx:name>Custom License</spdx:name>
                    <spdx:extractedText>Permission is granted.</spdx:extractedText>
                  </spdx:ExtractedLicensingInfo>
                </spdx:licenseInfoInFile>
                <spdx:copyrightText>Copyright 2026 Alice
Copyright 2026 Bob</spdx:copyrightText>
              </spdx:File>
            </spdx:hasFile>
          </spdx:Package>
        </spdx:relatedSpdxElement>
      </spdx:Relationship>
    </spdx:relationship>
  </spdx:SpdxDocument>
</rdf:RDF>
RDF;

  /** @var string */
  private $tempFile;
  /** @var string */
  private $testFile;

  protected function setUp(): void
  {
    $this->tempFile = tempnam(sys_get_temp_dir(), 'spdx2_test_');
    $this->testFile = $this->tempFile . '.rdf';
    file_put_contents($this->testFile, self::RDF);
  }

  protected function tearDown(): void
  {
    foreach ([$this->testFile, $this->tempFile] as $file) {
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
    $source = new SpdxTwoImportSource($this->testFile);
    $this->assertTrue($source->parse());
    $this->assertEquals('2.3', $source->getVersion());
    $this->assertEquals([self::FILE_ID => './src/main.c'], $source->getAllFiles());
    $this->assertEquals(['sha1' => 'a9993e364706816aba3e25717850c26c9cd0d89d'],
      $source->getHashesMap(self::FILE_ID));
  }

  public function testGetDataForFile()
  {
    $source = new SpdxTwoImportSource($this->testFile);
    $this->assertTrue($source->parse());
    $data = $source->getDataForFile(self::FILE_ID);

    $this->assertEquals(['Dual-license', 'MIT', 'Apache-2.0'],
      $this->licenseIds($data->getLicensesConcluded()));

    $infos = $data->getLicenseInfosInFile();
    $this->assertEquals(['Custom'], $this->licenseIds($infos));
    $this->assertTrue($infos[0]->isSetLicenseCandidate());
    $this->assertEquals('Permission is granted.',
      $infos[0]->getLicenseCandidate()->getText());

    $this->assertEquals(['Copyright 2026 Alice', 'Copyright 2026 Bob'],
      $data->getCopyrightTexts());
  }
}
