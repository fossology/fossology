<?php
/*
 SPDX-FileCopyrightText: © 2015-2017,2023-2024 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\ReportImport;

use EasyRdf\Graph;
use EasyRdf\Literal;
use EasyRdf\RdfNamespace;
use EasyRdf\Resource;
use Fossology\Lib\Data\License;
use Fossology\Lib\Data\LicenseRef;
use Fossology\Lib\Util\StringOperation;

require_once 'ReportImportData.php';
require_once 'ReportImportDataItem.php';
require_once 'ImportSource.php';

class SpdxThreeImportSource implements ImportSource
{
  const TERMS = 'https://spdx.org/rdf/3.0.0/terms#';
  const SPDX_URL = 'http://spdx.org/licenses/';
  const SPDX_FILE = 'spdx:File';

  /** @var string */
  private $filename;
  /** @var string */
  private $uri;
  /** @var Graph $graph */
  private $graph;
  /** @var Resource */
  private $spdxDoc;
  /** @var Resource[][]|null Conclusion nodes keyed by file URI */
  private $concludedBlocks = null;
  /** @var Resource[][]|null Annotation nodes keyed by file URI */
  private $inFileLicenses = null;

  function __construct($filename, $uri = null)
  {
    $this->filename = $filename;
    $this->uri = $uri;
  }

  /**
   * @return bool
   */
  public function parse()
  {
    RdfNamespace::set('spdx', self::TERMS);
    $this->graph = $this->loadGraph($this->filename, $this->uri);
    $this->spdxDoc = $this->getSpdxDoc();
    $this->concludedBlocks = null;
    $this->inFileLicenses = null;
    return $this->graph !== null && $this->spdxDoc !== null;
  }
  /**
   * @return null
   */
  public function getVersion(){
    return null;
  }

  private function loadGraph($filename, $uri = null)
  {
    /** @var Graph $graph */
    $graph = new Graph();
    if (StringOperation::stringEndsWith($filename, ".rdf") || StringOperation::stringEndsWith($filename, ".rdf.xml")) {
      $graph->parseFile($filename, 'rdfxml', $uri);
    } elseif (StringOperation::stringEndsWith($filename, ".ttl")) {
      $graph->parseFile($filename, 'turtle', $uri);
    } else {
      $graph->parseFile($filename, 'guess', $uri);
    }
    return $graph;
  }


  private function getSpdxDoc()
  {
    $docs = $this->graph->allOfType("spdx:SpdxDocument");
    if (count($docs) == 1) {
      return $docs[0];
    } else {
      error_log("ERROR: Expected exactly one SPDX document, found " . count($docs));
      return null;
    }
  }

  /**
   * @return array
   */
  public function getAllFiles()
  {
      $files = $this->graph->allOfType("spdx:File");
      $fileIds = array();
      foreach ($files as $file) {
        $fileIds[$file->getUri()] = trim($file->getLiteral("spdx:name")->getValue());
    }
    return $fileIds;
  }

  /**
   * @param string $fileId File URI
   * @return array
   */
  public function getHashesMap($fileId)
  {
      $fileNode = $this->graph->resource($fileId, self::SPDX_FILE);
      if ($fileNode->getLiteral("spdx:name") == null) {
        return [];
      }
      $hashes = [];
      $algoKeyPrefix = self::TERMS . 'checksumAlgorithm_';
      /* @var $checksums Resource[] */
      $checksums = $fileNode->getResource("spdx:verifiedUsing");
      $algorithm = $checksums->allResources("spdx:algorithm");
      $value = $checksums->allLiterals("spdx:hashValue");
      for ($i=0;$i<count($algorithm);$i++){
        if (StringOperation::stringStartsWith($algorithm[$i]->getUri(), $algoKeyPrefix)) {
          $algo = substr($algorithm[$i]->getUri(), strlen($algoKeyPrefix));
        } else {
          $algo = $algorithm[$i]->getUri();
        }
        $hashes[$algo] = trim($value[$i]);
      }
      return $hashes;
  }

  /**
   * @param string $fileid File URI
   * @return ReportImportData
   */
  public function getDataForFile($fileid): ReportImportData
  {
    return new ReportImportData($this->getLicenseInfoInFileForFile($fileid),
      $this->getConcludedLicenseInfoForFile($fileid),
      $this->getCopyrightTextsForFile($fileid));
  }

  /**
   * @param $propertyId
   * @return array
   */
  public function getLicenseInfoInFileForFile($propertyId)
  {
    if ($this->inFileLicenses === null) {
      $this->inFileLicenses = $this->findInFileLicenses();
    }
    $output = [];
    foreach ($this->inFileLicenses[$propertyId] ?? [] as $license) {
      $output = array_merge($output, $this->parseLicense($license));
    }
    return $output;
  }

  /**
   * Find the license findings of every file, once per report.
   *
   * Merged nodes also link to files through conclusions, so only the files an
   * Annotation names in spdx:subject count.
   * @return Resource[][] Annotation nodes keyed by file URI
   */
  private function findInFileLicenses()
  {
    $subjects = $this->getFileSubjects();
    $fileBySubject = array_flip($subjects);
    $findings = [];
    foreach ($this->graph->allOfType('spdx:Annotation') as $annotation) {
      if (!$this->isNotNoassertion($annotation->getUri())) {
        continue;
      }
      $linkedFiles = [];
      foreach ($annotation->allResources('spdx:spdxId') as $target) {
        $linkedFiles[$target->getUri()] = true;
      }
      foreach ($annotation->allLiterals('spdx:subject') as $literal) {
        $fileUri = $fileBySubject[trim($literal->getValue())] ?? null;
        if ($fileUri !== null && isset($linkedFiles[$fileUri])) {
          $findings[$fileUri][] = $annotation;
        }
      }
      // Files without an spdxId literal cannot be named by a subject.
      foreach (array_keys($linkedFiles) as $fileUri) {
        if (!array_key_exists($fileUri, $subjects) &&
          $this->graph->resource($fileUri)->isA(self::SPDX_FILE)) {
          $findings[$fileUri][] = $annotation;
        }
      }
    }
    return $findings;
  }

  /**
   * @return string[] Annotation subject of every file, keyed by file URI
   */
  private function getFileSubjects()
  {
    $subjects = [];
    foreach ($this->graph->allOfType(self::SPDX_FILE) as $file) {
      $spdxId = $file->getLiteral("spdx:spdxId");
      if ($spdxId != null) {
        $subjects[$file->getUri()] = "File:" . trim($spdxId->getValue());
      }
    }
    return $subjects;
  }

  private function isNotNoassertion($str)
  {
    $str = strtolower($str);
    return !($str === strtolower(self::TERMS . "NoAssertionLicense") ||
      $str === strtolower(self::SPDX_URL . "NoAssertionLicense"));
  }

  /**
   * Parse license info. Element can be:
   * -# License ID (string)
   * -# License resource (expandedlicensing_CustomLicense, Annotation, expandedlicensing_ListedLicense)
   * -# License set (expandedlicensing_DisjunctiveLicenseSet, expandedlicensing_ConjunctiveLicenseSet)
   * -# Old-style license ID (Resource)
   * @param Resource|string $license
   * @return array|ReportImportDataItem[]
   */
  private function parseLicense($license)
  {
    if (is_string($license)) {
      return $this->parseLicenseId($license);
    } elseif ($license->isA('spdx:expandedlicensing_CustomLicense') ||
      $license->isA('spdx:expandedlicensing_ListedLicense') ||
      $license->isA('spdx:Annotation')){
      return $this->handleLicenseInfo($license);
    } elseif ($license->isA('spdx:expandedlicensing_DisjunctiveLicenseSet') ||
      $license->isA('spdx:expandedlicensing_ConjunctiveLicenseSet')) {
      return $this->handleLicenseSet($license);
    } 
    if ($license instanceof Resource || $license instanceof Graph) {
      return $this->parseLicenseId($license->getUri());
    } else {
      error_log("ERROR: can not handle license=[" . $license . "] of class=[" .
        get_class($license) . "]");
      return [];
    }
  }

  private function parseLicenseId($licenseId)
  {
    if (!is_string($licenseId)) {
      error_log("ERROR: Id not a string: " . $licenseId);
      return [];
    }
    if (!$this->isNotNoassertion($licenseId)) {
      return [];
    }

    if (StringOperation::stringStartsWith($licenseId, self::SPDX_URL)) {
      $spdxId = urldecode(substr($licenseId, strlen(self::SPDX_URL)));
      $item = new ReportImportDataItem($spdxId);
      return [$item];
    } else {
      error_log("ERROR: can not handle license with ID=" . $licenseId);
      return [];
    }
  }

  /**
   * From License resource, create ReportImportDataItem.
   * If the resource is an ExtractedLicensingInfo, the license is generally a
   * candidate license.
   * @param Resource $license License resource
   * @return ReportImportDataItem[]
   */
  private function handleLicenseInfo($license)
  {
    if ($license->isA('spdx:expandedlicensing_CustomLicense')) {
      $licenseIdLiteral = $license->getLiteral("spdx:spdxId");
      $rawLicenseId = ($licenseIdLiteral != null) ?
        trim($licenseIdLiteral->getValue()) : "";
    } else {
      $rawLicenseId = $this->getLicenseIdFromUri($license->getUri());
    }
    $licenseNameLiteral = $license->getLiteral("spdx:name");
    $licenseTextLiteral = $license->getLiteral("spdx:simplelicensing_licenseText");
    if ($rawLicenseId !== "" && $licenseNameLiteral != null &&
      $licenseTextLiteral != null) {
      $seeAlsoLiteral = $license->getLiteral("spdx:expandedlicensing_seeAlso");
      $licenseId = $this->stripLicenseRefPrefix($rawLicenseId);

      $isCustomText = false;
      if ($license->isA('spdx:expandedlicensing_CustomLicense') &&
        (strlen($licenseId) > 33 &&
          substr($licenseId, -33, 1) === "-" &&
          ctype_alnum(substr($licenseId, -32))
        )) {
        $licenseId = substr($licenseId, 0, -33);
        $isCustomText = true;
      }

      $item = new ReportImportDataItem($licenseId);
      if ($isCustomText) {
        $item->setCustomText($licenseTextLiteral->getValue());
      }
      $item->setLicenseCandidate(trim($licenseNameLiteral->getValue()),
        $licenseTextLiteral->getValue(),
        strpos($rawLicenseId, LicenseRef::SPDXREF_PREFIX),
        ($seeAlsoLiteral != null) ? trim($seeAlsoLiteral->getValue()) : ""
      );

      return [$item];
    }
    // Annotations name a listed license by URI only, without name or text.
    if ($rawLicenseId !== "" &&
      !$license->isA('spdx:expandedlicensing_CustomLicense')) {
      return [new ReportImportDataItem($this->stripLicenseRefPrefix($rawLicenseId))];
    }
    return [];
  }

  /**
   * License id of a listed license resource, which has no id literal.
   * @param string $uri Resource URI, a license list URL or a "#<id>" reference
   * @return string License id, empty when the URI carries none
   */
  private function getLicenseIdFromUri($uri)
  {
    // NoAssertionLicense and NoneLicense are vocabulary terms, not licenses.
    if (StringOperation::stringStartsWith($uri, self::TERMS)) {
      return "";
    }
    if (StringOperation::stringStartsWith($uri, self::SPDX_URL)) {
      return urldecode(substr($uri, strlen(self::SPDX_URL)));
    }
    $hashPos = strrpos($uri, '#');
    if ($hashPos === false) {
      return "";
    }
    return urldecode(substr($uri, $hashPos + 1));
  }

  private function stripLicenseRefPrefix($licenseId)
  {
    if (StringOperation::stringStartsWith($licenseId, LicenseRef::SPDXREF_PREFIX)) {
      if (StringOperation::stringStartsWith($licenseId, LicenseRef::SPDXREF_PREFIX_FOSSOLOGY)) {
        return urldecode(substr($licenseId, strlen(LicenseRef::SPDXREF_PREFIX_FOSSOLOGY)));
      }
      return urldecode(substr($licenseId, strlen(LicenseRef::SPDXREF_PREFIX)));
    } else {
      return urldecode($licenseId);
    }
  }

  private function handleLicenseSet($license)
  {
    $output = [];
    $subLicenses = $license->allResources("spdx:expandedlicensing_member");
    if (sizeof($subLicenses) > 1 && $license->isA('spdx:expandedlicensing_DisjunctiveLicenseSet')) {
      $output[] = new ReportImportDataItem("Dual-license");
    }
    foreach ($subLicenses as $subLicense) {
      $innerOutput = $this->parseLicense($subLicense);
      $output = array_merge($output, $innerOutput);
    }
    return $output;
  }

  /**
   * @param $propertyId
   * @return array
   */
  public function getConcludedLicenseInfoForFile($propertyId)
  {
    if ($this->concludedBlocks === null) {
      $this->concludedBlocks = $this->findConcludedBlocks();
    }
    $output = [];
    foreach ($this->concludedBlocks[$propertyId] ?? [] as $block) {
      // NoneLicense and NoAssertionLicense conclude no license.
      if (StringOperation::stringStartsWith($block->getUri(), self::TERMS)) {
        continue;
      }
      $output = array_merge($output, $this->parseLicense($block));
    }
    return $output;
  }

  /**
   * Find the conclusion of every file.
   *
   * A hasConcludedLicense relationship states it. Older reports lack one, so a
   * node linked to the file without naming it in spdx:subject is the conclusion.
   * @return Resource[][] Conclusion nodes keyed by file URI
   */
  private function findConcludedBlocks()
  {
    $subjects = $this->getFileSubjects();

    $certain = [];
    $candidates = [];
    $setMembers = [];
    $roleNodes = [];
    foreach ($this->graph->resources() as $node) {
      $linkedFiles = [];
      foreach ($node->allResources('spdx:spdxId') as $target) {
        if (array_key_exists($target->getUri(), $subjects)) {
          $linkedFiles[] = $target->getUri();
        }
      }
      if (empty($linkedFiles)) {
        continue;
      }
      if ($node->isA('spdx:expandedlicensing_ConjunctiveLicenseSet') ||
        $node->isA('spdx:expandedlicensing_DisjunctiveLicenseSet')) {
        foreach ($linkedFiles as $fileUri) {
          $certain[$fileUri][] = $node;
          foreach ($node->allResources('spdx:expandedlicensing_member') as $member) {
            $setMembers[$member->getUri()][$fileUri] = true;
          }
        }
      } elseif ($node->isA('spdx:simplelicensing_AnyLicenseInfo') ||
        $node->isA('spdx:expandedlicensing_ListedLicense') ||
        $node->isA('spdx:expandedlicensing_IndividualLicensingInfo')) {
        $roleNodes[] = [$node, $linkedFiles];
      }
    }

    foreach ($roleNodes as list($node, $linkedFiles)) {
      $nodeSubjects = [];
      foreach ($node->allLiterals('spdx:subject') as $literal) {
        $nodeSubjects[trim($literal->getValue())] = true;
      }
      foreach ($linkedFiles as $fileUri) {
        if (isset($setMembers[$node->getUri()][$fileUri])) {
          continue;
        }
        if (isset($nodeSubjects[$subjects[$fileUri]])) {
          $candidates[$fileUri][] = $node;
        } else {
          $certain[$fileUri][] = $node;
        }
      }
    }

    $blocks = $certain;
    foreach ($this->findConcludedRelationships($subjects) as $fileUri => $nodes) {
      $blocks[$fileUri] = $nodes;
      unset($candidates[$fileUri]);
    }
    foreach ($candidates as $fileUri => $nodes) {
      if (array_key_exists($fileUri, $blocks)) {
        continue;
      }
      if (count($nodes) == 1) {
        $blocks[$fileUri] = $nodes;
      } else {
        $logUri = str_replace(["\r", "\n"], " ", $fileUri);
        error_log("WARNING: concluded license of $logUri is ambiguous, not imported");
      }
    }
    return $blocks;
  }

  /**
   * Conclusions stated by hasConcludedLicense relationships from a file.
   * Reports written before these relationships existed have none.
   * @param string[] $subjects Annotation subjects keyed by file URI
   * @return Resource[][] License nodes keyed by file URI
   */
  private function findConcludedRelationships($subjects)
  {
    $related = [];
    foreach ($this->graph->allOfType('spdx:Relationship') as $relationship) {
      $typeLiteral = $relationship->getLiteral('spdx:relationshipType');
      $typeResource = $relationship->getResource('spdx:relationshipType');
      $type = ($typeLiteral != null) ? trim($typeLiteral->getValue()) :
        (($typeResource != null) ? $typeResource->getUri() : "");
      if (!StringOperation::stringEndsWith($type, 'hasConcludedLicense')) {
        continue;
      }
      $from = $relationship->getResource('spdx:from');
      if ($from === null || !array_key_exists($from->getUri(), $subjects)) {
        continue;
      }
      foreach ($relationship->allResources('spdx:to') as $target) {
        $related[$from->getUri()][] = $target;
      }
    }
    return $related;
  }

  /**
   * @param string $fileId File URI
   * @return array Copyrights from the file or empty array
   */
  private function getCopyrightTextsForFile($fileId): array
  {
    $fileNode = $this->graph->resource($fileId, self::SPDX_FILE);
    /* @var $licenses Literal[] */
    $copyrights = $fileNode->allLiterals("spdx:software_copyrightText");
    if (count($copyrights) == 1 && $copyrights[0] instanceof Literal) {
      # There should be only 1 copyright element containing 1 copyright per line
      $copyrights = explode("\n", trim($copyrights[0]->getValue()));
      return array_map('trim', $copyrights);
    }
    # There is only 1 copyright literal or noAssertion resource
    return [];
  }
}
