/*
 SPDX-FileCopyrightText: © 2026 Siemens Healthineers AG

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @file
 * @brief Nested-set parity and per-node heartbeat regression tests.
 *
 * Exercise the production traversal without a database or scheduler process.
 * Database updates are captured as (uploadtree_pk, lft, rgt) tuples; heartbeat
 * calls are checked and forwarded to the real scheduler library. This tests
 * progress/aliveness updates, not wall-clock heartbeat delivery or DB latency.
 */
#include <libfossology.h>
#include <libfocunit.h>
#include <sys/resource.h>

static PGresult *capture_update(PGconn *connection, const char *query);
static void capture_clear(PGresult *result);
static void capture_heart(int items);

/* Keep the real WalkTree(), replacing only its I/O and the agent entry point.
 * Include library headers first so these macros cannot rename library APIs.
 */
#define main adj2nest_main
#define PQexec capture_update
#define PQclear capture_clear
#define fo_scheduler_heart capture_heart
#include "../../agent/adj2nest.c"
#undef fo_scheduler_heart
#undef PQclear
#undef PQexec
#undef main

extern volatile gint items_processed;
extern volatile int alive;

typedef struct
{
  long pk;
  long lft;
  long rgt;
} nested_set;

static nested_set *actual;
static nested_set *expected;
static unsigned char *endpoints;
static PGresult *command_result;
static long update_count;
static long clear_count;
static long heart_count;
static long expected_count;
static struct rlimit saved_stack_limit;
static int stack_limited;

static void set_up(void)
{
  TreeSize = 0;
  TreeSet = 0;
  SetNum = 1;
  agent_verbose = 0;
  pgConn = NULL;
  uploadtree_tablename = "uploadtree_a";
  update_count = clear_count = heart_count = expected_count = 0;
  g_atomic_int_set(&items_processed, 0);
  alive = FALSE;
}

static void tear_down(void)
{
  if (stack_limited)
  {
    FO_ASSERT(setrlimit(RLIMIT_STACK, &saved_stack_limit) == 0);
    stack_limited = 0;
  }
  PQclear(command_result);
  command_result = NULL;
  FreeTreeIndex();
  free(Tree);
  Tree = NULL;
  free(actual);
  actual = NULL;
  free(expected);
  expected = NULL;
  free(endpoints);
  endpoints = NULL;
}

static void make_tree(long count)
{
  TreeSize = count;
  Tree = calloc(count, sizeof(*Tree));
  actual = calloc(count, sizeof(*actual));
  expected = calloc(count, sizeof(*expected));
  endpoints = calloc(2 * count + 1, sizeof(*endpoints));
  /* A real successful PGresult lets fo_checkPQcommand() run unchanged. */
  command_result = PQmakeEmptyPGresult(NULL, PGRES_COMMAND_OK);
  FO_ASSERT_PTR_NOT_NULL_FATAL(Tree);
  FO_ASSERT_PTR_NOT_NULL_FATAL(actual);
  FO_ASSERT_PTR_NOT_NULL_FATAL(expected);
  FO_ASSERT_PTR_NOT_NULL_FATAL(endpoints);
  FO_ASSERT_PTR_NOT_NULL_FATAL(command_result);
  for (long i = 0; i < count; ++i)
  {
    /* IDs are deliberately nonconsecutive and unrelated to traversal order. */
    Tree[i].UploadtreePk = 1001 + 7 * (count - i);
    Tree[i].Child = -1;
    Tree[i].Sibling = -1;
  }
}

static PGresult *capture_update(PGconn *connection, const char *query)
{
  char table[128];
  int end = 0;
  FO_ASSERT_PTR_EQUAL(connection, pgConn);
  FO_ASSERT_FATAL(update_count < TreeSize);
  /* The previous update must be cleared and heartbeated before the next one. */
  FO_ASSERT(clear_count == update_count);
  FO_ASSERT(heart_count == update_count);
  nested_set *row = &actual[update_count];
  int fields = sscanf(query,
      "UPDATE %127s SET lft='%ld', rgt='%ld' WHERE uploadtree_pk='%ld'%n",
      table, &row->lft, &row->rgt, &row->pk, &end);
  FO_ASSERT_EQUAL_FATAL(fields, 4);
  FO_ASSERT(query[end] == '\0');
  FO_ASSERT_STRING_EQUAL(table, uploadtree_tablename);
  ++update_count;
  return command_result;
}

