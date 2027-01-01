/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

#include <CUnit/CUnit.h>
#include "wget_agent.h"

extern char *GlobalProxy[6];

static const char *commit = "762941318ee16e59dabbacb1b4049eec22f0d303";

static void setGitJob(const char *options)
{
  char *source = g_strdup_printf("1 - https://example.org/repo.git Git %s", options);
  SetEnv(source, "/tmp");
  g_free(source);
}

static void testCommitCommand(void)
{
  char *options = g_strdup_printf("--commit %s --single-branch --branch 'main'", commit);
  setGitJob(options);
  g_free(options);
  char *command = GetVersionControlCommand(1);
  CU_ASSERT_PTR_NOT_NULL_FATAL(command);
  CU_ASSERT_PTR_NOT_NULL(strstr(command, "--single-branch --branch 'main'"));
  CU_ASSERT_PTR_NULL(strstr(command, "--commit"));
  char *checkout = strstr(command, "checkout --detach ");
  CU_ASSERT_PTR_NOT_NULL(checkout);
  if (checkout)
  {
    CU_ASSERT_PTR_NOT_NULL(strstr(checkout, commit));
    CU_ASSERT_PTR_NOT_NULL(strstr(checkout, " && rm -rf "));
  }
  free(command);

  /* Error logging generates the command a second time with credentials masked. */
  command = GetVersionControlCommand(-1);
  CU_ASSERT_PTR_NOT_NULL_FATAL(command);
  CU_ASSERT_PTR_NOT_NULL(strstr(command, commit));
  free(command);

  /* A subsequent job must not inherit the previous revision. */
  setGitJob("--single-branch --branch 'v1.0'");
  command = GetVersionControlCommand(1);
  CU_ASSERT_PTR_NOT_NULL_FATAL(command);
  CU_ASSERT_PTR_NULL(strstr(command, "checkout"));
  CU_ASSERT_PTR_NOT_NULL(strstr(command, "--branch 'v1.0'"));
  free(command);
}

static void testInvalidCommits(void)
{
  const char *options[] = {
    "--commit", "--commit short", "--commit --branch main",
    "--commit 762941318ee16e59dabbacb1b4049eec22f0d303;echo",
    "--commit 762941318ee16e59dabbacb1b4049eec22f0d303x",
    "--commit 762941318ee16e59dabbacb1b4049eec22f0d3030"
  };
  for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++)
  {
    setGitJob(options[i]);
    char *command = GetVersionControlCommand(1);
    CU_ASSERT_PTR_NULL(command);
    free(command);
  }
  setGitJob("--commit AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
  char *command = GetVersionControlCommand(1);
  CU_ASSERT_PTR_NOT_NULL(command);
  free(command);
}

static void testCredentialsAndProxy(void)
{
  char *options = g_strdup_printf("--username user --password secret --commit %s --single-branch --branch 'main'", commit);
  setGitJob(options);
  g_free(options);
  GlobalProxy[0] = "http://proxy.example.org:8080";
  char *command = GetVersionControlCommand(1);
  GlobalProxy[0] = NULL;
  CU_ASSERT_PTR_NOT_NULL_FATAL(command);
  CU_ASSERT_PTR_NOT_NULL(strstr(command, "git config --global http.proxy"));
  CU_ASSERT_PTR_NOT_NULL(strstr(command, "https://user:secret@example.org/repo.git"));
  CU_ASSERT_PTR_NOT_NULL(strstr(command, "--branch 'main'"));
  CU_ASSERT_PTR_NOT_NULL(strstr(command, commit));
  CU_ASSERT_PTR_NULL(strstr(command, "--commit"));
  free(command);
  command = GetVersionControlCommand(-1);
  CU_ASSERT_PTR_NOT_NULL_FATAL(command);
  CU_ASSERT_PTR_NULL(strstr(command, "secret"));
  CU_ASSERT_PTR_NOT_NULL(strstr(command, commit));
  free(command);
}

