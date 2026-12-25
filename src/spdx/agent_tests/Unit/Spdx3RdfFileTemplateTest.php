<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Spdx\Test;

use EasyRdf\Graph;
use EasyRdf\RdfNamespace;
use Fossology\Lib\Data\License;
use Fossology\Lib\Data\Report\FileNode;
use Fossology\Lib\Data\Report\SpdxLicenseInfo;
use Twig\Environment;
use Twig\Loader\FilesystemLoader;

require_once __DIR__ . '/../../../vendor/autoload.php';

/**
 * @brief Conclusions in the SPDX 3 RDF file template
 *
 * Every file gets one hasConcludedLicense relationship, so files concluding
 * a license that other files only mention stay apart once the RDF merges.
 */
class Spdx3RdfFileTemplateTest extends \PHPUnit\Framework\TestCase
{
  const TERMS = 'https://spdx.org/rdf/3.0.0/terms#';
  const BASE = 'http://localhost/repo/test.spdx.rdf';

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

  /**
   * @param FileNode[] $files File nodes keyed by file id
   * @return Graph
   */
  private function render(array $files)
  {
    $content = '';
    foreach ($files as $fileId => $fileData) {
      $content .= $this->twig->render('spdx3rdf-file.xml.twig', [
        'fileId' => $fileId, 'fileName' => "dir/file$fileId",
        'sha1' => 'a9993e364706816aba3e25717850c26c9cd0d89d',
        'md5' => '900150983cd24fb0d6963f7d28e17f72',
        'sha256' => 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',
        'uri' => self::BASE, 'fileData' => $fileData,
        'licenseList' => $this->licenseList, 'licenseCommentState' => false,
      ]);
    }
    $rdf = '<?xml version="1.0" encoding="UTF-8"?>' . "\n" .
      '<rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#"' .
      ' xmlns:spdx="' . self::TERMS . '" xml:base="' . self::BASE . '">' .
      $content . '</rdf:RDF>';
    RdfNamespace::set('spdx', self::TERMS);
    $graph = new Graph();
    $graph->parse($rdf, 'rdfxml', self::BASE);
    return $graph;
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
   * @return \EasyRdf\Resource[] Targets of the file's conclusion relationship
   */
  private function concludedTargets(Graph $graph, $fileId)
  {
    $relationships = [];
    foreach ($graph->allOfType('spdx:Relationship') as $relationship) {
      $from = $relationship->getResource('spdx:from');
      if ($from !== null && $from->getUri() == self::BASE . "#SPDXRef-item$fileId" &&
          trim($relationship->getLiteral('spdx:relationshipType')->getValue()) ===
          'hasConcludedLicense') {
        $relationships[] = $relationship;
      }
    }
    $this->assertCount(1, $relationships, "conclusions of file $fileId");
    return $relationships[0]->allResources('spdx:to');
  }

  private function targetUris(Graph $graph, $fileId)
  {
    return array_map(function ($target) {
      return $target->getUri();
    }, $this->concludedTargets($graph, $fileId));
  }

  public function testEveryFileStatesItsConclusion()
  {
    $graph = $this->render([
      1 => $this->cleared(['MIT'], ['MIT', 'GPL-3.0-or-later']),
      2 => $this->cleared(['GPL-3.0-or-later'], ['MIT', 'GPL-3.0-or-later']),
      3 => $this->cleared(['LicenseRef-fossology-Own'], ['MIT']),
      4 => $this->cleared([], ['MIT']),
      5 => (new FileNode())->addScanner('MIT'),
    ]);

    $this->assertEquals(['http://spdx.org/licenses/MIT'], $this->targetUris($graph, 1));
    $this->assertEquals(['http://spdx.org/licenses/GPL-3.0-or-later'],
      $this->targetUris($graph, 2));
    $this->assertEquals([self::BASE . '#LicenseRef-fossology-Own'],
      $this->targetUris($graph, 3));
    $this->assertEquals([self::TERMS . 'NoneLicense'], $this->targetUris($graph, 4));
    $this->assertEquals([self::TERMS . 'NoAssertionLicense'], $this->targetUris($graph, 5));
  }

  public function testLicenseSetConclusion()
  {
    $graph = $this->render([
      7 => $this->cleared(['MIT', 'GPL-3.0-or-later'], ['MIT']),
    ]);
    $targets = $this->concludedTargets($graph, 7);
    $this->assertCount(1, $targets);
    $this->assertTrue($targets[0]->isA('spdx:expandedlicensing_ConjunctiveLicenseSet'));
    $members = array_map(function ($member) {
      return $member->getUri();
    }, $targets[0]->allResources('spdx:expandedlicensing_member'));
    sort($members);
    $this->assertEquals(['http://spdx.org/licenses/GPL-3.0-or-later',
      'http://spdx.org/licenses/MIT'], $members);
  }

  public function testDualLicenseConclusion()
  {
    $graph = $this->render([
      8 => $this->cleared(['Dual-license', 'MIT', 'GPL-3.0-or-later'], ['MIT']),
    ]);
    $targets = $this->concludedTargets($graph, 8);
    $this->assertCount(1, $targets);
    $this->assertTrue($targets[0]->isA('spdx:expandedlicensing_DisjunctiveLicenseSet'));
  }

  public function testListedLicenseUsesLicenseListUri()
  {
    $graph = $this->render([1 => $this->cleared(['MIT'], [])]);
    $listed = array_map(function ($license) {
      return $license->getUri();
    }, $graph->allOfType('spdx:expandedlicensing_ListedLicense'));
    $this->assertEquals(['http://spdx.org/licenses/MIT'], $listed);
  }
}