static void capture_clear(PGresult *result)
{
  FO_ASSERT_PTR_EQUAL(result, command_result);
  FO_ASSERT(clear_count + 1 == update_count);
  FO_ASSERT(heart_count + 1 == update_count);
  ++clear_count;
  /* Reuse the successful result; tear_down() frees it with the real PQclear. */
}

static void capture_heart(int items)
{
  FO_ASSERT_EQUAL(items, 1);
  FO_ASSERT(clear_count == update_count);
  FO_ASSERT(heart_count + 1 == update_count);
  ++heart_count;

  /* Simulate the alive flag being reset between updates by the alarm handler.
   * Each call must refresh it, not just increment the processed-item count.
   */
  alive = FALSE;
  fo_scheduler_heart(items);
  FO_ASSERT_TRUE(alive);
  FO_ASSERT(g_atomic_int_get(&items_processed) == heart_count);
}

static int compare_pk(const void *a, const void *b)
{
  long left = ((const nested_set *)a)->pk;
  long right = ((const nested_set *)b)->pk;
  return (left > right) - (left < right);
}

static const nested_set *find_row(long index)
{
  nested_set key = {Tree[index].UploadtreePk, 0, 0};
  return bsearch(&key, actual, TreeSize, sizeof(*actual), compare_pk);
}

static void assert_range(long index, long lft, long rgt)
{
  const nested_set *row = find_row(index);
  FO_ASSERT_PTR_NOT_NULL_FATAL(row);
  FO_ASSERT(row->lft == lft);
  FO_ASSERT(row->rgt == rgt);
}

static void run_walk(void)
{
  WalkTree(0, 0);
  FO_ASSERT_FATAL(update_count == TreeSize);
  FO_ASSERT(clear_count == TreeSize);
  FO_ASSERT(heart_count == TreeSize);
  FO_ASSERT(g_atomic_int_get(&items_processed) == TreeSize);
  FO_ASSERT(SetNum == 2 * TreeSize);
  qsort(actual, TreeSize, sizeof(*actual), compare_pk);

  for (long i = 0; i < TreeSize; ++i)
  {
    const nested_set *row = &actual[i];
    FO_ASSERT_FATAL(row->lft >= 1 && row->rgt <= 2 * TreeSize);
    FO_ASSERT_FATAL(row->lft < row->rgt);
    FO_ASSERT_FALSE(endpoints[row->lft]);
    FO_ASSERT_FALSE(endpoints[row->rgt]);
    endpoints[row->lft] = endpoints[row->rgt] = 1;
  }
  for (long i = 1; i <= 2 * TreeSize; ++i)
  {
    FO_ASSERT_TRUE(endpoints[i]);
  }
  for (long i = 0; i < TreeSize; ++i)
  {
    const nested_set *parent = find_row(i);
    FO_ASSERT_PTR_NOT_NULL_FATAL(parent);
    for (long child = Tree[i].Child; child >= 0; child = Tree[child].Sibling)
    {
      const nested_set *row = find_row(child);
      FO_ASSERT_PTR_NOT_NULL_FATAL(row);
      FO_ASSERT(parent->lft < row->lft);
      FO_ASSERT(row->rgt < parent->rgt);
    }
  }
  assert_range(0, 1, 2 * TreeSize);
}

/** Frozen numbering logic from WalkTree before commit 1766d5b1c17.
 * Both children and siblings recurse. Keep independent of the production
 * SetNum and DB mocks; never use this oracle on the stack-overflow fixture.
 */
static void walk_recursive(long index, long *number)
{
  long left = (*number)++;
  if (Tree[index].Child > -1)
  {
    walk_recursive(Tree[index].Child, number);
    ++*number;
  }
  expected[expected_count++] =
      (nested_set){Tree[index].UploadtreePk, left, *number};
  if (Tree[index].Sibling > -1)
  {
    ++*number;
    walk_recursive(Tree[index].Sibling, number);
  }
}

static void assert_recursive_parity(void)
{
  long number = 1;
  walk_recursive(0, &number);
  FO_ASSERT_FATAL(expected_count == TreeSize);
  qsort(expected, TreeSize, sizeof(*expected), compare_pk);
  run_walk();
  FO_ASSERT(SetNum == number);
  for (long i = 0; i < TreeSize; ++i)
  {
    FO_ASSERT(actual[i].pk == expected[i].pk);
    FO_ASSERT(actual[i].lft == expected[i].lft);
    FO_ASSERT(actual[i].rgt == expected[i].rgt);
  }
}

