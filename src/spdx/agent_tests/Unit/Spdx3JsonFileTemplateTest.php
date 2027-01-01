<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Spdx\Test;

use Fossology\Lib\Data\License;
use Fossology\Lib\Data\Report\FileNode;
use Fossology\Lib\Data\Report\SpdxLicenseInfo;
use Twig\Environment;
use Twig\Loader\FilesystemLoader;

require_once __DIR__ . '/../../../vendor/autoload.php';

/**
 * @brief Conclusions in the SPDX 3 JSON and JSON-LD file templates
 *
 * Every file states its conclusion with one hasConcludedLicense relationship,
 * and no conclusion shares an spdxId with the file or an annotation.
 */
class Spdx3JsonFileTemplateTest extends \PHPUnit\Framework\TestCase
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

  public static function templates()
  {
    return [
      'json' => ['spdx3json-file.twig',
        'https://spdx.org/rdf/3.0.0/terms/Software/File#SPDXRef-item'],
      'json-ld' => ['spdx3jsonld-file.twig', 'File:SPDXRef-item'],
    ];
  }

  private function license($spdxId, $fullName)
  {
    $info = new SpdxLicenseInfo();
    return $info->setLicenseObj(new License(1, $spdxId, $fullName, 0,
      "$fullName text", "", "", $spdxId));
  }

  private function cleared(array $concluded, array $scanners)
  {
    $node = (new FileNode())->setIsCleared(true);
    foreach ($concluded as $license) {
      $node->addConcludedLicense($license);
    }
    foreach ($scanners as $license) {
      $node->addScanner($license);
    }
    return $node;
  }

  /**
   * @param string $template
   * @param FileNode[] $files File nodes keyed by file id
   * @param bool $licenseCommentState Whether file comments are written
   * @param string $fileName File name prefix
   * @param string $uri Document URI
   * @return array[] Decoded elements
   */
  private function render($template, array $files, $licenseCommentState = false,
    $fileName = 'dir/file', $uri = 'http://localhost/repo/test.json')
  {
    $content = '';
    foreach ($files as $fileId => $fileData) {
      $content .= $this->twig->render($template, [
        'fileId' => $fileId, 'fileName' => $fileName . $fileId,
        'sha1' => 'a9993e364706816aba3e25717850c26c9cd0d89d',
        'md5' => '900150983cd24fb0d6963f7d28e17f72',
        'sha256' => 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',
        'uri' => $uri, 'fileData' => $fileData,
        'licenseList' => $this->licenseList,
        'licenseCommentState' => $licenseCommentState,
      ]);
    }
    $elements = json_decode('[' . rtrim($content, " \n,") . ']', true);
    $this->assertIsArray($elements, json_last_error_msg());
    return $elements;
  }

  /**
   * @return array Element the file's conclusion relationship points to
   */
  private function conclusion(array $elements, $fileRef)
  {
    $relationships = array_values(array_filter($elements, function ($element) use ($fileRef) {
      return $element['type'] === 'Relationship' && $element['from'] === $fileRef &&
        $element['relationshipType'] === 'hasConcludedLicense';
    }));
    $this->assertCount(1, $relationships, "conclusions of $fileRef");
    $this->assertCount(1, $relationships[0]['to']);
    $targets = array_values(array_filter($elements, function ($element) use ($relationships) {
      return $element['spdxId'] === $relationships[0]['to'][0];
    }));
    $this->assertCount(1, $targets, "target of $fileRef");
    return $targets[0];
  }

  /**
   * @dataProvider templates
   */
  public function testEveryFileStatesItsConclusion($template, $filePrefix)
  {
    $elements = $this->render($template, [
      1 => $this->cleared(['MIT'], ['MIT', 'GPL-3.0-or-later']),
      2 => $this->cleared(['GPL-3.0-or-later'], ['MIT', 'GPL-3.0-or-later']),
      3 => $this->cleared(['LicenseRef-fossology-Own'], ['MIT']),
      4 => $this->cleared([], []),
      5 => new FileNode(),
      7 => $this->cleared(['MIT', 'GPL-3.0-or-later'], ['MIT']),
      8 => $this->cleared(['Dual-license', 'MIT', 'GPL-3.0-or-later'], ['MIT']),
    ]);

    $ids = array_column($elements, 'spdxId');
    $this->assertEquals(array_unique($ids), $ids, 'spdxIds must be unique');

    $this->assertStringEndsWith('-concludedLicense#MIT',
      $this->conclusion($elements, $filePrefix . 1)['spdxId']);
    $this->assertStringEndsWith('-concludedLicense#GPL-3.0-or-later',
      $this->conclusion($elements, $filePrefix . 2)['spdxId']);
    $this->assertStringEndsWith('-concludedLicense#LicenseRef-fossology-Own',
      $this->conclusion($elements, $filePrefix . 3)['spdxId']);
    $this->assertEquals('expandedlicensing_IndividualLicensingInfo',
      $this->conclusion($elements, $filePrefix . 4)['type']);
    $this->assertStringEndsWith('#NoneLicense',
      $this->conclusion($elements, $filePrefix . 4)['spdxId']);
    $this->assertStringEndsWith('#NoAssertionLicense',
      $this->conclusion($elements, $filePrefix . 5)['spdxId']);

    $set = $this->conclusion($elements, $filePrefix . 7);
    $this->assertEquals('expandedlicensing_ConjunctiveLicenseSet', $set['type']);
    $this->assertNotEquals($filePrefix . 7, $set['spdxId']);
    $this->assertCount(2, $set['expandedlicensing_member']);

    $dual = $this->conclusion($elements, $filePrefix . 8);
    $this->assertEquals('expandedlicensing_DisjunctiveLicenseSet', $dual['type']);
  }

  /**
   * @dataProvider templates
   */
  public function testFileWithCommentCopyrightAndAcknowledgement($template, $filePrefix)
  {
    $file = $this->cleared(['MIT'], ['MIT'])
      ->addComment('A comment')
      ->addCopyright('Copyright (c) 2026 Someone')
      ->addAcknowledgement('An acknowledgement');
    $elements = $this->render($template, [1 => $file], true);

    $files = array_values(array_filter($elements, function ($element) use ($filePrefix) {
      return $element['spdxId'] === $filePrefix . 1;
    }));
    $this->assertCount(1, $files);
    $this->assertStringContainsString('A comment', $files[0]['comment']);
    $this->assertStringContainsString('Someone', $files[0]['software_copyrightText']);
    $this->assertStringContainsString('An acknowledgement',
      $files[0]['software_attributionText']);
    $this->assertStringEndsWith('-concludedLicense#MIT',
      $this->conclusion($elements, $filePrefix . 1)['spdxId']);
  }

  /**
   * @dataProvider templates
   */
  public function testSpecialCharactersAreEscaped($template, $filePrefix)
  {
    $this->licenseList['Tab'] = (new SpdxLicenseInfo())->setLicenseObj(new License(
      1, 'Tab', 'Tab "\\" license', 0, "a.\tb\\c <d> & 'e'", 'http://a/"b\\c', '', 'Tab"\\'));
    $this->licenseList['Ref'] = (new SpdxLicenseInfo())->setLicenseObj(new License(
      1, 'LicenseRef-a"b\\c', 'Ref', 0, '', '', '', 'LicenseRef-Ref'));
    // The invalid UTF-8 byte becomes U+FFFD.
    $file = $this->cleared(['Tab'], ['Tab'])
      ->addComment("one \"two\"\nthree")
      ->addCopyright("Foo\\Bar\tLtd. \xE9")
      ->addAcknowledgement("Thanks\tto C:\\authors");
    $name = 'Tab "\\" license';
    $files = [
      1 => $file,
      2 => $this->cleared(['Tab', 'MIT'], []),
      3 => $this->cleared(['MIT'], ['Tab', 'Ref']),
      4 => $this->cleared(['Ref'], []),
      5 => $this->cleared(['Ref', 'MIT'], []),
    ];
    $elements = $this->render($template, $files, true, 'dir/q"uo\\te',
      'http://localhost/a\$b"c');

    $byId = array_column($elements, null, 'spdxId');
    $written = $byId[$filePrefix . 1];
    $this->assertSame('dir/q"uo\\te1', $written['name']);
    $this->assertSame("<text> one \"two\"\nthree </text>", $written['comment']);
    $this->assertSame("<text> Foo\\Bar\tLtd. \u{FFFD} </text>",
      $written['software_copyrightText']);
    $this->assertSame("<text> Thanks\tto C:\\authors </text>",
      $written['software_attributionText']);

    $text = "<text> a.\tb\\c <d> & 'e' </text>";
    $concluded = $this->conclusion($elements, $filePrefix . 1);
    $this->assertSame([$name, $text],
      [$concluded['name'], $concluded['simplelicensing_licenseText']]);
    $this->assertSame(['http://a/"b\\c'], $concluded['expandedlicensing_seeAlso']);
    $members = $this->conclusion($elements, $filePrefix . 2)['expandedlicensing_member'];
    $this->assertSame($text,
      array_column($members, 'simplelicensing_licenseText', 'name')[$name]);
    $this->assertSame(['http://a/"b\\c'],
      array_column($members, 'expandedlicensing_seeAlso', 'name')[$name]);
    $this->assertContains($filePrefix . '3#LicenseRef-a"b\\c', array_keys($byId));
    $this->assertContains($filePrefix . '3#Tab"\\', array_keys($byId));
    $this->assertSame("SPDX 2.X LicenseInfoInFiles: $text",
      array_column($elements, 'statement', 'name')[$name]);

    // Only the name is written once the license text was printed.
    $this->licenseList['Tab']->setTextPrinted(true);
    $elements = $this->render($template, $files);
    $this->assertContains($filePrefix . '3#Tab"\\', array_column($elements, 'spdxId'));
    $this->assertSame($name, $this->conclusion($elements, $filePrefix . 1)['name']);
    $this->assertContains($name, array_column(
      $this->conclusion($elements, $filePrefix . 2)['expandedlicensing_member'], 'name'));
  }
}
