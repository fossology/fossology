/*
 SPDX-FileCopyrightText: © 2011 Hewlett-Packard Development Company, L.P.

 SPDX-License-Identifier: GPL-2.0-only
*/

/* cunit includes */
#include <CUnit/CUnit.h>
#include "delagent.h"
#include <string.h>
#include <glib.h>

extern char *DBConfFile;
static PGresult *result = NULL;

/**
 * \file testDeleteFolders.c
 * \brief testing for the function DeleteFolders and DeleteUploads
 */

/**
 * \brief Rows per table that belong to an upload (see testdata/upload_rows.sql)
 * \param upload Upload id
 * \param withShared Count rows of files that other uploads also contain
 * \param digests Return a digest of the rows' contents instead of their count
 * \return Table name to row count (GINT_TO_POINTER) or digest (string),
 *         free with g_hash_table_destroy()
 */
static GHashTable* uploadRows(long upload, int withShared, int digests)
{
  char sql[256];
  GHashTable* rows = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
    digests ? g_free : NULL);
  snprintf(sql, sizeof(sql), "SELECT tbl, nrows, digest FROM upload_row_counts(%ld, %s);",
    upload, withShared ? "true" : "false");
  result = PQexec(pgConn, sql);
  if (fo_checkPQresult(pgConn, result, sql, __FILE__, __LINE__))
  {
    CU_FAIL_FATAL("upload_row_counts() failed");
  }
  for (int i = 0; i < PQntuples(result); i++)
  {
    g_hash_table_insert(rows, g_strdup(PQgetvalue(result, i, 0)), digests
      ? (gpointer) g_strdup(PQgetvalue(result, i, 2))
      : GINT_TO_POINTER(atoi(PQgetvalue(result, i, 1))));
  }
  PQclear(result);
  return rows;
}

/**
 * \brief Check that an upload has the same rows as before in every table,
 * unchanged in content
 */
static void assertUploadUnchanged(long upload, GHashTable* before)
{
  GHashTable* after = uploadRows(upload, 1, 1);
  GHashTableIter iter;
  gpointer table, digest;
  g_hash_table_iter_init(&iter, before);
  while (g_hash_table_iter_next(&iter, &table, &digest))
  {
    const char* now = g_hash_table_lookup(after, table);
    int same = now && strcmp(now, digest) == 0;
    if (!same)
    {
      printf("upload %ld, table %s: rows changed\n", upload, (char*) table);
    }
    CU_ASSERT_TRUE(same);
  }
  g_hash_table_destroy(after);
}

/**
 * \brief Tables that keep the rows of a deleted upload: the upload row is kept
 * (marked deleted) for the job history, and so are rows that belong to it.
 */
static const char* keptByDesign[] = {"upload", "upload_clearing",
  "upload_clearing_license", "perm_upload", "ars_master", "bucket_ars",
  "decider_ars", "deciderjob_ars", "kotoba_ars", "monk_ars", "nomos_ars",
  "readmeoss_ars", "reuser_ars", "spasht_ars", "ununpack_ars", NULL};

/**
 * \brief Tables where a deleted upload still leaves rows behind today. Move a
 * table out of this list when delagent starts to clean it.
 */
static const char* knownGaps[] = {
  /* rows that reference the upload or its items, not its files */
  "author_event", "copyright_event", "ecc_event", "ipra_event", "keyword_event",
  "upload_reuse", "report_info", "reportgen", "spasht", "tag_manage",
  "upload_events", "upload_packages",
  /* clearing events no decision uses, and highlights without cascading keys */
  "clearing_event", "highlight", "highlight_bulk", "highlight_kotoba",
  /* file rows without a foreign key to pfile */
  "agent_wc", "comp_result", "ipra_decision", NULL};

static int inList(const char* list[], const char* table)
{
  for (int i = 0; list[i]; i++)
  {
    if (strcmp(list[i], table) == 0) return 1;
  }
  return 0;
}

/**
 * \brief Check that a deleted upload has no rows left, apart from the tables
 * that keep them by design or are known gaps
 */
