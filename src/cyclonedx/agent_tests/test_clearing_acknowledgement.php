<?php
/*
 SPDX-FileCopyrightText: © 2026 Subha Prasana parida <paridasubhaprasana@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
 */

/**
 * @file
 * @brief Unit tests for the CycloneDX clearing acknowledgement decision
 */

namespace {

  require_once __DIR__ . '/../../lib/php/Data/Report/FileNode.php';
  require_once __DIR__ . '/../../lib/php/Report/ReportUtils.php';

  use Fossology\Lib\Data\Report\FileNode;
  use Fossology\Lib\Report\ReportUtils;

  $passed = 0;
  $failed = 0;

  function assert_test($name, $condition, $detail = '')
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

  // Build a FileNode the way the report model does.
  function file_node(bool $cleared, array $concluded, array $scanners): FileNode
  {
    $node = new FileNode();
    $node->setIsCleared($cleared);
    foreach ($concluded as $license) {
      $node->addConcludedLicense($license);
    }
    foreach ($scanners as $scanner) {
      $node->addScanner($scanner);
    }
    return $node;
  }

  echo "\n=== CycloneDX clearing acknowledgement tests (issue #4132) ===\n\n";

  echo "Test 1: licensesToReport() - cleared file with concluded licenses\n";
  [$ids, $concluded] = ReportUtils::licensesToReport(file_node(true, ['MIT'], ['MIT']));
  assert_test('returns the concluded licenses', $ids === ['MIT']);
  assert_test('marks them concluded', $concluded === true);

  echo "\nTest 2: licensesToReport() - \"To be discussed\" file is not cleared\n";
  // A TBD decision still stores concluded licenses, but the file is not cleared.
  [$ids, $concluded] = ReportUtils::licensesToReport(file_node(false, ['BSD-3-Clause'], ['BSD-3-Clause']));
  assert_test('falls back to the scanner findings', $ids === ['BSD-3-Clause']);
  assert_test('does not mark them concluded', $concluded === false);

  echo "\nTest 3: licensesToReport() - temporary (WIP) decision is not cleared\n";
  [$ids, $concluded] = ReportUtils::licensesToReport(file_node(false, ['GPL-2.0-only'], ['GPL-2.0-only']));
  assert_test('falls back to the scanner findings', $ids === ['GPL-2.0-only']);
  assert_test('does not mark them concluded', $concluded === false);

  echo "\nTest 4: licensesToReport() - undecided file\n";
  [$ids, $concluded] = ReportUtils::licensesToReport(file_node(false, [], ['ISC']));
  assert_test('returns the scanner findings', $ids === ['ISC']);
  assert_test('marks them declared', $concluded === false);

  echo "\nTest 5: licensesToReport() - cleared file without concluded licenses\n";
  [$ids, $concluded] = ReportUtils::licensesToReport(file_node(true, [], ['Apache-2.0']));
  assert_test('returns the scanner findings', $ids === ['Apache-2.0']);
  assert_test('marks them declared', $concluded === false);

  echo "\nTest 6: concludedLicensesOfClearedFiles() - only cleared files count\n";
  $files = [
    'tbd' => file_node(false, ['BSD-3-Clause'], ['BSD-3-Clause']),
    'id' => file_node(true, ['MIT'], ['MIT']),
    'undecided' => file_node(false, [], ['ISC']),
  ];
  $concludedSet = ReportUtils::concludedLicensesOfClearedFiles($files);
  assert_test('includes the license concluded by the cleared file', isset($concludedSet['MIT']));
  assert_test('excludes the license only on the TBD file', !isset($concludedSet['BSD-3-Clause']));
  assert_test('excludes scanner-only licenses', !isset($concludedSet['ISC']));

  echo "\nTest 7: concludedLicensesOfClearedFiles() - empty input\n";
  assert_test('returns an empty set', ReportUtils::concludedLicensesOfClearedFiles([]) === []);

  echo "\nTest 8: package acknowledgement for the issue scenario\n";
  // Reproduce the agent package-level acknowledgement using the helpers.
  $concludedSet = ReportUtils::concludedLicensesOfClearedFiles($files);
  $packageAcknowledgement = [];
  foreach ($files as $node) {
    [$ids, ] = ReportUtils::licensesToReport($node);
    foreach ($ids as $id) {
      if (!isset($packageAcknowledgement[$id])) {
        $packageAcknowledgement[$id] = isset($concludedSet[$id]) ? 'concluded' : 'declared';
      }
    }
  }
  assert_test('MIT is concluded', ($packageAcknowledgement['MIT'] ?? '') === 'concluded');
  assert_test('BSD-3-Clause is declared, not concluded', ($packageAcknowledgement['BSD-3-Clause'] ?? '') === 'declared');
  assert_test('ISC is declared', ($packageAcknowledgement['ISC'] ?? '') === 'declared');

  echo "\nTest 9: a cleared file is not downgraded by an earlier open decision\n";
  // A license concluded on a cleared file must stay concluded even when a
  // non-cleared file that reports it comes first.
  $ordered = [
    'edited' => file_node(false, ['MIT'], ['MIT']),
    'identified' => file_node(true, ['MIT'], ['MIT']),
  ];
  $set = ReportUtils::concludedLicensesOfClearedFiles($ordered);
  assert_test('MIT stays concluded', isset($set['MIT']));

  echo "\n=== Results ===\n";
  echo "Passed: $passed | Failed: $failed\n";

  if ($failed > 0) {
    echo "\nSome tests FAILED!\n";
    exit(1);
  } else {
    echo "\nAll tests passed!\n";
    exit(0);
  }

} // end namespace
