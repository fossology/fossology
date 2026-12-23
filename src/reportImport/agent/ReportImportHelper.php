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
   * Try exact paths with and without a leading "./" or "/" before searching archives.
   * @param string $filename
   * @param array $pfilesPerFileName
   * @return array
   */
  public static function getEntriesForFilename($filename, $pfilesPerFileName)
  {
    if (array_key_exists($filename, $pfilesPerFileName)) {
      return [$pfilesPerFileName[$filename]];
    }

    $relativePath = str_starts_with($filename, './') ? substr($filename, 2) : ltrim($filename, '/');
    if ($relativePath !== $filename && array_key_exists($relativePath, $pfilesPerFileName)) {
      return [$pfilesPerFileName[$relativePath]];
    }

    // Keep the existing minimum length for non-exact matches.
    if (strlen($filename) <= 4) {
      return [];
    }

    // Both "./src/file.c" and "src/file.c" should match "archive/src/file.c".
    $suffix = '/' . $relativePath;
    foreach ($pfilesPerFileName as $path => $pfile) {
      if (str_ends_with($path, $suffix)) {
        return [$pfile];
      }
    }
    return [];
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