static void test_single_node(void)
{
  make_tree(1);
  uploadtree_tablename = "uploadtree";
  assert_recursive_parity();
  assert_range(0, 1, 2);
}

static void test_siblings(void)
{
  make_tree(4);
  Tree[0].Child = 1;
  Tree[1].Sibling = 2;
  Tree[2].Sibling = 3;
  assert_recursive_parity();
  assert_range(0, 1, 8);
  assert_range(1, 2, 3);
  assert_range(2, 4, 5);
  assert_range(3, 6, 7);
}

static void test_mixed_tree(void)
{
  /* 0 -> [1, 2], 1 -> [3, 4], 2 -> [5], 4 -> [6, 7]. */
  make_tree(8);
  Tree[0].Child = 1;
  Tree[1].Sibling = 2;
  Tree[1].Child = 3;
  Tree[3].Sibling = 4;
  Tree[2].Child = 5;
  Tree[4].Child = 6;
  Tree[6].Sibling = 7;
  assert_recursive_parity();
  /* Hand-calculated values also guard against errors shared with the oracle. */
  assert_range(0, 1, 16);
  assert_range(1, 2, 11);
  assert_range(2, 12, 15);
  assert_range(3, 3, 4);
  assert_range(4, 5, 10);
  assert_range(5, 13, 14);
  assert_range(6, 6, 7);
  assert_range(7, 8, 9);
}

static void test_deep_tree(void)
{
  make_tree(256);
  for (long i = 0; i + 1 < TreeSize; ++i)
  {
    Tree[i].Child = i + 1;
  }
  assert_recursive_parity();
  for (long i = 0; i < TreeSize; ++i)
  {
    assert_range(i, i + 1, 2 * TreeSize - i);
  }
}

static void test_generated_tree(void)
{
  guint32 seed = 0xc0ffee;
  make_tree(1024);
  for (long i = 1; i < TreeSize; ++i)
  {
    /* Fixed seed makes this irregular tree reproducible on every platform. */
    seed = seed * 1664525U + 1013904223U;
    long parent = seed % i;
    long *link = &Tree[parent].Child;
    while (*link >= 0)
    {
      link = &Tree[*link].Sibling;
    }
    *link = i;
  }
  assert_recursive_parity();
}

static void test_wide_tree(void)
{
  make_tree(100001); /* One root and 100,000 siblings. */
  uploadtree_tablename = "uploadtree_123";
  Tree[0].Child = 1;
  for (long i = 1; i + 1 < TreeSize; ++i)
  {
    Tree[i].Sibling = i + 1;
  }

  /* Width must not require a large call stack, even in unoptimized builds.
   * Save/restore the soft limit; never change the process's hard limit.
   */
  FO_ASSERT_FATAL(getrlimit(RLIMIT_STACK, &saved_stack_limit) == 0);
  struct rlimit limit = saved_stack_limit;
  if (limit.rlim_cur == RLIM_INFINITY || limit.rlim_cur > 256 * 1024)
  {
    limit.rlim_cur = 256 * 1024;
    FO_ASSERT_FATAL(setrlimit(RLIMIT_STACK, &limit) == 0);
    stack_limited = 1;
  }
  run_walk();
  for (long i = 1; i < TreeSize; ++i)
  {
    assert_range(i, 2 * i, 2 * i + 1);
  }
}

static void reset_reference_tree(uploadtree *ref, long capacity)
{
  for (long i = 0; i < capacity; ++i)
  {
    ref[i].UploadtreePk = -1;
    ref[i].Child = -1;
    ref[i].Sibling = -1;
  }
}

static void init_tree_for_set_parent(long capacity)
{
  TreeSize = capacity;
  Tree = calloc(capacity, sizeof(*Tree));
  actual = calloc(capacity, sizeof(*actual));
  expected = calloc(capacity, sizeof(*expected));
  endpoints = calloc(2 * capacity + 1, sizeof(*endpoints));
  command_result = PQmakeEmptyPGresult(NULL, PGRES_COMMAND_OK);
  FO_ASSERT_PTR_NOT_NULL_FATAL(Tree);
  FO_ASSERT_PTR_NOT_NULL_FATAL(actual);
  FO_ASSERT_PTR_NOT_NULL_FATAL(expected);
  FO_ASSERT_PTR_NOT_NULL_FATAL(endpoints);
  FO_ASSERT_PTR_NOT_NULL_FATAL(command_result);
  reset_reference_tree(Tree, capacity);
  FO_ASSERT_FATAL(InitTreeIndex(capacity) == 0);
  TreeSet = 0;
  SetNum = 1;
}

