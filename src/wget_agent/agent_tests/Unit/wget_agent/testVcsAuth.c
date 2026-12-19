/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

#include <CUnit/CUnit.h>
#include "wget_agent.h"
#include "utility.h"

/**
 * \file
 * \brief Unit tests for replace_url_with_auth, MaskPassword, and GetVersionControlCommand
 */

static void reset_vcs_globals(void)
{
  memset(GlobalTempFile, 0, STRMAX);
  memset(GlobalURL, 0, URLMAX);
  memset(GlobalParam, 0, STRMAX);
  memset(GlobalType, 0, STRMAX);
}

int VcsAuthInit(void)
{
  reset_vcs_globals();
  return 0;
}

int VcsAuthClean(void)
{
  reset_vcs_globals();
  return 0;
}

void testReplaceUrlWithAuth_UserAndPassword(void)
{
  reset_vcs_globals();
  strcpy(GlobalURL, "https://github.com/fossology/fossology.git");
  strcpy(GlobalParam, " --username alice --password secret --single-branch --branch 'main'");

  replace_url_with_auth();

  CU_ASSERT_STRING_EQUAL(GlobalURL, "https://alice:secret@github.com/fossology/fossology.git");
  CU_ASSERT_STRING_EQUAL(GlobalParam, "--single-branch --branch 'main'");
}

void testReplaceUrlWithAuth_PasswordOnlyToken(void)
{
  reset_vcs_globals();
  strcpy(GlobalURL, "https://github.com/midokura/private-repository");
  strcpy(GlobalParam, " --password ghp_TestToken_123 ");

  replace_url_with_auth();

  CU_ASSERT_STRING_EQUAL(GlobalURL, "https://ghp_TestToken_123@github.com/midokura/private-repository");
  CU_ASSERT_STRING_EQUAL(GlobalParam, "");
}

void testReplaceUrlWithAuth_PasswordOnlyWithUrlUser(void)
{
  reset_vcs_globals();
  strcpy(GlobalURL, "https://oauth2@gitlab.com/group/repo.git");
  strcpy(GlobalParam, "--password glpat-secret");

  replace_url_with_auth();

  CU_ASSERT_STRING_EQUAL(GlobalURL, "https://oauth2:glpat-secret@gitlab.com/group/repo.git");
  CU_ASSERT_STRING_EQUAL(GlobalParam, "");
}

void testReplaceUrlWithAuth_SpecialCharsEncoded(void)
{
  reset_vcs_globals();
  strcpy(GlobalURL, "https://github.com/org/repo.git");
  strcpy(GlobalParam, " --username u@mail.com --password p@ss#1:2/3%4&5'6 ");

  replace_url_with_auth();

  CU_ASSERT_STRING_EQUAL(
    GlobalURL,
    "https://u%40mail.com:p%40ss%231%3A2%2F3%254%265%276@github.com/org/repo.git"
  );
  CU_ASSERT_STRING_EQUAL(GlobalParam, "");
}

void testReplaceUrlWithAuth_UnescapesBasicShEscaping(void)
{
  reset_vcs_globals();
  strcpy(GlobalURL, "https://github.com/org/repo.git");
  strcpy(GlobalParam, " --username u\\\\s\\\"e\\`r\\$1 --password pa\\$\\$word\\x\\ ");

  replace_url_with_auth();

  CU_ASSERT_STRING_EQUAL(
    GlobalURL,
    "https://u%5Cs%22e%60r%241:pa%24%24word%5Cx%5C@github.com/org/repo.git"
  );
  CU_ASSERT_STRING_EQUAL(GlobalParam, "");
}

void testReplaceUrlWithAuth_BranchContainingPasswordNotMatched(void)
{
  reset_vcs_globals();
  strcpy(GlobalURL, "https://github.com/org/repo.git");
  strcpy(GlobalParam, " --single-branch --branch 'fix-password'");

  replace_url_with_auth();

  CU_ASSERT_STRING_EQUAL(GlobalURL, "https://github.com/org/repo.git");
  CU_ASSERT_STRING_EQUAL(GlobalParam, " --single-branch --branch 'fix-password'");
}

void testMaskPassword_AllFormats(void)
{
  reset_vcs_globals();
  strcpy(GlobalURL, "https://alice:secret123@github.com/org/repo.git");
  MaskPassword();
  CU_ASSERT_STRING_EQUAL(GlobalURL, "https://alice:****@github.com/org/repo.git");

  reset_vcs_globals();
  strcpy(GlobalURL, "https://ghp_TokenOnly@github.com/org/repo.git");
  MaskPassword();
  CU_ASSERT_STRING_EQUAL(GlobalURL, "https://****@github.com/org/repo.git");

  reset_vcs_globals();
  strcpy(GlobalURL, "https://git.example.com:8443/org/repo.git");
  MaskPassword();
  CU_ASSERT_STRING_EQUAL(GlobalURL, "https://git.example.com:8443/org/repo.git");

  reset_vcs_globals();
  strcpy(GlobalURL, "https://svn.example.com/repo");
  strcpy(GlobalParam, " --username alice --password mypass --depth infinity");
  MaskPassword();
  CU_ASSERT_STRING_EQUAL(GlobalParam, "--username alice --password **** --depth infinity");
}

void testGetVersionControlCommand_GitPasswordOnlyAndMask(void)
{
  reset_vcs_globals();
  strcpy(GlobalTempFile, "/tmp/wget.test");
  strcpy(GlobalType, "Git");
  strcpy(GlobalURL, "https://github.com/org/repo.git");
  strcpy(GlobalParam, " --password secret_pat --single-branch --branch 'dev'");

  char *cmd = GetVersionControlCommand(1);
  CU_ASSERT_PTR_NOT_NULL(cmd);
  if (cmd)
  {
    CU_ASSERT_PTR_NULL(strstr(cmd, "--password"));
    CU_ASSERT_PTR_NOT_NULL(strstr(cmd, "git clone 'https://secret_pat@github.com/org/repo.git' --single-branch --branch 'dev' /tmp/wget.test.dir"));
    free(cmd);
  }

  char *masked = GetVersionControlCommand(-1);
  CU_ASSERT_PTR_NOT_NULL(masked);
  if (masked)
  {
    CU_ASSERT_PTR_NULL(strstr(masked, "secret_pat"));
    CU_ASSERT_PTR_NOT_NULL(strstr(masked, "https://****@github.com/org/repo.git"));
    free(masked);
  }
}

CU_TestInfo testcases_VcsAuth[] =
{
  {"VcsAuth:UserAndPassword", testReplaceUrlWithAuth_UserAndPassword},
  {"VcsAuth:PasswordOnlyToken", testReplaceUrlWithAuth_PasswordOnlyToken},
  {"VcsAuth:PasswordOnlyWithUrlUser", testReplaceUrlWithAuth_PasswordOnlyWithUrlUser},
  {"VcsAuth:SpecialCharsEncoded", testReplaceUrlWithAuth_SpecialCharsEncoded},
  {"VcsAuth:UnescapesBasicShEscaping", testReplaceUrlWithAuth_UnescapesBasicShEscaping},
  {"VcsAuth:BranchWithPasswordIgnored", testReplaceUrlWithAuth_BranchContainingPasswordNotMatched},
  {"VcsAuth:MaskPasswordAllFormats", testMaskPassword_AllFormats},
  {"VcsAuth:GitCommandAndMask", testGetVersionControlCommand_GitPasswordOnlyAndMask},
  CU_TEST_INFO_NULL
};
