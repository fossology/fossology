/*
  SPDX-License-Identifier: GPL-2.0-only
  SPDX-FileCopyrightText: © 2026 Vishal
*/

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

/**
 * @file
 * @brief SQL selection and failure handling tests for RebuildUpload().
 *
 * Include the production implementation and replace only its external I/O so
 * the generated SQL can be checked without a database or restored upload.
 */
#include <libfossology.h>
#include <libfocunit.h>

static PGresult *capture_exec(PGconn *connection, const char *query);
static void capture_clear(PGresult *result);
static char *capture_escape_identifier(PGconn *connection,
                                       const char *identifier,
                                       size_t length);
static void capture_free_memory(void *pointer);
static void capture_glib_free(gpointer pointer);
static char *capture_uploadtree_table_name(PGconn *connection,
                                           long upload_pk);
static void capture_heart(int items);

/* Include the real RebuildUpload() while routing its database/helper calls to
 * controlled test doubles. Headers are loaded first so declarations retain
 * their real names and signatures.
 */
#define PQexec capture_exec
#define PQclear capture_clear
#define PQescapeIdentifier capture_escape_identifier
#define PQfreemem capture_free_memory
#define g_free capture_glib_free
#define GetUploadtreeTableName capture_uploadtree_table_name
#define fo_scheduler_heart capture_heart
#include "../../agent/snippet_scan.c"
#undef fo_scheduler_heart
#undef GetUploadtreeTableName
#undef g_free
#undef PQfreemem
#undef PQescapeIdentifier
#undef PQclear
#undef PQexec

/* Link-only definitions for snippet_scan.c code outside RebuildUpload(). */
int Agent_pk;
char ApiUrl[200];
char accToken[100];

void logme(char *msg)
{
  (void)msg;
}

static const char *helper_table_name;
static PGresult *captured_result;
static char captured_sql[1024];
static int escape_failure;
static int execution_failure;
static int exec_count;
static int clear_count;
static int escaped_identifier_free_count;
static int table_name_free_count;
static int heartbeat_count;

static void set_up(void)
{
  helper_table_name = "uploadtree_123";
  captured_result = NULL;
  captured_sql[0] = '\0';
  escape_failure = 0;
  execution_failure = 0;
  exec_count = 0;
  clear_count = 0;
  escaped_identifier_free_count = 0;
  table_name_free_count = 0;
  heartbeat_count = 0;
  db_conn = NULL;
}

static void tear_down(void)
{
  /* fo_checkPQresult() clears failed results; only clear successful fixtures here. */
  if (captured_result != NULL && !execution_failure)
    PQclear(captured_result);
  captured_result = NULL;
}

static PGresult *capture_exec(PGconn *connection, const char *query)
{
  (void)connection;
  snprintf(captured_sql, sizeof(captured_sql), "%s", query);
  ++exec_count;
  captured_result = PQmakeEmptyPGresult(NULL,
      execution_failure ? PGRES_FATAL_ERROR : PGRES_TUPLES_OK);
  return captured_result;
}

static void capture_clear(PGresult *result)
{
  FO_ASSERT_PTR_EQUAL(result, captured_result);
  ++clear_count;
  /* Retain the successful empty result for tear_down() to clear with libpq. */
}

static char *capture_escape_identifier(PGconn *connection,
                                       const char *identifier,
                                       size_t length)
{
  (void)connection;
  if (escape_failure)
    return NULL;
  char *escaped = malloc(length + 3);
  if (escaped != NULL)
  {
    escaped[0] = '"';
    memcpy(escaped + 1, identifier, length);
    escaped[length + 1] = '"';
    escaped[length + 2] = '\0';
  }
  return escaped;
}

static void capture_free_memory(void *pointer)
{
  ++escaped_identifier_free_count;
  free(pointer);
}

static void capture_glib_free(gpointer pointer)
{
  ++table_name_free_count;
  g_free(pointer);
}