static void assert_tree_matches_reference(const uploadtree *ref, long count)
{
  FO_ASSERT_FATAL(TreeSet == count);
  for (long i = 0; i < count; ++i)
  {
    FO_ASSERT(Tree[i].UploadtreePk == ref[i].UploadtreePk);
    FO_ASSERT(Tree[i].Child == ref[i].Child);
    FO_ASSERT(Tree[i].Sibling == ref[i].Sibling);
  }
}

static void ref_set_parent(uploadtree *ref, long *ref_set, long parent, long child)
{
  long child_idx = (*ref_set)++;
  ref[child_idx].UploadtreePk = child;
  if (parent == 0)
  {
    return;
  }
  long p = 0;
  while (p < *ref_set && ref[p].UploadtreePk != parent)
  {
    ++p;
  }
  if (p >= *ref_set)
  {
    long p_idx = (*ref_set)++;
    ref[p_idx].UploadtreePk = parent;
    ref[p_idx].Child = child_idx;
    return;
  }
  if (ref[p].Child < 0)
  {
    ref[p].Child = child_idx;
  }
  else
  {
    p = ref[p].Child;
    while (ref[p].Sibling > -1)
    {
      p = ref[p].Sibling;
    }
    ref[p].Sibling = child_idx;
  }
}

static void test_set_parent_flat_directory(void)
{
  const long children = 50000;
  const long count = 1 + children;
  init_tree_for_set_parent(count + 1);
  uploadtree_tablename = "uploadtree_4309";

  Tree[0].UploadtreePk = 1;
  FO_ASSERT_FATAL(PkIndexInsert(1, 0) == 0);
  TreeSet = 1;
  for (long i = 0; i < children; ++i)
  {
    FO_ASSERT_FATAL(SetParent(1, 2 + i) == 0);
  }
  FreeTreeIndex();

  TreeSize = count;
  FO_ASSERT_FATAL(TreeSet == count);
  FO_ASSERT(Tree[0].Child == 1);
  for (long i = 1; i < count; ++i)
  {
    FO_ASSERT(Tree[i].UploadtreePk == 1 + i);
    FO_ASSERT(Tree[i].Child == -1);
    FO_ASSERT(Tree[i].Sibling == (i + 1 < count ? i + 1 : -1));
  }

  run_walk();
  for (long i = 1; i < count; ++i)
  {
    assert_range(i, 2 * i, 2 * i + 1);
  }
}

static void test_set_parent_bfs_tree(void)
{
  const long dirs = 200;
  const long files = 10;
  const long count = 1 + dirs + dirs * files;
  uploadtree *ref = calloc(count + 1, sizeof(*ref));
  FO_ASSERT_PTR_NOT_NULL_FATAL(ref);
  reset_reference_tree(ref, count + 1);
  init_tree_for_set_parent(count + 1);

  ref[0].UploadtreePk = 1;
  long ref_set = 1;
  Tree[0].UploadtreePk = 1;
  FO_ASSERT_FATAL(PkIndexInsert(1, 0) == 0);
  TreeSet = 1;

  for (long i = 0; i < dirs; ++i)
  {
    ref_set_parent(ref, &ref_set, 1, 2 + i);
    FO_ASSERT_FATAL(SetParent(1, 2 + i) == 0);
  }
  for (long i = 0; i < dirs; ++i)
  {
    long dp = 2 + i;
    for (long j = 0; j < files; ++j)
    {
      long child = 2 + dirs + i * files + j;
      ref_set_parent(ref, &ref_set, dp, child);
      FO_ASSERT_FATAL(SetParent(dp, child) == 0);
    }
  }
  FreeTreeIndex();

  assert_tree_matches_reference(ref, count);
  TreeSize = count;
  run_walk();
  free(ref);
}

