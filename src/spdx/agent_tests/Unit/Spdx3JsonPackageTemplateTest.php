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
}
