/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * \file
 * \brief Unit tests for releasing the regex caches
 */
#include <CUnit/CUnit.h>

#include "nomos.h"
#include "licenses.h"
#include "nomos_regex.h"
#include "_autodefs.h"

extern licText_t licText[];

/**
 * \brief A released pattern still matches the same way
 * \test
 * -# Search with a precompiled pattern
 * -# Release all caches
 * -# The pattern is still compiled and gives the same results
 * -# Below the limit, nothing is released
 */
void test_releaseRegexStatesKeepsMatches()
{
  char match[] = "the software shall be used for good not evil";
  char other[] = "the software is provided as is";
  int index = _LT_JSON_GOOD_NOT_EVIL;

  licenseInit();
  CU_ASSERT_EQUAL(licText[index].compiled, 1);
  CU_ASSERT_EQUAL(idxGrep(index, match, REG_ICASE | REG_EXTENDED), 1);
  CU_ASSERT_EQUAL(idxGrep(index, other, REG_ICASE | REG_EXTENDED), 0);

  releaseRegexStatesAbove(0);
  CU_ASSERT_EQUAL(licText[index].compiled, 1);
  CU_ASSERT_EQUAL(idxGrep(index, match, REG_ICASE | REG_EXTENDED), 1);
  CU_ASSERT_EQUAL(idxGrep(index, other, REG_ICASE | REG_EXTENDED), 0);

  releaseRegexStatesAbove((size_t) -1);
  CU_ASSERT_EQUAL(licText[index].compiled, 1);
  CU_ASSERT_EQUAL(idxGrep(index, match, REG_ICASE | REG_EXTENDED), 1);

  licenseRegexFree();
}

CU_TestInfo nomos_regex_testcases[] =
{
  {"Testing a released pattern keeps its matches:", test_releaseRegexStatesKeepsMatches},
  CU_TEST_INFO_NULL
};