static void test_set_parent_dfs_tree(void)
{
  const long dirs = 150;
  const long files = 10;
  const long count = 1 + dirs + dirs * files;
  uploadtree *ref = calloc(count + 1, sizeof(*ref));
  FO_ASSERT_PTR_NOT_NULL_FATAL(ref);
  reset_reference_tree(ref, count + 1);
  init_tree_for_set_parent(count + 1);

  ref[0].UploadtreePk = 1;
  long ref_set = 1;
  Tree[0].UploadtreePk = 1;
  FO_ASSERT_FATAL(PkIndexInsert(1, 0) == 0);
  TreeSet = 1;

  for (long i = 0; i < dirs; ++i)
  {
    long dp = (i == 0) ? 1 : (2 + (i - 1) * (files + 1));
    long dchild = 2 + i * (files + 1);
    ref_set_parent(ref, &ref_set, dp, dchild);
    FO_ASSERT_FATAL(SetParent(dp, dchild) == 0);
    for (long j = 0; j < files; ++j)
    {
      ref_set_parent(ref, &ref_set, dchild, dchild + 1 + j);
      FO_ASSERT_FATAL(SetParent(dchild, dchild + 1 + j) == 0);
    }
  }
  FreeTreeIndex();

  assert_tree_matches_reference(ref, count);
  TreeSize = count;
  run_walk();
  free(ref);
}

static void test_set_parent_interleaved_parents(void)
{
  const long dirs = 32;
  const long files_per_dir = 8;
  const long count = 1 + dirs + dirs * files_per_dir;
  uploadtree *ref = calloc(count + 1, sizeof(*ref));
  FO_ASSERT_PTR_NOT_NULL_FATAL(ref);
  reset_reference_tree(ref, count + 1);
  init_tree_for_set_parent(count + 1);

  ref[0].UploadtreePk = 10;
  long ref_set = 1;
  Tree[0].UploadtreePk = 10;
  FO_ASSERT_FATAL(PkIndexInsert(10, 0) == 0);
  TreeSet = 1;

  for (long i = 0; i < dirs; ++i)
  {
    long dir_pk = 100 + i * 3;
    ref_set_parent(ref, &ref_set, 10, dir_pk);
    FO_ASSERT_FATAL(SetParent(10, dir_pk) == 0);
  }
  /* Round-robin across directories so LastParentId misses on every call. */
  for (long j = 0; j < files_per_dir; ++j)
  {
    for (long i = 0; i < dirs; ++i)
    {
      long dir_pk = 100 + i * 3;
      long file_pk = 1000 + j * dirs + i;
      ref_set_parent(ref, &ref_set, dir_pk, file_pk);
      FO_ASSERT_FATAL(SetParent(dir_pk, file_pk) == 0);
    }
  }
  FreeTreeIndex();

  assert_tree_matches_reference(ref, count);
  TreeSize = count;
  assert_recursive_parity();
  free(ref);
}

static void test_set_parent_missing_parent_placeholder(void)
{
  /* Root 100, then child 200 whose parent 999 is not yet in Tree[],
   * followed by another child 201 of placeholder 999.
   */
  const long capacity = 6;
  uploadtree ref[6];
  reset_reference_tree(ref, capacity);
  init_tree_for_set_parent(capacity);

  ref[0].UploadtreePk = 100;
  long ref_set = 1;
  Tree[0].UploadtreePk = 100;
  FO_ASSERT_FATAL(PkIndexInsert(100, 0) == 0);
  TreeSet = 1;

  ref_set_parent(ref, &ref_set, 999, 200);
  FO_ASSERT_FATAL(SetParent(999, 200) == 0);
  ref_set_parent(ref, &ref_set, 999, 201);
  FO_ASSERT_FATAL(SetParent(999, 201) == 0);
  ref_set_parent(ref, &ref_set, 999, 202);
  FO_ASSERT_FATAL(SetParent(999, 202) == 0);
  ref_set_parent(ref, &ref_set, 100, 300);
  FO_ASSERT_FATAL(SetParent(100, 300) == 0);
  FreeTreeIndex();

  assert_tree_matches_reference(ref, ref_set);
  FO_ASSERT(Tree[2].UploadtreePk == 999);
  FO_ASSERT(Tree[2].Child == 1);
  FO_ASSERT(Tree[1].Sibling == 3);
  FO_ASSERT(Tree[3].Sibling == 4);
  FO_ASSERT(Tree[4].Sibling == -1);
  FO_ASSERT(Tree[0].Child == 5);

  /* Walk placeholder 999 (idx 2) and its three attached children (idx 1, 3, 4).
   * Do not call run_walk() because the 4 visited nodes are non-contiguous
   * in Tree[] (indices 2, 1, 3, 4 rather than 0..3).
   */
  TreeSize = 4;
  WalkTree(2, 0);
  FO_ASSERT_FATAL(update_count == 4);
  FO_ASSERT(clear_count == 4);
  FO_ASSERT(heart_count == 4);
  FO_ASSERT(g_atomic_int_get(&items_processed) == 4);
  FO_ASSERT(SetNum == 8);
  qsort(actual, 4, sizeof(*actual), compare_pk);
  assert_range(2, 1, 8); /* placeholder 999 */
  assert_range(1, 2, 3); /* child 200 */
  assert_range(3, 4, 5); /* child 201 */
  assert_range(4, 6, 7); /* child 202 */
}