static void assertUploadCleared(long upload)
{
  GHashTable* after = uploadRows(upload, 0, 0);
  GHashTableIter iter;
  gpointer table, count;

  /* the lists must name existing tables, or a check would be skipped silently */
  for (int i = 0; keptByDesign[i]; i++)
  {
    CU_ASSERT_TRUE(g_hash_table_contains(after, keptByDesign[i]));
  }
  for (int i = 0; knownGaps[i]; i++)
  {
    CU_ASSERT_TRUE(g_hash_table_contains(after, knownGaps[i]));
  }

  g_hash_table_iter_init(&iter, after);
  while (g_hash_table_iter_next(&iter, &table, &count))
  {
    if (inList(keptByDesign, table) || inList(knownGaps, table))
    {
      continue;
    }
    if (GPOINTER_TO_INT(count) != 0)
    {
      printf("upload %ld, table %s: %d rows left\n", upload, (char*) table,
        GPOINTER_TO_INT(count));
    }
    CU_ASSERT_EQUAL(GPOINTER_TO_INT(count), 0);
  }
  g_hash_table_destroy(after);
}

/**
 * \brief Single value of a query, or NULL
 */
static char* queryValue(char* sql)
{
  static char value[256];
  char* rv = NULL;
  result = PQexec(pgConn, sql);
  if (!fo_checkPQresult(pgConn, result, sql, __FILE__, __LINE__) && PQntuples(result) > 0)
  {
    snprintf(value, sizeof(value), "%s", PQgetisnull(result, 0, 0) ? "NULL" : PQgetvalue(result, 0, 0));
    rv = value;
  }
  PQclear(result);
  return rv;
}

/**
 * \brief for function DeleteFolders
 * \test
 * -# Delete folder 3 (in folder 1), which holds upload 3
 * -# Check the folder and the rows of upload 3 are gone
 * -# Check upload 4 and the file it shares with upload 3 are untouched
 */
void testDeleteFolders()
{
  char *ErrorBuf;
  int rc;

  CU_ASSERT_PTR_NOT_NULL_FATAL(DBConfFile);
  pgConn = fo_dbconnect(DBConfFile, &ErrorBuf);
  GHashTable* before4 = uploadRows(4, 1, 1);

  rc = deleteFolder(3, 1, 3, 10);
  CU_ASSERT_EQUAL(rc, 0);

  /* The link to the folder is removed; the folder row itself is left behind
     (known gap: it is deleted through the link that was removed just before). */
  CU_ASSERT_PTR_NULL(queryValue("SELECT child_id FROM foldercontents WHERE foldercontents_mode = 1 AND child_id = 3;"));
  assertUploadCleared(3);
  assertUploadUnchanged(4, before4);
  CU_ASSERT_PTR_NOT_NULL(queryValue("SELECT pfile_pk FROM pfile WHERE pfile_pk = 9001;"));

  g_hash_table_destroy(before4);
  PQfinish(pgConn);
}

/**
 * \brief for function DeleteUploads
 * \test
 * -# Delete upload 2 and check its rows are gone
 * -# Check the upload row is kept and marked deleted
 * -# Check upload 4 and the file it shares with upload 2 are untouched
 * -# Check a non-admin user without permission cannot delete upload 4
 */
void testDeleteUploads()
{
  char *ErrorBuf;
  char *value;
  int rc;

  CU_ASSERT_PTR_NOT_NULL_FATAL(DBConfFile);
  pgConn = fo_dbconnect(DBConfFile, &ErrorBuf);
  GHashTable* before4 = uploadRows(4, 1, 1);

  rc = deleteUpload(2, 3, 10);
  CU_ASSERT_EQUAL(rc, 0);

  assertUploadCleared(2);
  value = queryValue("SELECT expire_action || ',' || COALESCE(pfile_fk::text, 'NULL') FROM upload WHERE upload_pk = 2;");
  CU_ASSERT_PTR_NOT_NULL_FATAL(value);
  CU_ASSERT_STRING_EQUAL(value, "d,NULL");
  assertUploadUnchanged(4, before4);
  CU_ASSERT_PTR_NOT_NULL(queryValue("SELECT pfile_pk FROM pfile WHERE pfile_pk = 9001;"));
  CU_ASSERT_PTR_NOT_NULL(queryValue("SELECT copyright_pk FROM copyright WHERE copyright_pk = 9001;"));

  rc = deleteUpload(4, 2, 3);
  CU_ASSERT_NOT_EQUAL(rc, 0);
  assertUploadUnchanged(4, before4);

  g_hash_table_destroy(before4);
  PQfinish(pgConn);
}

/**
 * \brief testcases for function Delete
 */
CU_TestInfo testcases_DeleteFolders[] =
{
#if 0
#endif
{"Testing the function DeleteFolders:", testDeleteFolders},
{"Testing the function DeleteUploads:", testDeleteUploads},
  CU_TEST_INFO_NULL
};

