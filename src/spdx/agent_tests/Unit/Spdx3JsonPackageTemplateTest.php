<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Spdx\Test;

use Fossology\Lib\Data\License;
use Fossology\Lib\Data\Report\SpdxLicenseInfo;
use Twig\Environment;
use Twig\Loader\FilesystemLoader;

require_once __DIR__ . '/../../../vendor/autoload.php';

/**
 * @brief The SPDX 3 JSON and JSON-LD package templates write valid JSON
 *
 * Every optional field is set, so each conditional branch is rendered.
 */
class Spdx3JsonPackageTemplateTest extends \PHPUnit\Framework\TestCase
{
  /** @var SpdxLicenseInfo[] */
  private $licenseList;
  /** @var Environment */
  private $twig;

  protected function setUp(): void
  {
    // Same autoescape setting as twig.environment in services.xml.
    $this->twig = new Environment(
      new FilesystemLoader(__DIR__ . '/../../agent/template'),
      ['autoescape' => false]);
    $this->licenseList = [
      'MIT' => $this->license('MIT', 'MIT License'),
      'GPL-3.0-or-later' => $this->license('GPL-3.0-or-later', 'GPL v3 or later'),
      'Dual-license' => $this->license('Dual-license', 'Dual license'),
      'LicenseRef-fossology-Own' => $this->license('LicenseRef-fossology-Own',
        'Own License'),
    ];
  }

  private function license($spdxId, $fullName)
  {
    $info = new SpdxLicenseInfo();
    return $info->setLicenseObj(new License(1, $spdxId, $fullName, 0,
      "$fullName text", "", "", $spdxId));
  }

  public static function cases()
  {
    $mainLicenses = [
      'no main license' => [],
      'one listed license' => ['MIT'],
      'one LicenseRef' => ['LicenseRef-fossology-Own'],
      'two licenses' => ['MIT', 'LicenseRef-fossology-Own'],
      'dual license' => ['Dual-license', 'MIT', 'GPL-3.0-or-later'],
    ];
    $cases = [];
    foreach (['json' => 'spdx3json-package.twig',
      'json-ld' => 'spdx3jsonld-package.twig'] as $format => $template) {
      foreach ($mainLicenses as $name => $licenses) {
        $cases["$format, $name"] = [$template, $licenses];
      }
    }
    return $cases;
  }

  /**
   * @dataProvider cases
   */
  public function testPackageIsValidJson($template, $mainLicenses)
  {
    $content = $this->twig->render($template, [
      'packageId' => 7, 'uri' => 'http://localhost/repo/test.json',
      'packageName' => 'pkg-1.0.tar.gz', 'uploadName' => 'pkg-1.0.tar.gz',
      'packageVersion' => '1.0', 'releaseDate' => '2026-12-01T00:00:00Z',
      'generalAssessment' => 'General assessment',
      'componentType' => 'purl', 'componentId' => 'pkg:npm/pkg@1.0',
      'sha1' => 'a9993e364706816aba3e25717850c26c9cd0d89d',
      'md5' => '900150983cd24fb0d6963f7d28e17f72',
      'sha256' => 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',
      'verificationCode' => 'da39a3ee5e6b4b0d3255bfef95601890afd80709',
      'mainLicenses' => $mainLicenses, 'mainLicenseString' => '',
      'licenseComments' => 'Scanners: nomos', 'fileNodes' => '',
      'obligations' => ['Obligation text'], 'licenseList' => $this->licenseList,
      'EnableOsselotExport' => false,
    ]);
    $elements = json_decode('[' . rtrim($content, " \n,") . ']', true);
    $this->assertIsArray($elements, json_last_error_msg());

    $packages = array_values(array_filter($elements, function ($element) {
      return $element['type'] === 'software_Package';
    }));
    $this->assertCount(1, $packages);
    $this->assertEquals(['pkg:npm/pkg@1.0'],
      $packages[0]['externalRef'][0]['locator']);
  }

  public static function formats()
  {
    return ['json' => ['spdx3json'], 'json-ld' => ['spdx3jsonld']];
  }

  /**
   * @dataProvider formats
   */
  public function testSpecialCharactersAreEscaped($format)
  {
    $name = 'up\\"q.tar.gz';
    $text = "a.\tb\\c é";
    $uri = 'http://localhost/repo/a\$b"c.json';
    $this->licenseList['LicenseRef-Tab'] = (new SpdxLicenseInfo())->setLicenseObj(
      new License(1, 'LicenseRef-Tab', 'Tab "\\" license', 0, $text,
        'http://a/"b\\c', '', 'Tab"\\'));
    $package = $this->twig->render("$format-package.twig", [
      'packageId' => 7, 'uri' => $uri, 'packageName' => $name, 'mainLicenses' => [],
      'packageVersion' => $name, 'componentType' => 'purl', 'componentId' => $name,
      'licenseComments' => $text, 'generalAssessment' => $text,
      'obligations' => ["one \"two\"\n$text"], 'licenseList' => $this->licenseList,
    ]);
    $report = json_decode($this->twig->render("$format-document.twig", [
      'documentName' => $name, 'uri' => $uri,
      'userName' => 'CORP\\sam "x"',
      'packageIds' => [7], 'packageNodes' => $package,
      'concludedLicenseFileIds' => [1], 'declaredLicenseFileIds' => [],
      'licenseList' => $this->licenseList,
    ]), true);
    $this->assertIsArray($report, json_last_error_msg());

    $elements = $report['@graph'] ?? $report;
    $byType = array_column($elements, null, 'type');
    $this->assertSame($name, $byType['SpdxDocument']['name']);
    $this->assertSame($name, $byType['software_Package']['name']);
    $this->assertSame($name, $byType['software_Package']['software_packageVersion']);
    $this->assertSame([$name],
      $byType['software_Package']['externalRef'][0]['locator']);
    $this->assertSame("<text> $text </text>", $byType['software_Package']['comment']);
    $this->assertSame(["<text> one \"two\"\n$text </text>"],
      $byType['software_Package']['software_attributionText']);
    $licenses = array_column($elements, null, 'name');
    $license = $licenses['Tab "\\" license'];
    $this->assertStringEndsWith('Tab"\\', $license['spdxId']);
    $this->assertSame("<text>$text</text>", $license['simplelicensing_licenseText']);
    $this->assertSame(['http://a/"b\\c'], $license['expandedlicensing_seeAlso']);
    $this->assertStringContainsString('CORP\\sam "x"', $byType['Person']['spdxId']);
    $this->assertContains("<text> $text </text>",
      array_column(array_filter($elements, function ($element) {
        return $element['type'] === 'Annotation';
      }), 'comment'));
  }
}