static void test_set_parent_zero_parent(void)
{
  uploadtree ref[4];
  reset_reference_tree(ref, 4);
  init_tree_for_set_parent(4);

  ref[0].UploadtreePk = 1;
  long ref_set = 1;
  Tree[0].UploadtreePk = 1;
  FO_ASSERT_FATAL(PkIndexInsert(1, 0) == 0);
  TreeSet = 1;

  ref_set_parent(ref, &ref_set, 0, 2);
  FO_ASSERT_FATAL(SetParent(0, 2) == 0);
  ref_set_parent(ref, &ref_set, 1, 3);
  FO_ASSERT_FATAL(SetParent(1, 3) == 0);
  FreeTreeIndex();

  assert_tree_matches_reference(ref, ref_set);
  FO_ASSERT(Tree[0].Child == 2);
  FO_ASSERT(Tree[1].UploadtreePk == 2);
  FO_ASSERT(Tree[1].Child == -1);
  FO_ASSERT(Tree[1].Sibling == -1);
}

static void test_set_parent_multiple_roots(void)
{
  uploadtree ref[8];
  reset_reference_tree(ref, 8);
  init_tree_for_set_parent(8);

  long ref_set = 0;
  for (long r = 0; r < 3; ++r)
  {
    long pk = 10 + r;
    ref[ref_set++].UploadtreePk = pk;
    Tree[TreeSet].UploadtreePk = pk;
    FO_ASSERT_FATAL(PkIndexInsert(pk, TreeSet) == 0);
    TreeSet++;
  }

  ref_set_parent(ref, &ref_set, 10, 20);
  FO_ASSERT_FATAL(SetParent(10, 20) == 0);
  ref_set_parent(ref, &ref_set, 12, 21);
  FO_ASSERT_FATAL(SetParent(12, 21) == 0);
  ref_set_parent(ref, &ref_set, 11, 22);
  FO_ASSERT_FATAL(SetParent(11, 22) == 0);
  ref_set_parent(ref, &ref_set, 10, 23);
  FO_ASSERT_FATAL(SetParent(10, 23) == 0);
  ref_set_parent(ref, &ref_set, 12, 24);
  FO_ASSERT_FATAL(SetParent(12, 24) == 0);
  FreeTreeIndex();

  assert_tree_matches_reference(ref, ref_set);
  FO_ASSERT(Tree[0].Child == 3);
  FO_ASSERT(Tree[3].Sibling == 6);
  FO_ASSERT(Tree[1].Child == 5);
  FO_ASSERT(Tree[2].Child == 4);
  FO_ASSERT(Tree[4].Sibling == 7);
}

static void test_pk_index_grow(void)
{
  /* InitTreeIndex(4) allocates initial PkIndexCap = 16; inserting 20 distinct
   * keys crosses load factor 0.5 and forces PkIndexGrow() to double capacity.
   */
  FO_ASSERT_FATAL(InitTreeIndex(4) == 0);
  size_t initial_cap = PkIndexCap;
  FO_ASSERT_FATAL(initial_cap == 16);

  for (long i = 0; i < 20; ++i)
  {
    FO_ASSERT_FATAL(PkIndexInsert(1000 + i * 17, i) == 0);
  }
  FO_ASSERT_FATAL(PkIndexCap > initial_cap);
  FO_ASSERT_FATAL(PkIndexCount == 20);

  for (long i = 0; i < 20; ++i)
  {
    FO_ASSERT_FATAL(PkIndexLookup(1000 + i * 17) == i);
  }
  /* Duplicate insert must preserve the first index even after resizing. */
  FO_ASSERT_FATAL(PkIndexInsert(1000, 999) == 0);
  FO_ASSERT_FATAL(PkIndexLookup(1000) == 0);
  FO_ASSERT_FATAL(PkIndexLookup(999999) == -1);
  FreeTreeIndex();
}

