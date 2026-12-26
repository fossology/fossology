<?php
/*
 SPDX-FileCopyrightText: © 2015-2017 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/
namespace Fossology\ReportImport;

use EasyRdf\Graph;
use Fossology\Lib\Data\LicenseRef;
use Fossology\Lib\Util\StringOperation;

class ReportImportHelper
{
  public static function matchesFileHashes(array $file, array $hashes, string $preferred): bool
  {
    if (isset($hashes[$preferred])) {
      return isset($file[$preferred]) &&
        strcasecmp($file[$preferred], $hashes[$preferred]) === 0;
    }

    $matched = false;
    foreach (['sha256', 'md5'] as $algorithm) {
      if (!isset($file[$algorithm], $hashes[$algorithm]) || $file[$algorithm] === '') {
        continue;
      }
      if (strcasecmp($file[$algorithm], $hashes[$algorithm]) !== 0) {
        return false;
      }
      $matched = true;
    }
    return $matched;
  }

  /**
   * Strip the SPDX LicenseRef prefix (and the FOSSology specific variant)
   * from a license id and URL-decode the remainder.
   * @param string $licenseId
   * @return string
   */
  public static function stripLicenseRefPrefix($licenseId)
  {
    if (StringOperation::stringStartsWith($licenseId, LicenseRef::SPDXREF_PREFIX)) {
      if (StringOperation::stringStartsWith($licenseId, LicenseRef::SPDXREF_PREFIX_FOSSOLOGY)) {
        return urldecode(substr($licenseId, strlen(LicenseRef::SPDXREF_PREFIX_FOSSOLOGY)));
      }
      return urldecode(substr($licenseId, strlen(LicenseRef::SPDXREF_PREFIX)));
    }
    return urldecode($licenseId);
  }

  private static function getTokensFromlicenseExpression($licenseExpr) // TODO
  {
    return array_filter(explode(' ', str_replace(array("(",")"), " ", $licenseExpr)));
  }

  public static function getShortnamesFromLicenseExpression($licenseExpr)
  {
    $licenseExprTokens = self::getTokensFromlicenseExpression($licenseExpr);
    $shortnames = array();
    $licenseRefPrefix = "LicenseRef-";
    foreach($licenseExprTokens as $token){
      if($token == "OR")
      {
        $shortnames[] = "Dual-license";
      }
      else if(substr($token, 0, strlen($licenseRefPrefix)) === $licenseRefPrefix)
      {
        $shortnames[] = urldecode(substr($token, strlen($licenseRefPrefix)));
      }
      else
      {
        $shortnames[] = urldecode($token);
      }
    }
    return $shortnames;
  }

  public static function stripPrefix($str)
  {
    $parts = explode('#', $str, 2);
    if (sizeof($parts) === 2)
    {
      return $parts[1];
    }
    return "";
  }

  public static function stripPrefixes($strs)
  {
    return array_map(array(__CLASS__, "stripPrefix"), $strs);
  }

}
