<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Srac\Test\Unit;

use Fossology\Srac\SracAgent;
use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/../../agent/SracAgent.php';

class SracAgentTest extends TestCase
{
  private function options()
  {
    return [
      'sbom' => __DIR__ . '/../fixtures/valid-spdx.json',
      'srac' => __DIR__ . '/../fixtures/valid-srac.json',
    ];
  }

  public function testUnsupportedFormatFails()
  {
    $this->expectException(\InvalidArgumentException::class);
    (new SracAgent())->runStandalone($this->options() + ['format' => 'xml']);
  }

  public function testDocumentedTxtFormatProducesText()
  {
    list($exitCode, $content) = (new SracAgent())->runStandalone($this->options() + ['format' => 'txt']);
    $this->assertSame(0, $exitCode);
    $this->assertStringContainsString('FOSSOLOGY SRAC CORRELATION AUDIT REPORT', $content);
  }

  public function testOutputWriteFailureIsReported()
  {
    $this->expectException(\RuntimeException::class);
    $this->expectExceptionMessage('Cannot write complete report');
    (new SracAgent())->runStandalone($this->options() + ['output' => __DIR__]);
  }

  public function testOutputDirectoryFailureIsReported()
  {
    $this->expectException(\RuntimeException::class);
    $this->expectExceptionMessage('Cannot create report directory');
    (new SracAgent())->runStandalone($this->options() + ['output' => __FILE__ . '/nested/report.json']);
  }
}
