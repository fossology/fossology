<?php
/*
 SPDX-FileCopyrightText: © 2026 RAJ ARYAN

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Util;

use PHPUnit\Framework\TestCase;

class DownloadUtilTest extends TestCase
{
  public function testDownloadContentTypeIncludesCharsetParameter()
  {
    $default = DownloadUtil::getDownloadResponse('content', 'export');
    $this->assertSame('text/csv; charset=UTF-8', $default->headers->get('Content-Type'));
    foreach (['text/csv', 'text/json', 'application/json', 'text/x-yaml'] as $type) {
      $response = DownloadUtil::getDownloadResponse('content', 'export', $type);
      $this->assertSame($type . '; charset=UTF-8', $response->headers->get('Content-Type'));
      $this->assertSame('content', $response->getContent());
    }
  }
}