static void test_set_parent_standalone_fallback(void)
{
  /* Call SetParent() without InitTreeIndex() so PkIndex == NULL and
   * LastChild == NULL, exercising the linear/fallback paths.
   */
  const long capacity = 8;
  uploadtree ref[8];
  reset_reference_tree(ref, capacity);
  FreeTreeIndex();
  FO_ASSERT_PTR_NULL_FATAL(PkIndex);
  FO_ASSERT_PTR_NULL_FATAL(LastChild);

  TreeSize = capacity;
  Tree = calloc(capacity, sizeof(*Tree));
  FO_ASSERT_PTR_NOT_NULL_FATAL(Tree);
  reset_reference_tree(Tree, capacity);

  ref[0].UploadtreePk = 1;
  long ref_set = 1;
  Tree[0].UploadtreePk = 1;
  TreeSet = 1;

  ref_set_parent(ref, &ref_set, 1, 2);
  FO_ASSERT_FATAL(SetParent(1, 2) == 0);
  ref_set_parent(ref, &ref_set, 1, 3);
  FO_ASSERT_FATAL(SetParent(1, 3) == 0);
  ref_set_parent(ref, &ref_set, 2, 4);
  FO_ASSERT_FATAL(SetParent(2, 4) == 0);
  ref_set_parent(ref, &ref_set, 99, 5);
  FO_ASSERT_FATAL(SetParent(99, 5) == 0);
  ref_set_parent(ref, &ref_set, 99, 6);
  FO_ASSERT_FATAL(SetParent(99, 6) == 0);
  FreeTreeIndex();

  assert_tree_matches_reference(ref, ref_set);
}

static void test_set_parent_consecutive_init_resets_cache(void)
{
  /* First tree puts pk=50 at index 0. Call InitTreeIndex() for the second tree
   * directly WITHOUT an intervening FreeTreeIndex() to verify cache reset.
   */
  uploadtree *tree1 = calloc(4, sizeof(*tree1));
  uploadtree *tree2 = calloc(5, sizeof(*tree2));
  FO_ASSERT_PTR_NOT_NULL_FATAL(tree1);
  FO_ASSERT_PTR_NOT_NULL_FATAL(tree2);
  reset_reference_tree(tree1, 4);
  reset_reference_tree(tree2, 5);

  Tree = tree1;
  FO_ASSERT_FATAL(InitTreeIndex(4) == 0);
  Tree[0].UploadtreePk = 50;
  FO_ASSERT_FATAL(PkIndexInsert(50, 0) == 0);
  TreeSet = 1;
  FO_ASSERT_FATAL(SetParent(50, 51) == 0);
  FO_ASSERT(tree1[0].Child == 1);

  /* Switch directly to tree2 without calling FreeTreeIndex(). */
  Tree = tree2;
  FO_ASSERT_FATAL(InitTreeIndex(5) == 0);
  Tree[0].UploadtreePk = 10;
  Tree[1].UploadtreePk = 20;
  Tree[2].UploadtreePk = 50;
  FO_ASSERT_FATAL(PkIndexInsert(10, 0) == 0);
  FO_ASSERT_FATAL(PkIndexInsert(20, 1) == 0);
  FO_ASSERT_FATAL(PkIndexInsert(50, 2) == 0);
  TreeSet = 3;
  FO_ASSERT_FATAL(SetParent(50, 99) == 0);
  FreeTreeIndex();

  FO_ASSERT(tree2[0].Child == -1);
  FO_ASSERT(tree2[1].Child == -1);
  FO_ASSERT(tree2[2].UploadtreePk == 50);
  FO_ASSERT(tree2[2].Child == 3);
  FO_ASSERT(tree2[3].UploadtreePk == 99);

  Tree = NULL;
  free(tree1);
  free(tree2);
}

