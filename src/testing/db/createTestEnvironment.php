#!/usr/bin/php
<?php
/*
 SPDX-FileCopyrightText: © 2015 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

$libPhpDir = dirname(dirname(__DIR__)) . "/lib/php/Test";

require_once(__DIR__ . "/TestDbFactory.php");
require_once($libPhpDir."/TestInstaller.php");

$testDbFactory = new TestDbFactory();

$sysConfDir = $testDbFactory->setupTestDb("fosstest" . time());

$testInstaller = new Fossology\Lib\Test\TestInstaller($sysConfDir);
$testInstaller->init();

/**
 * @brief Load a seed file (plain or gzipped SQL, may use COPY) with psql.
 * @param string $sysConfDir Test sysconf with Db.conf
 * @param string $seedFile Path of the seed file
 * @return bool True on success
 */
function loadSeed($sysConfDir, $seedFile)
{
  $conf = array();
  foreach (explode(';', file_get_contents("$sysConfDir/Db.conf")) as $pair) {
    $kv = explode('=', trim($pair), 2);
    if (count($kv) == 2) {
      $conf[trim($kv[0])] = trim($kv[1]);
    }
  }
  $reader = (substr($seedFile, -3) === '.gz') ? 'gunzip -c' : 'cat';
  $cmd = "$reader " . escapeshellarg($seedFile) . " | PGPASSWORD=" .
    escapeshellarg($conf['password'] ?? '') . " psql -X -q -v ON_ERROR_STOP=1" .
    " -h " . escapeshellarg($conf['host'] ?? 'localhost') .
    " -U " . escapeshellarg($conf['user'] ?? 'fossy') .
    " -d " . escapeshellarg($conf['dbname'] ?? '') . " 2>&1 >/dev/null";
  exec("bash -o pipefail -c " . escapeshellarg($cmd), $output, $rc);
  if ($rc != 0) {
    fwrite(STDERR, "Cannot load seed $seedFile:\n" . implode("\n", $output) . "\n");
    return false;
  }
  return true;
}

/**
 * @brief Create all sequences and tables of the core schema, without
 * views and constraints.
 * @param Fossology\Lib\Test\TestPgDb $testPgDb
 */
function createBaseSchema($testPgDb)
{
  $testPgDb->createSequences(array(), true);
  $testPgDb->createPlainTables(array(), true);
  $testPgDb->createInheritedTables(array());
  $testPgDb->alterTables(array(), true);
  $testPgDb->createInheritedTables(array('uploadtree_a'));
}

/* -d dir[,dir]  install agents from these directories
   -f            create the tables of the core schema
   -s file       (repeatable) create the full schema and load the seed file;
                 constraints are added after the seeds, so they are checked */
$opts = getopt("d:fs:", array());
if (array_key_exists("d", $opts)) {
  $srcDir = $opts["d"];
  foreach (explode(",", $srcDir) as $dir) {
    if (!empty($dir)) {
      $testInstaller->install($dir);
    }
  }
}
if (array_key_exists("s", $opts)) {
  require_once($libPhpDir."/TestPgDb.php");
  $testPgDb = new Fossology\Lib\Test\TestPgDb($testDbFactory->getDbName($sysConfDir), $sysConfDir);
  try {
    createBaseSchema($testPgDb);
    foreach ((array) $opts["s"] as $seedFile) {
      if (!loadSeed($sysConfDir, $seedFile)) {
        throw new \RuntimeException("seed $seedFile not loaded");
      }
    }
    $testPgDb->getDbManager()->queryOnce(file_get_contents(__DIR__ . "/sequencesPastRows.sql"));
    $testPgDb->createViews(array(), true);
    $testPgDb->createConstraints(array(), true);
  } catch (\Throwable $e) {
    fwrite(STDERR, "Cannot create the seeded test database: " . $e->getMessage() . "\n");
    $testPgDb->fullDestruct();
    exit(1);
  }
} elseif (array_key_exists("f", $opts)) {
  require_once($libPhpDir."/TestPgDb.php");
  $testPgDb = new Fossology\Lib\Test\TestPgDb($testDbFactory->getDbName($sysConfDir), $sysConfDir);
  createBaseSchema($testPgDb);
}

print $sysConfDir;
