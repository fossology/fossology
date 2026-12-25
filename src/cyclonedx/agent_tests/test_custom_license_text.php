<?php
/*
 SPDX-FileCopyrightText: © 2026 Payal Tatawat <payaltatawat2006@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @file
 * @brief Regression tests for CycloneDX custom license text (reportinfo) naming and lookup
 */

$vendorAutoload = __DIR__ . '/../../vendor/autoload.php';
if (file_exists($vendorAutoload)) {
  require_once $vendorAutoload;
} elseif (file_exists('/usr/local/share/fossology/vendor/autoload.php')) {
  require_once '/usr/local/share/fossology/vendor/autoload.php';
} else {
  echo "SKIP: vendor/autoload.php not found\n";
  exit(0);
}

$agentFile = __DIR__ . '/../agent/cyclonedx.php';
$code = file_get_contents($agentFile);
// Load class definition without connecting to the scheduler daemon.
$code = preg_replace('/include_once\(__DIR__ \. "\/(version|reportgenerator)\.php"\);/', '', $code);
$code = preg_replace('/\$agent\s*=\s*new CycloneDXAgent\(\);.*$/s', '', $code);
$tmpFile = tempnam(sys_get_temp_dir(), 'cdx_agent_');
file_put_contents($tmpFile, $code);
require_once $tmpFile;
unlink($tmpFile);

use Fossology\CycloneDX\CycloneDXAgent;
use Fossology\Lib\Data\License;
use Fossology\Lib\Data\LicenseRef;

$ref = new ReflectionClass(CycloneDXAgent::class);
$agent = $ref->newInstanceWithoutConstructor();
$method = $ref->getMethod('getLicenseDataForCycloneDX');
$method->setAccessible(true);

$passed = 0;
$failed = 0;

function assert_cdx($name, $condition, $detail = '')
{
  global $passed, $failed;
  if ($condition) {
    echo "  PASS: $name\n";
    $passed++;
  } else {
    echo "  FAIL: $name" . ($detail ? " -- $detail" : "") . "\n";
    $failed++;
  }
}

echo "\n=== CycloneDX Custom License Text (reportinfo) Tests ===\n\n";

$customA = "Custom Apache-2.0 rider A";
$customB = "Custom Apache-2.0 rider B";
$md5A = md5($customA);
$md5B = md5($customB);
$defaultText = "Default Apache-2.0 text";
$expectedNameA = LicenseRef::convertToSpdxId('Apache-2.0-' . $md5A, '');
$expectedNameB = LicenseRef::convertToSpdxId('Apache-2.0-' . $md5B, '');

$rawLic = new License(42, 'Apache-2.0', 'Apache License 2.0', 0, $defaultText,
  'https://www.apache.org/licenses/LICENSE-2.0', 0, 'Apache-2.0');
$fileCustomLicA = new License(42, $expectedNameA, 'Apache License 2.0', 0, $customA,
  'https://www.apache.org/licenses/LICENSE-2.0', 0, 'Apache-2.0');
$fileCustomLicB = new License(42, $expectedNameB, 'Apache License 2.0', 0, $customB,
  'https://www.apache.org/licenses/LICENSE-2.0', 0, 'Apache-2.0');

$customLicenseTexts = [42 => $customA];

// Case 1: Explicit main license (integer license id)
$c1 = $method->invoke($agent, $rawLic, 42, $customLicenseTexts, false, true);
assert_cdx('Case 1: main license uses LicenseRef-fossology-<short>-<md5>',
  ($c1['name'] ?? '') === $expectedNameA, 'got ' . ($c1['name'] ?? 'NONE'));
assert_cdx('Case 1: main license includes custom text',
  base64_decode($c1['textContent'] ?? '') === $customA);

// Case 2: File clearing with same reportinfo (string "<rf_pk>-<md5>", isCustomText=true)
$c2 = $method->invoke($agent, $fileCustomLicA, '42-' . $md5A, $customLicenseTexts, true, true);
assert_cdx('Case 2: file custom license matches main component name exactly',
  ($c2['name'] ?? '') === $c1['name'], 'got ' . ($c2['name'] ?? 'NONE'));
assert_cdx('Case 2: file custom license does not double-wrap LicenseRef or md5',
  substr_count($c2['name'] ?? '', 'LicenseRef-') === 1 &&
  substr_count($c2['name'] ?? '', $md5A) === 1);
assert_cdx('Case 2: file custom license keeps its text',
  base64_decode($c2['textContent'] ?? '') === $customA);

// Case 3: File entry WITHOUT custom reportinfo must NOT pick up another file's reportinfo via rf_pk
$c3 = $method->invoke($agent, $rawLic, '42-' . md5($defaultText), $customLicenseTexts, false, true);
assert_cdx('Case 3: non-custom file entry keeps SPDX id (does not pick up rf_pk override)',
  ($c3['id'] ?? '') === 'Apache-2.0' && !isset($c3['name']),
  'got name=' . ($c3['name'] ?? 'NONE') . ' id=' . ($c3['id'] ?? 'NONE'));
assert_cdx('Case 3: non-custom file entry keeps default license text',
  base64_decode($c3['textContent'] ?? '') === $defaultText);

// Case 4: File clearing with a DIFFERENT reportinfo keeps its own text and name
$c4 = $method->invoke($agent, $fileCustomLicB, '42-' . $md5B, $customLicenseTexts, true, true);
assert_cdx('Case 4: distinct file reportinfo keeps its own name',
  ($c4['name'] ?? '') === $expectedNameB, 'got ' . ($c4['name'] ?? 'NONE'));
assert_cdx('Case 4: distinct file reportinfo keeps its own text',
  base64_decode($c4['textContent'] ?? '') === $customB);

// Case 5: License with NO entry in customLicenseTexts emits SPDX id and default text
$c5 = $method->invoke($agent, $rawLic, '42-' . md5($defaultText), [], false, true);
assert_cdx('Case 5: unmodified license emits SPDX id',
  ($c5['id'] ?? '') === 'Apache-2.0' && !isset($c5['name']));
assert_cdx('Case 5: unmodified license keeps default text',
  base64_decode($c5['textContent'] ?? '') === $defaultText);

// Case 6: Projected license id differs from explicit integer main license key
$projectedLic = new License(99, 'Apache-2.0', 'Apache License 2.0', 0, $defaultText,
  'https://www.apache.org/licenses/LICENSE-2.0', 0, 'Apache-2.0');
$c6 = $method->invoke($agent, $projectedLic, 42, $customLicenseTexts, false, true);
assert_cdx('Case 6: explicit integer key still matches when projected id differs',
  ($c6['name'] ?? '') === $expectedNameA && base64_decode($c6['textContent'] ?? '') === $customA);

// Case 7: Explicit main license passed as numeric string from DB (e.g. "42")
$c7 = $method->invoke($agent, $rawLic, '42', $customLicenseTexts, false, true);
assert_cdx('Case 7: string DB id matches customLicenseTexts and emits LicenseRef-fossology-<short>-<md5>',
  ($c7['name'] ?? '') === $expectedNameA && !isset($c7['id']),
  'got name=' . ($c7['name'] ?? 'NONE') . ' id=' . ($c7['id'] ?? 'NONE'));
assert_cdx('Case 7: string DB id includes custom reportinfo text',
  base64_decode($c7['textContent'] ?? '') === $customA);

echo "\n=== Results ===\n";
echo "Passed: $passed | Failed: $failed\n";
exit($failed > 0 ? 1 : 0);
