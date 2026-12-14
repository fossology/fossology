<?php
/*
 SPDX-FileCopyrightText: © 2026 Utkarsh Sharma <utkarsh4.sharma005@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Util;

use PHPUnit\Framework\TestCase;

class PurlOperationsTest extends TestCase
{
  public function testFromStringKeepsColonInVersion()
  {
    $purl = PurlOperations::fromString(
      "pkg:deb/debian/libpcre3@2:8.39-13?arch=amd64");
    $this->assertSame("pkg", $purl["scheme"]);
    $this->assertSame("deb", $purl["type"]);
    $this->assertSame("debian", $purl["namespace"]);
    $this->assertSame("libpcre3", $purl["name"]);
    $this->assertSame("2:8.39-13", $purl["version"]);
    $this->assertSame(["arch" => "amd64"], $purl["qualifiers"]);
  }

  public function testFromStringKeepsEqualsSignInQualifierValue()
  {
    $purl = PurlOperations::fromString(
      "pkg:generic/openssl@1.1.10g?download_url=https://example.com/get%3Fid=42");
    $this->assertSame("https://example.com/get?id=42",
      $purl["qualifiers"]["download_url"]);
  }

  public function testFromStringParsesScopedNpmPackageWithVersion()
  {
    $purl = PurlOperations::fromString("pkg:npm/@angular/core@12.0.0");
    $this->assertSame("@angular", $purl["namespace"]);
    $this->assertSame("core", $purl["name"]);
    $this->assertSame("12.0.0", $purl["version"]);
  }

  public function testFromStringParsesScopedNpmPackageWithoutVersion()
  {
    $purl = PurlOperations::fromString("pkg:npm/@angular/core");
    $this->assertSame("@angular", $purl["namespace"]);
    $this->assertSame("core", $purl["name"]);
    $this->assertNull($purl["version"]);
  }

  public function testFromStringKeepsZeroQualifierValue()
  {
    $purl = PurlOperations::fromString("pkg:generic/openssl@1.1.1?flag=0");
    $this->assertSame(["flag" => "0"], $purl["qualifiers"]);
  }
}
