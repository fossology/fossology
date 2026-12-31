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
  $classSource = str_replace('include_once(__DIR__ . "/version.php");', '', $classSource);
  $classSource = str_replace('include_once(__DIR__ . "/services.php");', '', $classSource);
  $classSource = str_replace('__DIR__', var_export(realpath(__DIR__ . '/../../agent'), true), $classSource);
  // tempnam() creates a new file only we can read, so no one can swap it.
  $tmpAgentFile = tempnam(sys_get_temp_dir(), 'spdx_agent_');
  if ($tmpAgentFile === false || file_put_contents($tmpAgentFile, $classSource) === false) {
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

  protected function setUp(): void
  {
    $ref = new ReflectionClass(SpdxAgent::class);
    $this->agent = $ref->newInstanceWithoutConstructor();
  }

  private function setLicensesInDocument(array $licenses): void
  {
    $prop = new ReflectionProperty(SpdxAgent::class, 'licensesInDocument');
    $prop->setAccessible(true);
    $prop->setValue($this->agent, $licenses);
  }

  private function getLicensesInDocument(): array
  {
    $prop = new ReflectionProperty(SpdxAgent::class, 'licensesInDocument');
    $prop->setAccessible(true);
    return $prop->getValue($this->agent);
  }

  private function invokeDeduplicateLicenseList(): void
  {
    $method = new ReflectionMethod(SpdxAgent::class, 'deduplicateLicenseList');
    $method->setAccessible(true);
    $method->invoke($this->agent);
  }

  private function makeLicenseInfo(int $id, string $shortName, string $text, string $spdxId, bool $customText = false): SpdxLicenseInfo
  {
    $license = new License($id, $shortName, $shortName, 0, $text, '', 0, $spdxId);
    return (new SpdxLicenseInfo())
      ->setLicenseObj($license)
      ->setCustomText($customText)
      ->setListedLicense(!$customText);
  }

  public function testDeduplicateLicenseListIsIdempotent(): void
  {
    $textA = 'Apache 2.0 text A';
    $textB = 'Apache 2.0 text B';
    $keyA = '1-' . md5($textA);
    $keyB = '2-' . md5($textB);
    $expectedDuplicateShortName = 'LicenseRef-Apache2-' . md5($textB);

    $this->setLicensesInDocument([
      $keyA => $this->makeLicenseInfo(1, 'Apache-2.0', $textA, 'Apache-2.0'),
      $keyB => $this->makeLicenseInfo(2, 'Apache2', $textB, 'Apache-2.0'),
    ]);

    $this->invokeDeduplicateLicenseList();
    $afterFirst = $this->getLicensesInDocument();
    $this->assertSame('Apache-2.0', $afterFirst[$keyA]->getLicenseObj()->getShortName());
    $this->assertSame($expectedDuplicateShortName, $afterFirst[$keyB]->getLicenseObj()->getShortName());

    $this->invokeDeduplicateLicenseList();
    $afterSecond = $this->getLicensesInDocument();
    $this->assertSame('Apache-2.0', $afterSecond[$keyA]->getLicenseObj()->getShortName());
    $this->assertSame($expectedDuplicateShortName, $afterSecond[$keyB]->getLicenseObj()->getShortName());

    $this->invokeDeduplicateLicenseList();
    $afterThird = $this->getLicensesInDocument();
    $this->assertSame('Apache-2.0', $afterThird[$keyA]->getLicenseObj()->getShortName());
    $this->assertSame($expectedDuplicateShortName, $afterThird[$keyB]->getLicenseObj()->getShortName());
  }

  public function testDeduplicateLicenseListSkipsCustomTextLicenses(): void
  {
    $textA = 'Apache 2.0 standard text';
    $textB = 'Apache 2.0 custom text';
    $keyA = '1-' . md5($textA);
    $keyB = '2-' . md5($textB);

    $this->setLicensesInDocument([
      $keyA => $this->makeLicenseInfo(1, 'Apache-2.0', $textA, 'Apache-2.0', false),
      $keyB => $this->makeLicenseInfo(2, 'Apache2', $textB, 'Apache-2.0', true),
    ]);

    $this->invokeDeduplicateLicenseList();
    $this->invokeDeduplicateLicenseList();

    $result = $this->getLicensesInDocument();
    $this->assertSame('Apache-2.0', $result[$keyA]->getLicenseObj()->getShortName());
    $this->assertSame('Apache2', $result[$keyB]->getLicenseObj()->getShortName());
  }
}
