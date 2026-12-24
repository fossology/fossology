<?php
/*
 SPDX-FileCopyrightText: © 2011 Hewlett-Packard Development Company, L.P.

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * \file test_common_auth.php
 * \brief unit tests for common-auth.php
 */

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Test\TestPgDb;

require_once(dirname(__FILE__) . '/../common-auth.php');

/**
 * @backupGlobals disabled
 * \class test_common_auth
 */
class test_common_auth extends \PHPUnit\Framework\TestCase
{
  /** @var TestPgDb|null */
  private $testDb = null;

  /* initialization */
  protected function setUp() : void
  {
  }

  /**
   * \brief test for siteminder_check()
   */
  function test_siteminder_check()
  {
    $_SERVER['HTTP_SMUNIVERSALID'] = null;
    $result = siteminder_check();
    $this->assertEquals("-1", $result );
    $_SERVER['HTTP_SMUNIVERSALID'] = "Test Siteminder";
    $result = siteminder_check();
    $this->assertEquals("Test Siteminder", $result);
  }

  /**
   * \brief clean the env
   */
  protected function tearDown() : void
  {
    if ($this->testDb !== null) {
      $this->testDb->fullDestruct();
      $this->testDb = null;
    }
  }

  /**
   * @brief Test for generate_password_policy()
   * @test
   * -# Setup SYSCONFIG
   * -# Enable all policy settings
   * -# Call generate_password_policy() and match expected regex
   */
  function test_generate_password_policy_all()
  {
    global $SysConf;
    $SysConf = [];
    $SysConf['SYSCONFIG'] = [];
    $SysConf['SYSCONFIG']['PasswdPolicy'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyMinChar'] = 8;
    $SysConf['SYSCONFIG']['PasswdPolicyMaxChar'] = 16;
    $SysConf['SYSCONFIG']['PasswdPolicyLower'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyUpper'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyDigit'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicySpecial'] = '#%@^!*()';
    $expected = '(?=.*[a-z])(?=.*[A-Z])(?=.*\\d)(?=.*[#%@^!*()])[a-zA-Z\\d#%@^!*()]{8,16}';
    $actual = generate_password_policy();
    $this->assertEquals($expected, $actual);
  }

  /**
   * @brief Test for generate_password_policy() when policy is disabled
   * @test
   * -# Setup SYSCONFIG
   * -# Enable all policy settings
   * -# Disable password policy
   * -# generate_password_policy() should return regex to match all
   */
  function test_generate_password_policy_disable()
  {
    global $SysConf;
    $SysConf = [];
    $SysConf['SYSCONFIG'] = [];
    $SysConf['SYSCONFIG']['PasswdPolicy'] = 'false';
    $SysConf['SYSCONFIG']['PasswdPolicyMinChar'] = 8;
    $SysConf['SYSCONFIG']['PasswdPolicyMaxChar'] = 16;
    $SysConf['SYSCONFIG']['PasswdPolicyLower'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyUpper'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyDigit'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicySpecial'] = '#%@^!*()';
    $expected = '.*';
    $actual = generate_password_policy();
    $this->assertEquals($expected, $actual);
  }

  /**
   * @brief Test for generate_password_policy() when no minimum limit is set
   * @test
   * -# Setup SYSCONFIG
   * -# Enable all policy settings
   * -# Set min limit to empty
   * -# Call generate_password_policy() and match expected regex with min limit
   *    as 0
   */
  function test_generate_password_policy_no_min()
  {
    global $SysConf;
    $SysConf = [];
    $SysConf['SYSCONFIG'] = [];
    $SysConf['SYSCONFIG']['PasswdPolicy'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyMinChar'] = '';
    $SysConf['SYSCONFIG']['PasswdPolicyMaxChar'] = 16;
    $SysConf['SYSCONFIG']['PasswdPolicyLower'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyUpper'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyDigit'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicySpecial'] = '#%@^!*()';
    $expected = '(?=.*[a-z])(?=.*[A-Z])(?=.*\\d)(?=.*[#%@^!*()])[a-zA-Z\\d#%@^!*()]{0,16}';
    $actual = generate_password_policy();
    $this->assertEquals($expected, $actual);
  }

  /**
   * @brief Test for generate_password_policy() when no max limit is set
   * @test
   * -# Setup SYSCONFIG
   * -# Enable all policy settings
   * -# Set max limit as empty
   * -# Call generate_password_policy() and match expected regex without max
   *    limit
   */
  function test_generate_password_policy_no_max()
  {
    global $SysConf;
    $SysConf = [];
    $SysConf['SYSCONFIG'] = [];
    $SysConf['SYSCONFIG']['PasswdPolicy'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyMinChar'] = 2;
    $SysConf['SYSCONFIG']['PasswdPolicyMaxChar'] = '';
    $SysConf['SYSCONFIG']['PasswdPolicyLower'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyUpper'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyDigit'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicySpecial'] = '#%@^!*()';
    $expected = '(?=.*[a-z])(?=.*[A-Z])(?=.*\\d)(?=.*[#%@^!*()])[a-zA-Z\\d#%@^!*()]{2,}';
    $actual = generate_password_policy();
    $this->assertEquals($expected, $actual);
  }

  /**
   * @brief Test for generate_password_policy()
   * @test
   * -# Setup SYSCONFIG
   * -# Enable all policy settings
   * -# Set min and max limits as empty
   * -# Call generate_password_policy() and match expected regex with * limit
   */
  function test_generate_password_policy_no_limit()
  {
    global $SysConf;
    $SysConf = [];
    $SysConf['SYSCONFIG'] = [];
    $SysConf['SYSCONFIG']['PasswdPolicy'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyMinChar'] = '';
    $SysConf['SYSCONFIG']['PasswdPolicyMaxChar'] = '';
    $SysConf['SYSCONFIG']['PasswdPolicyLower'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyUpper'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyDigit'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicySpecial'] = '#%@^!*()';
    $expected = '(?=.*[a-z])(?=.*[A-Z])(?=.*\\d)(?=.*[#%@^!*()])[a-zA-Z\\d#%@^!*()]*';
    $actual = generate_password_policy();
    $this->assertEquals($expected, $actual);
  }

  /**
   * @brief Test for generate_password_policy()
   * @test
   * -# Setup SYSCONFIG
   * -# Enable all policy settings
   * -# Set special characters as empty
   * -# Call generate_password_policy() and match expected regex to accept any
   *    special character
   */
  function test_generate_password_policy_no_special()
  {
    global $SysConf;
    $SysConf = [];
    $SysConf['SYSCONFIG'] = [];
    $SysConf['SYSCONFIG']['PasswdPolicy'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyMinChar'] = '8';
    $SysConf['SYSCONFIG']['PasswdPolicyMaxChar'] = '16';
    $SysConf['SYSCONFIG']['PasswdPolicyLower'] = 'false';
    $SysConf['SYSCONFIG']['PasswdPolicyUpper'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicyDigit'] = 'true';
    $SysConf['SYSCONFIG']['PasswdPolicySpecial'] = '';
    $expected = '(?=.*[A-Z])(?=.*\\d).{8,16}';
    $actual = generate_password_policy();
    $this->assertEquals($expected, $actual);
  }

  /**
   * \brief Prepare tables for read_permission() tests
   */
  private function setUpReadPermissionDb()
  {
    $this->testDb = new TestPgDb("fosslibtest");
    $this->testDb->createPlainTables(array(
      'users',
      'groups',
      'group_user_member',
      'upload',
      'perm_upload'
    ));
    return $this->testDb->getDbManager();
  }

  /**
   * \brief test read_permission() for owner, admin, group, public, and denied users
   */
  function test_read_permission()
  {
    $dbManager = $this->setUpReadPermissionDb();

    $dbManager->insertTableRow('groups', array('group_pk' => 1, 'group_name' => 'fossy'));
    $dbManager->insertTableRow('groups', array('group_pk' => 2, 'group_name' => 'other'));
    $dbManager->insertTableRow('groups', array('group_pk' => 3, 'group_name' => 'blocked'));

    $dbManager->insertTableRow('users', array(
      'user_pk' => 1, 'user_name' => 'admin', 'user_perm' => Auth::PERM_ADMIN
    ));
    $dbManager->insertTableRow('users', array(
      'user_pk' => 2, 'user_name' => 'owner', 'user_perm' => Auth::PERM_WRITE
    ));
    $dbManager->insertTableRow('users', array(
      'user_pk' => 3, 'user_name' => 'reader', 'user_perm' => Auth::PERM_READ
    ));
    $dbManager->insertTableRow('users', array(
      'user_pk' => 4, 'user_name' => 'outsider', 'user_perm' => Auth::PERM_READ
    ));
    $dbManager->insertTableRow('users', array(
      'user_pk' => 5, 'user_name' => 'noperm', 'user_perm' => Auth::PERM_NONE
    ));

    $dbManager->insertTableRow('group_user_member', array(
      'group_user_member_pk' => 1, 'group_fk' => 1, 'user_fk' => 3, 'group_perm' => 0
    ));
    $dbManager->insertTableRow('group_user_member', array(
      'group_user_member_pk' => 2, 'group_fk' => 3, 'user_fk' => 4, 'group_perm' => 0
    ));
    $dbManager->insertTableRow('group_user_member', array(
      'group_user_member_pk' => 3, 'group_fk' => 1, 'user_fk' => 5, 'group_perm' => 0
    ));

    $dbManager->insertTableRow('upload', array(
      'upload_pk' => 10, 'upload_filename' => 'private.zip',
      'user_fk' => 2, 'upload_mode' => 104, 'public_perm' => Auth::PERM_NONE
    ));
    $dbManager->insertTableRow('upload', array(
      'upload_pk' => 11, 'upload_filename' => 'public.zip',
      'user_fk' => 2, 'upload_mode' => 104, 'public_perm' => Auth::PERM_READ
    ));

    $dbManager->insertTableRow('perm_upload', array(
      'perm_upload_pk' => 1, 'perm' => Auth::PERM_READ, 'upload_fk' => 10, 'group_fk' => 1
    ));
    $dbManager->insertTableRow('perm_upload', array(
      'perm_upload_pk' => 2, 'perm' => Auth::PERM_NONE, 'upload_fk' => 10, 'group_fk' => 3
    ));

    $this->assertEquals(1, read_permission(10, 'admin'));
    $this->assertEquals(1, read_permission(10, 'owner'));
    $this->assertEquals(1, read_permission(10, 'reader'));
    $this->assertEquals(0, read_permission(10, 'outsider'));
    $this->assertEquals(0, read_permission(10, 'noperm'));
    $this->assertEquals(0, read_permission(10, 'missing_user'));

    $this->assertEquals(1, read_permission(11, 'outsider'));
    $this->assertEquals(0, read_permission(11, 'noperm'));
    $this->assertEquals(0, read_permission(999, 'reader'));
  }
}