static void test_set_parent_sequential_overlapping_ids(void)
{
  uploadtree *tree1 = calloc(4, sizeof(*tree1));
  uploadtree *tree2 = calloc(5, sizeof(*tree2));
  FO_ASSERT_PTR_NOT_NULL_FATAL(tree1);
  FO_ASSERT_PTR_NOT_NULL_FATAL(tree2);
  reset_reference_tree(tree1, 4);
  reset_reference_tree(tree2, 5);

  /* First tree puts pk=50 at index 0. */
  Tree = tree1;
  FO_ASSERT_FATAL(InitTreeIndex(4) == 0);
  Tree[0].UploadtreePk = 50;
  FO_ASSERT_FATAL(PkIndexInsert(50, 0) == 0);
  TreeSet = 1;
  FO_ASSERT_FATAL(SetParent(50, 51) == 0);
  FreeTreeIndex();
  FO_ASSERT(tree1[0].Child == 1);
  FO_ASSERT(tree1[1].UploadtreePk == 51);

  /* Build a second tree where pk=50 sits at index 2 after FreeTreeIndex(). */
  Tree = tree2;
  FO_ASSERT_FATAL(InitTreeIndex(5) == 0);
  Tree[0].UploadtreePk = 10;
  Tree[1].UploadtreePk = 20;
  Tree[2].UploadtreePk = 50;
  FO_ASSERT_FATAL(PkIndexInsert(10, 0) == 0);
  FO_ASSERT_FATAL(PkIndexInsert(20, 1) == 0);
  FO_ASSERT_FATAL(PkIndexInsert(50, 2) == 0);
  TreeSet = 3;
  FO_ASSERT_FATAL(SetParent(50, 99) == 0);
  FreeTreeIndex();

  FO_ASSERT(tree2[0].Child == -1);
  FO_ASSERT(tree2[1].Child == -1);
  FO_ASSERT(tree2[2].UploadtreePk == 50);
  FO_ASSERT(tree2[2].Child == 3);
  FO_ASSERT(tree2[3].UploadtreePk == 99);

  Tree = NULL;
  free(tree1);
  free(tree2);
}

static void test_set_parent_duplicate_pk_keeps_first(void)
{
  uploadtree ref[5];
  reset_reference_tree(ref, 5);
  init_tree_for_set_parent(5);

  ref[0].UploadtreePk = 10;
  long ref_set = 1;
  Tree[0].UploadtreePk = 10;
  FO_ASSERT_FATAL(PkIndexInsert(10, 0) == 0);
  TreeSet = 1;

  ref_set_parent(ref, &ref_set, 10, 10);
  FO_ASSERT_FATAL(SetParent(10, 10) == 0);
  ref_set_parent(ref, &ref_set, 10, 20);
  FO_ASSERT_FATAL(SetParent(10, 20) == 0);
  FreeTreeIndex();

  assert_tree_matches_reference(ref, ref_set);
  FO_ASSERT(Tree[0].Child == 1);
  FO_ASSERT(Tree[1].Sibling == 2);
}

static CU_TestInfo walk_tree_tests[] = {
  {"single node", test_single_node},
  {"siblings", test_siblings},
  {"mixed tree", test_mixed_tree},
  {"deep tree", test_deep_tree},
  {"generated tree", test_generated_tree},
  {"100000 siblings with bounded stack", test_wide_tree},
  {"SetParent flat directory 50000 siblings", test_set_parent_flat_directory},
  {"SetParent BFS multi-directory tree", test_set_parent_bfs_tree},
  {"SetParent DFS nested chain tree", test_set_parent_dfs_tree},
  {"SetParent interleaved parents", test_set_parent_interleaved_parents},
  {"SetParent missing parent placeholder", test_set_parent_missing_parent_placeholder},
  {"SetParent zero parent", test_set_parent_zero_parent},
  {"SetParent multiple roots", test_set_parent_multiple_roots},
  {"PkIndexGrow resizing and first-occurrence", test_pk_index_grow},
  {"SetParent standalone fallback without index", test_set_parent_standalone_fallback},
  {"SetParent consecutive InitTreeIndex resets cache", test_set_parent_consecutive_init_resets_cache},
  {"SetParent sequential overlapping IDs", test_set_parent_sequential_overlapping_ids},
  {"SetParent duplicate pk keeps first", test_set_parent_duplicate_pk_keeps_first},
  CU_TEST_INFO_NULL
};

static CU_SuiteInfo suites[] = {
  {"WalkTree", NULL, NULL, set_up, tear_down, walk_tree_tests},
  CU_SUITE_INFO_NULL
};

int main(int argc, char **argv)
{
  return focunit_main(argc, argv, "adj2nest", suites);
}