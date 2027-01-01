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

  /**
   * Pick a hash algorithm that both the uploaded file and the report entry
   * have, so the two can be compared.
   * @param array $pfile   File data with md5, sha1 and sha256 keys
   * @param array $hashMap Hashes from the report, keyed by algorithm
   * @return string|null Algorithm to compare, null if there is none in common
   */
  public static function getCommonHashAlgo($pfile, $hashMap)
  {
    foreach (array('sha1', 'sha256', 'md5') as $algo) {
      if (!empty($pfile[$algo]) && !empty($hashMap[$algo])) {
        return $algo;
      }
    }
    return null;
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
