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
 * @brief File license relationships in SPDX 3 JSON and JSON-LD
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
   * @return array[] Decoded elements
   */
  private function render($template, array $files, $licenseCommentState = false)
  {
    $content = $this->renderFiles($template, $files, $licenseCommentState);
    $elements = json_decode('[' . rtrim($content, " \n,") . ']', true);
    $this->assertIsArray($elements, json_last_error_msg());
    return $elements;
  }

  private function renderFiles($template, array $files, $licenseCommentState = false)
  {
    $content = '';
    foreach ($files as $fileId => $fileData) {
      $content .= $this->twig->render($template, [
        'fileId' => $fileId, 'fileName' => "dir/file$fileId",
        'sha1' => 'a9993e364706816aba3e25717850c26c9cd0d89d',
        'md5' => '900150983cd24fb0d6963f7d28e17f72',
        'sha256' => 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',
        'uri' => 'http://localhost/repo/test.json', 'fileData' => $fileData,
        'licenseList' => $this->licenseList,
        'licenseCommentState' => $licenseCommentState,
      ]);
    }
    return $content;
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
      return ($element['spdxId'] ?? null) === $relationships[0]['to'][0];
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
  public function testDocumentUsesFileToLicenseRelationships($template, $filePrefix)
  {
    $fileNodes = $this->renderFiles($template, [
      1 => $this->cleared(['GPL-3.0-or-later'], ['MIT', 'LicenseRef-fossology-Own']),
      2 => (new FileNode())->addScanner('MIT'),
      3 => $this->cleared(['MIT'], []),
    ]);
    $elements = $this->renderDocument($template, $fileNodes, [1, 3], [2]);
    $customLicenses = array_values(array_filter($elements, function ($element) {
      return $element['type'] === 'expandedlicensing_CustomLicense';
    }));
    $this->assertCount(1, $customLicenses);
    $this->assertSame('Own License', $customLicenses[0]['name']);

    $fileIds = [$filePrefix . 1, $filePrefix . 2, $filePrefix . 3];
    $declarations = [];
    foreach ($elements as $element) {
      if ($element['type'] !== 'Relationship' || !in_array($element['relationshipType'],
          ['hasDeclaredLicense', 'hasConcludedLicense'], true)) {
        continue;
      }
      $this->assertContains($element['from'], $fileIds);
      $this->assertSame([], array_intersect($fileIds, $element['to']));
      if ($element['relationshipType'] === 'hasDeclaredLicense') {
        $this->assertArrayNotHasKey($element['from'], $declarations);
        $declarations[$element['from']] = $element['to'];
      }
    }

    $expressions = array_column(array_filter($elements, function ($element) {
      return $element['type'] === 'simplelicensing_LicenseExpression';
    }), 'simplelicensing_licenseExpression', 'spdxId');
    $this->assertSame(['MIT', 'MIT'], array_values($expressions));
    [$firstMit, $secondMit] = array_keys($expressions);
    $this->assertSame([
      $filePrefix . 1 => [$firstMit, $customLicenses[0]['spdxId']],
      $filePrefix . 2 => [$secondMit],
    ], $declarations);
    $this->assertStringEndsWith('-concludedLicense#GPL-3.0-or-later',
      $this->conclusion($elements, $filePrefix . 1)['spdxId']);
    $this->assertStringEndsWith('#NoAssertionLicense',
      $this->conclusion($elements, $filePrefix . 2)['spdxId']);
  }

  /**
   * @dataProvider templates
   */
  public function testDeclaredCustomLicenseUsesShortNameOverride($template, $filePrefix)
  {
    $shortName = 'LicenseRef-fossology-MIT-custom';
    $this->licenseList['custom-mit'] = (new SpdxLicenseInfo())
      ->setLicenseObj(new License(1, $shortName, 'Custom MIT', 0, 'Custom text', '', '', 'MIT'))
      ->setCustomText(true);
    $fileNodes = $this->renderFiles($template, [
      1 => (new FileNode())->addScanner('custom-mit'),
    ]);
    $elements = array_column($this->renderDocument($template, $fileNodes, [], [1]), null, 'spdxId');

    $customPrefix = $template === 'spdx3jsonld-file.twig' ? 'URI:' : 'http://localhost/repo/test.json#';
    $customId = $customPrefix . $shortName;
    $declarationId = $filePrefix . '1-hasDeclaredLicense';
    $this->assertArrayHasKey($customId, $elements);
    $this->assertSame('expandedlicensing_CustomLicense', $elements[$customId]['type']);
    $this->assertArrayNotHasKey($customPrefix . 'MIT', $elements);
    $this->assertArrayHasKey($declarationId, $elements);
    $this->assertSame([$customId], $elements[$declarationId]['to']);
  }

  /**
   * @dataProvider templates
   */
  public function testDeclaredLicenseReferencesCompoundExpression($template, $filePrefix)
  {
    $expression = 'GPL-2.0-only WITH Classpath-exception-2.0';
    $this->licenseList['classpath'] = $this->license($expression, 'GPL with Classpath exception');
    $elements = array_column($this->render($template, [
      1 => (new FileNode())->addScanner('classpath'),
    ]), null, 'spdxId');

    $declarationId = $filePrefix . '1-hasDeclaredLicense';
    $this->assertArrayHasKey($declarationId, $elements);
    $targets = $elements[$declarationId]['to'];
    $this->assertCount(1, $targets);
    $this->assertArrayHasKey($targets[0], $elements);
    $this->assertSame('simplelicensing_LicenseExpression', $elements[$targets[0]]['type']);
    $this->assertSame($expression, $elements[$targets[0]]['simplelicensing_licenseExpression']);
  }

  /**
   * @dataProvider templates
   */
  public function testDocumentWithoutFilesHasValidJson($template)
  {
    $this->renderDocument($template, '', [], []);
  }

  private function renderDocument($fileTemplate, $fileNodes, array $concludedIds, array $declaredIds)
  {
    $content = $this->twig->render(str_replace('-file', '-document', $fileTemplate), [
      'uri' => 'http://localhost/repo/test.json', 'documentName' => 'upload.tar.gz',
      'packageIds' => [7],
      'packageNodes' => '{"type":"software_Package"},' . $fileNodes,
      'concludedLicenseFileIds' => $concludedIds, 'declaredLicenseFileIds' => $declaredIds,
      'userName' => 'User (user@example.com)', 'toolVersion' => 'fossology',
      'organization' => '', 'dataLicense' => 'MIT', 'licenseList' => $this->licenseList,
    ]);
    $document = json_decode($content, true);
    $this->assertIsArray($document, json_last_error_msg());
    return $document['@graph'] ?? $document;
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
}
