<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors
 SPDX-License-Identifier: GPL-2.0-only
*/

use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/../../../../install/fossinit-common.php';

/**
 * \file test_fossinit_common.php
 * \brief Unit tests for common functions used by fossinit.
 */

/**
 * \class test_fossinit_common
 */
class test_fossinit_common extends TestCase
{
  /** @var string Temporary directory containing Db.conf */
  private $configDirectory;

  /**
   * \brief Create a temporary configuration directory.
   */
  protected function setUp(): void
  {
    $this->configDirectory = sys_get_temp_dir() . '/fossology-fossinit-' . uniqid();
    mkdir($this->configDirectory);
  }

  /**
   * \brief Remove the temporary Db.conf file and directory.
   */
  protected function tearDown(): void
  {
    $configFile = $this->configDirectory . '/Db.conf';
    if (file_exists($configFile)) {
      unlink($configFile);
    }
    rmdir($this->configDirectory);
  }

  /**
   * \brief Test reading a custom database name from Db.conf.
   */
  public function testGetDatabaseNameFromConfig(): void
  {
    file_put_contents(
      $this->configDirectory . '/Db.conf',
      "dbname=custom_fossology;\nhost=localhost;\n"
    );

    $this->assertSame(
      'custom_fossology',
      getDatabaseNameFromConfig($this->configDirectory)
    );
  }

  /**
   * \brief Test that a database name of "0" is preserved.
   */
  public function testGetDatabaseNameFromConfigPreservesZero(): void
  {
    file_put_contents(
      $this->configDirectory . '/Db.conf',
      "dbname=0;\nhost=localhost;\n"
    );

    $this->assertSame(
      '0',
      getDatabaseNameFromConfig($this->configDirectory)
    );
  }

  /**
   * \brief Test that a database name of "null" is preserved.
   */
  public function testGetDatabaseNameFromConfigPreservesNull(): void
  {
    file_put_contents(
      $this->configDirectory . '/Db.conf',
      "dbname=null;\nhost=localhost;\n"
    );

    $this->assertSame(
      'null',
      getDatabaseNameFromConfig($this->configDirectory)
    );
  }

  /**
   * \brief Test fallback to the default database name.
   */
  public function testGetDatabaseNameFromConfigFallsBackToDefault(): void
  {
    file_put_contents(
      $this->configDirectory . '/Db.conf',
      "host=localhost;\n"
    );

    $this->assertSame(
      'fossology',
      getDatabaseNameFromConfig($this->configDirectory)
    );
  }

  /**
   * \brief Test fallback when Db.conf is missing.
   */
  public function testGetDatabaseNameFromConfigFallsBackWhenFileIsMissing(): void
  {
    $this->assertSame(
      'fossology',
      getDatabaseNameFromConfig($this->configDirectory)
    );
  }

  /**
   * \brief Test fallback when Db.conf contains an empty database name.
   */
  public function testGetDatabaseNameFromConfigFallsBackForEmptyName(): void
  {
    file_put_contents(
      $this->configDirectory . '/Db.conf',
      "dbname=;\nhost=localhost;\n"
    );

    $this->assertSame(
      'fossology',
      getDatabaseNameFromConfig($this->configDirectory)
    );
  }

  /**
   * \brief Test that Db.conf is used when -d is not given.
   */
  public function testResolveDatabaseNameWithoutOption(): void
  {
    file_put_contents(
      $this->configDirectory . '/Db.conf',
      "dbname=custom_fossology;\nhost=localhost;\n"
    );

    $this->assertSame(
      'custom_fossology',
      resolveDatabaseName(null, $this->configDirectory)
    );
  }

  /**
   * \brief Test that a -d value matching Db.conf is accepted.
   */
  public function testResolveDatabaseNameWithMatchingOption(): void
  {
    file_put_contents(
      $this->configDirectory . '/Db.conf',
      "dbname=custom_fossology;\nhost=localhost;\n"
    );

    $this->assertSame(
      'custom_fossology',
      resolveDatabaseName('custom_fossology', $this->configDirectory)
    );
  }

  /**
   * \brief Test that a -d value different from Db.conf is rejected.
   */
  public function testResolveDatabaseNameWithMismatchingOption(): void
  {
    file_put_contents(
      $this->configDirectory . '/Db.conf',
      "dbname=custom_fossology;\nhost=localhost;\n"
    );

    $this->assertFalse(
      resolveDatabaseName('other_db', $this->configDirectory)
    );
  }
}