static char *capture_uploadtree_table_name(PGconn *connection,
                                           long upload_pk)
{
  (void)connection;
  FO_ASSERT(upload_pk == 123L);
  return helper_table_name == NULL ? NULL : g_strdup(helper_table_name);
}

static void capture_heart(int items)
{
  FO_ASSERT_EQUAL(items, 1);
  ++heartbeat_count;
}

static void test_dynamic_table_name(void)
{
  helper_table_name = "uploadtree_123";
  int rebuild_result = RebuildUpload(123, "/tmp/scanoss-test");
  FO_ASSERT_EQUAL(rebuild_result, 0);
  FO_ASSERT_EQUAL(exec_count, 1);
  FO_ASSERT(strstr(captured_sql, "from \"uploadtree_123\", upload") != NULL);
  FO_ASSERT(strstr(captured_sql,
      "where upload_fk = upload_pk  and upload_pk = '123'") != NULL);
  FO_ASSERT_EQUAL(clear_count, 1);
  FO_ASSERT_EQUAL(escaped_identifier_free_count, 1);
  FO_ASSERT_EQUAL(table_name_free_count, 1);
}

static void test_null_table_name_uses_fallback(void)
{
  helper_table_name = NULL;
  int rebuild_result = RebuildUpload(123, "/tmp/scanoss-test");
  FO_ASSERT_EQUAL(rebuild_result, 0);
  FO_ASSERT_EQUAL(exec_count, 1);
  FO_ASSERT(strstr(captured_sql, "from \"uploadtree_a\", upload") != NULL);
  FO_ASSERT_EQUAL(escaped_identifier_free_count, 1);
  FO_ASSERT_EQUAL(table_name_free_count, 1);
}

static void test_empty_table_name_is_rejected(void)
{
  helper_table_name = "";
  int rebuild_result = RebuildUpload(123, "/tmp/scanoss-test");
  FO_ASSERT(rebuild_result != 0);
  FO_ASSERT_EQUAL(exec_count, 0);
  FO_ASSERT_EQUAL(escaped_identifier_free_count, 0);
  FO_ASSERT_EQUAL(table_name_free_count, 1);
}

static void test_identifier_escape_failure(void)
{
  escape_failure = 1;
  int rebuild_result = RebuildUpload(123, "/tmp/scanoss-test");
  FO_ASSERT(rebuild_result != 0);
  FO_ASSERT_EQUAL(exec_count, 0);
  FO_ASSERT_EQUAL(escaped_identifier_free_count, 0);
  FO_ASSERT_EQUAL(table_name_free_count, 1);
}

static void test_sql_execution_failure(void)
{
  execution_failure = 1;
  int rebuild_result = RebuildUpload(123, "/tmp/scanoss-test");
  FO_ASSERT(rebuild_result != 0);
  FO_ASSERT_EQUAL(exec_count, 1);
  /* The explicit PQclear interceptor must not be called: fo_checkPQresult()
   * owns cleanup of the failed non-NULL result.
   */
  FO_ASSERT_EQUAL(clear_count, 0);
  FO_ASSERT_EQUAL(heartbeat_count, 0);
  FO_ASSERT_EQUAL(table_name_free_count, 1);
  FO_ASSERT_EQUAL(escaped_identifier_free_count, 1);
}

static CU_TestInfo rebuild_upload_tests[] = {
  {"dynamic table name", test_dynamic_table_name},
  {"NULL table name fallback", test_null_table_name_uses_fallback},
  {"empty table name", test_empty_table_name_is_rejected},
  {"identifier escaping failure", test_identifier_escape_failure},
  {"SQL execution failure", test_sql_execution_failure},
  CU_TEST_INFO_NULL
};

static CU_SuiteInfo suites[] = {
  {"RebuildUpload", NULL, NULL, set_up, tear_down, rebuild_upload_tests},
  CU_SUITE_INFO_NULL
};

int main(int argc, char **argv)
{
  return focunit_main(argc, argv, "scanoss", suites);
}
