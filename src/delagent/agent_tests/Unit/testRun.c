/*
 SPDX-FileCopyrightText: © 2011 Hewlett-Packard Development Company, L.P.
 SPDX-FileCopyrightText: © 2018 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include "CUnit/CUnit.h"
#include "CUnit/Automated.h"
#include "testRun.h"
#include "fossconfig.h"

/**
 * \file
 * \brief main function for in this testing module
 */

char *DBConfFile = NULL;
static fo_dbManager* dbManager = NULL;

extern CU_SuiteInfo suites[];

/**
 * \brief Create a test database with the full schema and the test data
 * \return 0 on success, -1 otherwise
 */
int DelagentDBInit()
{
  const char* seeds[] = {TESTDATA_DIR "/testdb_data.sql.gz",
    TESTDATA_DIR "/testdb_extra.sql", TESTDATA_DIR "/upload_rows.sql", NULL};

  dbManager = createTestEnvironmentSeeded(AGENT_DIR, "delagent", seeds);
  if (!dbManager)
  {
    /* CUnit ignores a failed setup; stop before a test uses the default Db.conf */
    printf("Database initialize ERROR!\n");
    exit(1);
  }
  DBConfFile = get_dbconf();
  return 0;
}

/**
 * \brief Drop the test database, sysconf and repository
 */
int DelagentClean()
{
  if (dbManager)
  {
    dropTestEnvironment(dbManager, AGENT_DIR, "delagent");
    dbManager = NULL;
  }
  return 0;
}

/**
 * \brief Init the database and unpack the test files into the repository
 * \return 0 on success, -1 otherwise
 */
int DelagentInit()
{
  char CMD[1024];
  char* repoDir;
  GError* error = NULL;
  fo_conf* conf;
  int rc;

  DelagentDBInit();

  conf = fo_config_load(get_confFile(), &error);
  repoDir = conf ? fo_config_get(conf, "FOSSOLOGY", "path", &error) : NULL;
  if (!repoDir)
  {
    printf("Repository Init ERROR: %s\n", error ? error->message : "no path");
    if (conf) fo_config_free(conf);
    DelagentClean();
    exit(1);
  }
  snprintf(CMD, sizeof(CMD),
    "mkdir -p '%s/localhost' && "
    "tar -xf " TESTDATA_DIR "/testrepo_gold.tar.gz -C '%s/localhost' && "
    "tar -xf " TESTDATA_DIR "/testrepo_files.tar.gz -C '%s/localhost'",
    repoDir, repoDir, repoDir);
  fo_config_free(conf);
  rc = system(CMD);
  if (rc == -1 || WEXITSTATUS(rc) != 0)
  {
    printf("Repository Init ERROR!\n");
    DelagentClean();
    exit(1);
  }
  return 0;
}

/**
 * \brief  main test function
 */
int main( int argc, char *argv[] )
{
  return focunit_main(argc, argv, "delagent_Tests", suites);
}