/** Run the generated shell command against a local repository, without a DB or network. */
static void testGitCheckout(void)
{
  char fixture[] = "/tmp/fo-vcs-1921-XXXXXX";
  CU_ASSERT_PTR_NOT_NULL_FATAL(mkdtemp(fixture));
  char *setup = g_strdup_printf(
    "git init -q --initial-branch=main '%s/repo' && "
    "git -C '%s/repo' config user.name 'FOSSology test' && "
    "git -C '%s/repo' config user.email 'test@example.org' && "
    "printf old > '%s/repo/revision' && git -C '%s/repo' add revision && "
    "git -C '%s/repo' commit -qm first && git -C '%s/repo' tag v1 && "
    "printf new > '%s/repo/revision' && git -C '%s/repo' commit -qam second",
    fixture, fixture, fixture, fixture, fixture, fixture, fixture, fixture, fixture);
  int setupResult = system(setup);
  g_free(setup);
  CU_ASSERT_EQUAL(setupResult, 0);

  char *firstCommitCommand = g_strdup_printf("git -C '%s/repo' rev-parse v1", fixture);
  FILE *pipe = popen(firstCommitCommand, "r");
  g_free(firstCommitCommand);
  char firstCommit[65] = "";
  if (pipe)
  {
    CU_ASSERT_PTR_NOT_NULL(fgets(firstCommit, sizeof(firstCommit), pipe));
    CU_ASSERT_EQUAL(pclose(pipe), 0);
    firstCommit[strcspn(firstCommit, "\n")] = '\0';
  }
  CU_ASSERT_EQUAL(strlen(firstCommit), 40);

  const char *revisions[] = {firstCommit, "", "", "0000000000000000000000000000000000000000"};
  const char *branches[] = {"--single-branch --branch 'main'", "", "--single-branch --branch 'v1'", ""};
  const char *expected[] = {"old", "new", "old", NULL};
  for (size_t i = 0; i < 4; i++)
  {
    char *source = g_strdup_printf("1 - %s/repo Git %s%s %s", fixture,
      revisions[i][0] ? "--commit " : "", revisions[i], branches[i]);
    SetEnv(source, fixture);
    g_free(source);
    snprintf(GlobalTempFile, STRMAX, "%s/download%zu", fixture, i);
    char *command = GetVersionControlCommand(1);
    CU_ASSERT_PTR_NOT_NULL(command);
    if (!command) continue;
    int result = system(command);
    free(command);
    char *gitDir = g_strdup_printf("%s.dir/.git", GlobalTempFile);
    if (expected[i])
    {
      CU_ASSERT_EQUAL(result, 0);
      char *path = g_strdup_printf("%s.dir/revision", GlobalTempFile);
      char *content = NULL;
      CU_ASSERT_TRUE(g_file_get_contents(path, &content, NULL, NULL));
      if (content) CU_ASSERT_STRING_EQUAL(content, expected[i]);
      CU_ASSERT_FALSE(g_file_test(gitDir, G_FILE_TEST_EXISTS));
      g_free(content);
      g_free(path);
    }
    else
    {
      CU_ASSERT_NOT_EQUAL(result, 0);
      /* The cleanup command must not run if checkout fails. */
      CU_ASSERT_TRUE(g_file_test(gitDir, G_FILE_TEST_IS_DIR));
    }
    g_free(gitDir);
  }
  char *configPath = g_strdup_printf("%s/fossology.conf", fixture);
  char *configText = g_strdup_printf("[FOSSOLOGY]\npath = %s/repository\n", fixture);
  CU_ASSERT_TRUE(g_file_set_contents(configPath, configText, -1, NULL));
  fo_conf *savedConfig = sysconfig;
  GError *error = NULL;
  sysconfig = fo_config_load(configPath, &error);
  CU_ASSERT_PTR_NULL(error);
  g_clear_error(&error);
  CU_ASSERT_PTR_NOT_NULL(sysconfig);
  if (sysconfig)
  {
    char *source = g_strdup_printf("1 - %s/repo Git --commit %s", fixture, firstCommit);
    SetEnv(source, fixture);
    g_free(source);
    snprintf(GlobalTempFile, STRMAX, "%s/archive.tar", fixture);
    CU_ASSERT_EQUAL(GetVersionControl(), 0);
    char *readArchive = g_strdup_printf("tar -xOf '%s' ./revision", GlobalTempFile);
    pipe = popen(readArchive, "r");
    if (pipe)
    {
      char content[16] = "";
      CU_ASSERT_PTR_NOT_NULL(fgets(content, sizeof(content), pipe));
      CU_ASSERT_STRING_EQUAL(content, "old");
      CU_ASSERT_EQUAL(pclose(pipe), 0);
    }
    else
    {
      CU_FAIL("Could not read the uploaded archive");
    }
    g_free(readArchive);
    fo_config_free(sysconfig);
  }
  sysconfig = savedConfig;
  memset(GlobalParam, 0, STRMAX);
  g_free(configText);
  g_free(configPath);
  /* fixture is generated by mkdtemp above, never supplied by the user. */
  char *cleanup = g_strdup_printf("rm -rf -- '%s'", fixture);
  CU_ASSERT_EQUAL(system(cleanup), 0);
  g_free(cleanup);
}

CU_TestInfo testcases_VersionControl[] = {
  {"Commit command and subsequent job", testCommitCommand},
  {"Invalid commit IDs", testInvalidCommits},
  {"Commit with credentials and proxy", testCredentialsAndProxy},
  {"Checkout an older commit", testGitCheckout},
  CU_TEST_INFO_NULL
};
