<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Spdx\Test;

use Fossology\Lib\Data\License;
use Fossology\Lib\Data\Report\SpdxLicenseInfo;
use Fossology\Spdx\SpdxAgent;
use PHPUnit\Framework\TestCase;
use ReflectionClass;
use ReflectionMethod;
use ReflectionProperty;

require_once __DIR__ . '/../../../vendor/autoload.php';
if (!class_exists(SpdxAgent::class, false)) {
  $agentSource = file_get_contents(__DIR__ . '/../../agent/spdx.php');
  $runnerPos = strpos($agentSource, '$agent = new SpdxAgent();');
  if ($runnerPos === false) {
    // Loading the whole file would start the agent's scheduler loop.
    throw new \RuntimeException('Cannot find the agent runner in spdx.php');
  }
  $classSource = substr($agentSource, 0, $runnerPos);
  $classSource = str_replace('__DIR__',
    var_export(realpath(__DIR__ . '/../../agent'), true), $classSource);
  // version.php is generated at build time and services.php needs the
  // scheduler container, neither is needed for the unit test.
  $classSource = preg_replace(
    '/include_once\([^)]*\/(version|services)\.php"\);/', '', $classSource);
  // tempnam() creates a new file only we can read, so no one can swap it.
  $tmpAgentFile = tempnam(sys_get_temp_dir(), 'spdx_agent_');
  if ($tmpAgentFile === false ||
      file_put_contents($tmpAgentFile, $classSource) === false) {
    throw new \RuntimeException('Cannot write the SpdxAgent class to a temporary file');
  }
  try {
    require_once $tmpAgentFile;
  } finally {
    unlink($tmpAgentFile);
  }
}

/**
 * @brief Unit tests for SpdxAgent::deduplicateLicenseList()
 */
class SpdxAgentDeduplicateTest extends TestCase
{
  /** @var SpdxAgent */
  private $agent;

  /** @var ReflectionProperty */
  private $licensesProperty;

  /** @var ReflectionMethod */
  private $deduplicateMethod;

  protected function setUp(): void
  {
    $agentClass = new ReflectionClass(SpdxAgent::class);
    $this->agent = $agentClass->newInstanceWithoutConstructor();
    $this->licensesProperty = $agentClass->getProperty('licensesInDocument');
    $this->licensesProperty->setAccessible(true);
    $this->deduplicateMethod = $agentClass->getMethod('deduplicateLicenseList');
    $this->deduplicateMethod->setAccessible(true);
  }

  private function addLicense($id, $shortName, $text, $spdxId = 'Apache-2.0')
  {
    $licenses = $this->licensesProperty->getValue($this->agent);
    $licenses[$id . '-' . md5($text)] = (new SpdxLicenseInfo())
      ->setLicenseObj(new License($id, $shortName, $shortName, 0, $text,
        '', '', $spdxId));
    $this->licensesProperty->setValue($this->agent, $licenses);
  }

  private function shortNames()
  {
    $names = [];
    foreach ($this->licensesProperty->getValue($this->agent) as $info) {
      $names[] = $info->getLicenseObj()->getShortName();
    }
    sort($names);
    return $names;
  }

  private function deduplicate()
  {
    $this->deduplicateMethod->invoke($this->agent);
  }

  /**
   * @test
   * Report generation calls deduplicateLicenseList() once while rendering
   * file references and again before the document section. The extracted
   * license id must not change between the two calls.
   */
  public function testDeduplicateIsIdempotent()
  {
    $this->addLicense(1, 'Apache-2.0', 'apache text one');
    $this->addLicense(2, 'Apache2', 'apache text two');

    $this->deduplicate();
    $expected = ['Apache-2.0',
      'LicenseRef-Apache2-' . md5('apache text two')];
    $this->assertSame($expected, $this->shortNames());

    $this->deduplicate();
    $this->deduplicate();
    $this->assertSame($expected, $this->shortNames());
  }

  /**
   * @test
   * Renamed duplicate can sort before the canonical license on the next
   * call. Neither name may change then.
   */
  public function testDeduplicateStableWhenOrderFlips()
  {
    $this->addLicense(1, 'MApache', 'apache text one');
    $this->addLicense(2, 'ZApache', 'apache text two');

    $this->deduplicate();
    $expected = ['LicenseRef-ZApache-' . md5('apache text two'), 'MApache'];
    $this->assertSame($expected, $this->shortNames());

    $this->deduplicate();
    $this->assertSame($expected, $this->shortNames());
  }

  /**
   * @test
   * A license added by an additional upload after the first call is
   * renamed once and earlier names stay unchanged.
   */
  public function testDeduplicateAdditionalUploadLicense()
  {
    $this->addLicense(1, 'Apache-2.0', 'apache text one');
    $this->addLicense(2, 'Apache2', 'apache text two');
    $this->deduplicate();

    $this->addLicense(3, 'Apache2New', 'apache text three');
    $this->deduplicate();
    $expected = ['Apache-2.0',
      'LicenseRef-Apache2-' . md5('apache text two'),
      'LicenseRef-Apache2New-' . md5('apache text three')];
    $this->assertSame($expected, $this->shortNames());

    $this->deduplicate();
    $this->assertSame($expected, $this->shortNames());
  }

  /**
   * @test
   * License rendered alone in the first upload keeps its name when a
   * duplicate arrives with an additional upload and sorts before it.
   */
  public function testDeduplicateSingletonThenAdditionalUpload()
  {
    $this->addLicense(2, 'Apache2', 'apache text two');
    $this->deduplicate();
    $this->assertSame(['Apache2'], $this->shortNames());

    $this->addLicense(1, 'Apache-2.0', 'apache text one');
    $this->deduplicate();
    $expected = ['Apache2',
      'LicenseRef-Apache-2.0-' . md5('apache text one')];
    $this->assertSame($expected, $this->shortNames());

    $this->deduplicate();
    $this->assertSame($expected, $this->shortNames());
  }
}
