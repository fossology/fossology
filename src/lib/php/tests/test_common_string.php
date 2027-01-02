<?php
/*
 SPDX-FileCopyrightText: © 2026 Neev Rambhia <neev.rambhia20may2008@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * \file test_common_string.php
 * \brief unit tests for common-string.php
 */

require_once(dirname(__FILE__) . '/../common-string.php');

/**
 * \class test_common_string
 */
class test_common_string extends \PHPUnit\Framework\TestCase
{
  public function testConvertToUTF8ZeroString()
  {
    $this->assertSame('0', convertToUTF8('0'));
    $this->assertSame('0', convertToUTF8('0', false));
  }

  public function testConvertToUTF8EmptyAndHtml()
  {
    $this->assertSame('', convertToUTF8(''));
    $this->assertSame('&lt;b&gt;', convertToUTF8('<b>'));
  }
}
