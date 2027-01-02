<?php
/*
 SPDX-FileCopyrightText: © 2026 FOSSology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @file
 * @brief UploadObligation model
 */
namespace Fossology\UI\Api\Models;

/**
 * @class UploadObligation
 * @package Fossology\UI\Api\Models
 * @brief Obligation applicable to an upload with the licenses that trigger it
 */
class UploadObligation extends Obligation
{
  /**
   * @var array $associatedLicenses
   * Licenses associated with the obligation, keyed by license id
   */
  private $associatedLicenses = [];

  /**
   * @var array $sourceOrder
   * Canonical order of license sources
   */
  private static $sourceOrder = [
    'main' => 0,
    'concluded' => 1,
    'scanned' => 2
  ];

  /**
   * Associate a license with the obligation.
   *
   * @param integer $id        License id
   * @param string  $shortName License short name
   * @param string  $spdxId    License SPDX id
   * @param string  $source    Source of the license (main, concluded, scanned)
   */
  public function addTriggeringLicense($id, $shortName, $spdxId, $source)
  {
    $id = intval($id);
    if ($id <= 0 || empty($shortName)) {
      return;
    }
    if (!isset($this->associatedLicenses[$id])) {
      $this->associatedLicenses[$id] = [
        'id' => $id,
        'shortName' => $shortName,
        'spdxId' => $spdxId,
        'sources' => []
      ];
    }
    if (!in_array($source, $this->associatedLicenses[$id]['sources'], true)) {
      $this->associatedLicenses[$id]['sources'][] = $source;
    }
  }

  /**
   * Get the associated licenses.
   *
   * @return array
   */
  public function getAssociatedLicenses()
  {
    $licenses = array_values($this->associatedLicenses);
    usort($licenses, function ($a, $b) {
      $comparison = strcasecmp($a['shortName'], $b['shortName']);
      return $comparison !== 0 ? $comparison : ($a['id'] <=> $b['id']);
    });
    foreach ($licenses as &$license) {
      usort($license['sources'], function ($a, $b) {
        $orderA = self::$sourceOrder[$a] ?? PHP_INT_MAX;
        $orderB = self::$sourceOrder[$b] ?? PHP_INT_MAX;
        return $orderA <=> $orderB;
      });
    }
    unset($license);
    return $licenses;
  }

  /**
   * Get UploadObligation element as associative array
   *
   * @param integer $version API version
   * @return array
   */
  public function getArray($version = ApiVersion::V1)
  {
    $obligation = parent::getArray();
    $obligation['licenses'] = $this->getAssociatedLicenses();
    return $obligation;
  }
}
