<?php
/*
 SPDX-FileCopyrightText: © 2026 Utkarsh Sharma <utkarsh4.sharma005@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * \file CommonSysconfigIntegerTest.php
 * \brief Tests for the validation of integer sysconfig variables
 */

use Fossology\Lib\Test\TestPgDb;

/**
 * \class CommonSysconfigIntegerTest
 * \brief Integer sysconfig variables must reject non-numeric values
 */
class CommonSysconfigIntegerTest extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb $testDb */
  private $testDb;

  protected function setUp(): void
  {
    if (!is_callable('pg_connect')) {
      $this->markTestSkipped("php-psql not found");
    }
    $this->testDb = new TestPgDb("sysconfintTest");
    $this->testDb->createPlainTables(['sysconfig'], false);
    $this->testDb->createSequences(['sysconfig_sysconfig_pk_seq'], false);
    $this->testDb->alterTables(['sysconfig'], false);
    Populate_sysconfig();
  }

  protected function tearDown(): void
  {
    if ($this->testDb !== null) {
      $this->testDb->fullDestruct();
      $this->testDb = null;
    }
  }

  public static function provideValues()
  {
    return [
      'digits' => ['100', 1],
      'zero' => ['0', 1],
      'blank' => ['', 1],
      'text' => ['abc', 0],
      'digits with text' => ['10s', 0],
      'negative' => ['-5', 0],
      'decimal' => ['1.5', 0],
      'padded' => [' 5', 0],
    ];
  }

  /**
   * @dataProvider provideValues
   * -# Check which values are accepted by check_integer().
   */
  public function testCheckInteger($value, $expected)
  {
    $this->assertSame($expected, check_integer($value));
  }

  /**
   * -# Check that every integer variable has a validation function which
   *    rejects text, as used by the Configuration Variables page.
   */
  public function testIntegerVariablesRejectText()
  {
    $this->assertIntegerVariablesValidated();
  }

  /**
   * -# Check that rows created before the validator existed get it back from
   *    a repeated Populate_sysconfig() without a schema migration.
   */
  public function testExistingRowsAreUpdated()
  {
    $this->testDb->getDbManager()->queryOnce(
      "UPDATE sysconfig SET validation_function = NULL WHERE vartype = " .
      CONFIG_TYPE_INT);
    Populate_sysconfig();
    $this->assertIntegerVariablesValidated();
  }

  private function assertIntegerVariablesValidated()
  {
    $rows = $this->testDb->getDbManager()->getRows(
      "SELECT variablename, validation_function FROM sysconfig WHERE vartype = $1",
      [CONFIG_TYPE_INT], __METHOD__ . '.getIntegerVariables');
    $this->assertNotEmpty($rows);
    foreach ($rows as $row) {
      $validator = $row['validation_function'];
      $this->assertNotEmpty($validator, $row['variablename'] . " has no validation function");
      $this->assertSame(0, $validator('abc'), $row['variablename']);
      $this->assertSame(1, $validator('25'), $row['variablename']);
    }
  }
}
