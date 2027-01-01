/*
 SPDX-FileCopyrightText: © 2027 Pranav Kaushik

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * \file
 * \brief Unit tests for SanitizeUfileName(), needs no database
 */
#include <libfocunit.h>
#include "ununpack.h"
#include "ununpack_globals.h"

static void check(const char *Input, const char *Expected)
{
  char Name[256];

  snprintf(Name, sizeof(Name), "%s", Input);
  SanitizeUfileName(Name);
  CU_ASSERT_STRING_EQUAL(Name, Expected);
}

/**
 * \brief Valid names must not change, whatever the language
 */
static void testKeepsValidNames()
{
  check("", "");
  check("plain file-1.0.tar.gz", "plain file-1.0.tar.gz");
  check("größe.txt", "größe.txt");
  check("한국어.tgz", "한국어.tgz");
  check("日本.c", "日本.c");
  check("दस्तावेज़", "दस्तावेज़");
  check("👩‍💻.txt", "👩‍💻.txt");
}

/**
 * \brief Slashes and control characters are replaced
 */
static void testReplacesSlashAndControl()
{
  check("a/b\\c", "a~b~c");
  check("a\nb\tc\x7f", "a~b~c~");
  check("a\xc2\x85" "b", "a~~b"); /* U+0085, a two byte control character */
}

/**
 * \brief Bytes which are not UTF-8 are replaced, the rest is kept
 */
static void testReplacesInvalidUtf8()
{
  check("latin\xe9.txt", "latin~.txt");           /* ISO-8859-1 */
  check("cut\xe3\x81", "cut~~");                  /* incomplete character */
  check("\xc0\xaf", "~~");                        /* overlong slash */
  check("\xed\xa0\x80", "~~~");                   /* surrogate */
  check("日\xff本\xfe", "日~本~");                /* mixed with valid text */
}

static CU_TestInfo SanitizeUfileName_testcases[] =
{
  {"keeps valid names", testKeepsValidNames},
  {"replaces slashes and control characters", testReplacesSlashAndControl},
  {"replaces invalid UTF-8", testReplacesInvalidUtf8},
  CU_TEST_INFO_NULL
};

static CU_SuiteInfo suites[] =
{
  {"SanitizeUfileName", NULL, NULL, NULL, NULL, SanitizeUfileName_testcases},
  CU_SUITE_INFO_NULL
};

int main(int argc, char **argv)
{
  return focunit_main(argc, argv, "ununpack_SanitizeUfileName", suites);
}
