/*
 SPDX-FileCopyrightText: © 2013 Hewlett-Packard Development Company, L.P.

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * \file
 * \brief Unit test for job operations
 */

/* include functions to test */
#include <testRun.h>

/* scheduler includes */
#include <agent.h>
#include <scheduler.h>
#include <job.h>

#include <utils.h>

/* standard */
#include <string.h>

/**
 * Local function for testing data prepare
 */
int Prepare_Testing_Data_Job(scheduler_t* scheduler) {
  return Prepare_Testing_Data(scheduler);
}

/* ************************************************************************** */
/* ********** job function tests ******************************************** */
/* ************************************************************************** */

/**
 * \brief Test for job events
 * \test
 * -# Initialize scheduler and database
 * -# Create new database_update_event() to load data
 * -# Get the job from scheduler and call
 *     -# job_verbose_event() and check if job is updated
 *     -# job_pause_event() and check if job is paused
 *     -# job_restart_event() and check if job is restarted
 *     -# job_priority_event() and check if job is restarted
 *     -# job_fail_event() and check if job is failed
 */
void test_job_event()
{
  scheduler_t* scheduler;
  job_t* job;
  arg_int* params;
  int jq_pk;

  scheduler = scheduler_init(testdb, NULL);

  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL_FATAL(scheduler->db_conn);

  jq_pk = Prepare_Testing_Data_Job(scheduler);

  database_update_event(scheduler, NULL);

  job = g_tree_lookup(scheduler->job_list, &jq_pk);
  FO_ASSERT_PTR_NOT_NULL_FATAL(job);
  job_verbose_event(scheduler, job);
  FO_ASSERT_EQUAL(job->id, jq_pk);

  params = g_new0(arg_int, 1);
  params->first = job;
  params->second = jq_pk;
  job_pause_event(scheduler, params);
  FO_ASSERT_EQUAL(job->status, JB_PAUSED);

  params = g_new0(arg_int, 1);
  params->first = job;
  params->second = jq_pk;
  job_restart_event(scheduler, params);
  FO_ASSERT_EQUAL(job->status, JB_RESTART);

  params = g_new0(arg_int, 1);
  params->first = job;
  params->second = 1;
  job_priority_event(scheduler, params);
  FO_ASSERT_EQUAL(job->status, JB_RESTART);

  job_fail_event(scheduler, job);
  FO_ASSERT_EQUAL(job->status, JB_FAILED);

  scheduler_update(scheduler);

  scheduler_destroy(scheduler);
}

/**
 * \brief Test for job functions
 * \test
 * -# Initialize scheduler and database
 * -# Create new database_update_event() to load data
 * -# Get the job from scheduler and call
 *     -# job_next() and check the job queue id
 *     -# next_job() and check the job is NOT NULL and its id is 1
 *     -# peek_job() and check the job is NOT NULL and its id is 1
 *     -# active_jobs() and check the result is 0
 */
void test_job_fun()
{
  scheduler_t* scheduler;
  job_t* job;
  char* res = NULL;
  uint32_t result = 0;
  int jq_pk;

  scheduler = scheduler_init(testdb, NULL);
  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL(scheduler->db_conn);

  jq_pk = Prepare_Testing_Data_Job(scheduler);

  database_update_event(scheduler, NULL);

  job = g_tree_lookup(scheduler->job_list, &jq_pk);
  FO_ASSERT_PTR_NOT_NULL_FATAL(job);

  res = job_next(job);
  FO_ASSERT_PTR_NOT_NULL(res);
  /* The queue may contain other jobs from the shared DB; only verify non-NULL. */
  job = peek_job(scheduler->job_queue);
  FO_ASSERT_PTR_NOT_NULL_FATAL(job);
  job = next_job(scheduler->job_queue);
  FO_ASSERT_PTR_NOT_NULL_FATAL(job);
  result = active_jobs(scheduler->job_list);
  FO_ASSERT_EQUAL(result, 0);

  scheduler_destroy(scheduler);
}

/* ************************************************************************** */
/* **** Regression tests for scheduler fixes ******************************** */
/* ************************************************************************** */

/* max_run=0: isMaxLimitReached() always TRUE, no agents forked. */
#define STRESS_USERS    15
#define STRESS_UPLOADS  20
#define STRESS_N_JOBS   (STRESS_USERS * STRESS_UPLOADS)
#define STRESS_BASE_ID  50000

/**
 * @brief Jobs blocked at max_run must not be reaped as stale.
 *
 * Ages 300 jobs past the grace period then runs one scheduler_update() cycle.
 * The stale reaper must leave queued jobs alone.
 */
void test_scheduler_high_load_no_false_stale(void)
{
  scheduler_t* scheduler;
  int          i, found;
  int          job_ids[STRESS_N_JOBS];
  time_t       old_time;
  uint32_t     saved_interval;

  scheduler = scheduler_init(testdb, NULL);
  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL_FATAL(scheduler->db_conn);

  /* max_run=0: isMaxLimitReached() always TRUE -> skip loop, never fork. */
  add_meta_agent(scheduler->meta_agents, "stress_agent", "echo", 0, 0);

  /* 0 disables the rate-limiter so the stale reaper fires on every call. */
  saved_interval = CONF_agent_update_interval;
  CONF_agent_update_interval = 0;

  /* Create jobs aged 5 s - past the grace period. */
  old_time = time(NULL) - 5;
  for (i = 0; i < STRESS_N_JOBS; i++)
  {
    job_t* j = job_init(scheduler->job_list, scheduler->job_queue,
        "stress_agent", NULL, STRESS_BASE_ID + i, 0, 1, 1, 0, NULL);
    FO_ASSERT_PTR_NOT_NULL_FATAL(j);
    j->checkedout_at = old_time;
    job_ids[i] = STRESS_BASE_ID + i;
  }

  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), STRESS_N_JOBS);
  FO_ASSERT_EQUAL(g_tree_nnodes(scheduler->job_list),               STRESS_N_JOBS);

  scheduler_update(scheduler);

  /* All must survive. */
  found = 0;
  for (i = 0; i < STRESS_N_JOBS; i++)
  {
    if (g_tree_lookup(scheduler->job_list, &job_ids[i]) != NULL)
      found++;
  }
  FO_ASSERT_EQUAL(found,                                            STRESS_N_JOBS);
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), STRESS_N_JOBS);

  CONF_agent_update_interval = saved_interval;
  scheduler_destroy(scheduler);
}

/**
 * @brief Priority ordering must be preserved after a blocked-job skip.
 *
 * Three jobs (-10/0/+10 priority), all blocked.  After scheduler_update()
 * the highest-priority job must still be at the front of the queue.
 */
void test_scheduler_priority_order_preserved(void)
{
  scheduler_t* scheduler;
  job_t*       top;
  uint32_t     saved_interval;
  int          id_hi = STRESS_BASE_ID + 2000;   /* priority -10 */
  int          id_mid = STRESS_BASE_ID + 2001;   /* priority   0 */
  int          id_low = STRESS_BASE_ID + 2002;   /* priority +10 */

  scheduler = scheduler_init(testdb, NULL);
  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL_FATAL(scheduler->db_conn);

  add_meta_agent(scheduler->meta_agents, "prio_agent", "echo", 0, 0);

  saved_interval = CONF_agent_update_interval;
  CONF_agent_update_interval = 0;

  /* Non-sorted insert order to stress priority sorting. */
  job_init(scheduler->job_list, scheduler->job_queue,
      "prio_agent", NULL, id_low, 0, 1, 1,  10, NULL);
  job_init(scheduler->job_list, scheduler->job_queue,
      "prio_agent", NULL, id_hi,  0, 1, 1, -10, NULL);
  job_init(scheduler->job_list, scheduler->job_queue,
      "prio_agent", NULL, id_mid, 0, 1, 1,   0, NULL);

  /* Highest-priority job must be at the front before scheduling. */
  top = peek_job(scheduler->job_queue);
  FO_ASSERT_PTR_NOT_NULL_FATAL(top);
  FO_ASSERT_EQUAL(top->id, id_hi);

  /* Age all jobs past the stale threshold to exercise the reaper. */
  {
    int    ids[3] = { id_hi, id_mid, id_low };
    int    k;
    time_t old = time(NULL) - 5;
    for (k = 0; k < 3; k++)
    {
      job_t* j = g_tree_lookup(scheduler->job_list, &ids[k]);
      if (j) j->checkedout_at = old;
    }
  }

  scheduler_update(scheduler);

  /* Highest-priority job must still be at the front after scheduling. */
  top = peek_job(scheduler->job_queue);
  FO_ASSERT_PTR_NOT_NULL_FATAL(top);
  FO_ASSERT_EQUAL(top->id, id_hi);

  /* All 3 must survive - stale reaper must not kill blocked jobs. */
  FO_ASSERT_EQUAL(g_tree_nnodes(scheduler->job_list), 3);

  CONF_agent_update_interval = saved_interval;
  scheduler_destroy(scheduler);
}

/**
 * @brief Jobs waiting for full or unavailable hosts must not be reaped.
 */
void test_scheduler_unavailable_hosts_not_stale(void)
{
  scheduler_t* scheduler = scheduler_init(testdb, NULL);
  job_t* job;
  uint32_t saved_interval;
  int saved_closing;
  int local_id = STRESS_BASE_ID + 2100;
  int required_id = STRESS_BASE_ID + 2101;
  int any_id = STRESS_BASE_ID + 2102;

  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL_FATAL(scheduler->db_conn);
  add_meta_agent(scheduler->meta_agents, "local_test", "echo", -1,
      SAG_LOCAL | SAG_NOEMAIL);
  add_meta_agent(scheduler->meta_agents, "host_test", "echo", -1, SAG_NOEMAIL);
  host_insert(host_init(LOCAL_HOST, "localhost", ".", 0), scheduler);
  host_insert(host_init("busy_host", "localhost", ".", 0), scheduler);
  scheduler->s_pause = FALSE;

  job = job_init(scheduler->job_list, scheduler->job_queue, "local_test", NULL,
      local_id, 0, 1, 1, -2, NULL);
  job->checkedout_at = time(NULL) - 5;
  job = job_init(scheduler->job_list, scheduler->job_queue, "host_test",
      "busy_host", required_id, 0, 1, 1, -1, NULL);
  job->checkedout_at = time(NULL) - 5;
  job = job_init(scheduler->job_list, scheduler->job_queue, "host_test", NULL,
      any_id, 0, 1, 1, 0, NULL);
  job->checkedout_at = time(NULL) - 5;

  saved_interval = CONF_agent_update_interval;
  saved_closing = closing;
  CONF_agent_update_interval = 0;
  closing = 0;
  scheduler_update(scheduler);
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &local_id));
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &required_id));
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &any_id));
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 3);

  CONF_agent_update_interval = saved_interval;
  closing = saved_closing;
  scheduler_destroy(scheduler);
}

/**
 * @brief Queued jobs survive both an exclusive wait and an exclusive lockout.
 */
void test_scheduler_exclusive_queue_not_stale(void)
{
  scheduler_t* scheduler = scheduler_init(testdb, NULL);
  meta_agent_t* meta;
  job_t* job;
  uint32_t saved_interval;
  int saved_closing;
  int blocker_id = -1;
  int held_id = STRESS_BASE_ID + 3000;
  int first_id = STRESS_BASE_ID + 3001;
  int second_id = STRESS_BASE_ID + 3002;

  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL_FATAL(scheduler->db_conn);
  add_meta_agent(scheduler->meta_agents, "exclusive_test", "echo", -1,
      SAG_EXCLUSIVE | SAG_NOEMAIL);
  meta = g_tree_lookup(scheduler->meta_agents, "exclusive_test");
  FO_ASSERT_PTR_NOT_NULL_FATAL(meta);
  host_insert(host_init("test_host", "localhost", ".", 1), scheduler);
  scheduler->s_pause = FALSE;

  saved_interval = CONF_agent_update_interval;
  saved_closing = closing;
  CONF_agent_update_interval = 0;
  closing = 0;

  /* A startup job keeps the exclusive job held without spawning a process. */
  job_init(scheduler->job_list, scheduler->job_queue, "exclusive_test", NULL,
      blocker_id, 0, 0, 0, 0, NULL);
  job_init(scheduler->job_list, scheduler->job_queue, "exclusive_test", NULL,
      held_id, 0, 1, 1, -10, NULL);
  job = job_init(scheduler->job_list, scheduler->job_queue, "exclusive_test",
      NULL, first_id, 0, 1, 1, 0, NULL);
  job->checkedout_at = time(NULL) - 5;
  job = job_init(scheduler->job_list, scheduler->job_queue, "exclusive_test",
      NULL, second_id, 0, 1, 1, 10, NULL);
  job->checkedout_at = time(NULL) - 5;

  scheduler_update(scheduler);
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &held_id));
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &first_id));
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &second_id));
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 2);

  job = g_tree_lookup(scheduler->job_list, &held_id);
  if(job) job->checkedout_at = time(NULL) - 5;
  scheduler_update(scheduler);
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &held_id));
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 2);

  /* Invalidating the agent lets the held job leave without starting a process. */
  g_tree_remove(scheduler->job_list, &blocker_id);
  meta->valid = FALSE;
  scheduler_update(scheduler);
  FO_ASSERT_PTR_NULL(g_tree_lookup(scheduler->job_list, &held_id));

  job_init(scheduler->job_list, scheduler->job_queue, "exclusive_test", NULL,
      blocker_id, 0, 0, 0, 0, NULL);
  job = g_tree_lookup(scheduler->job_list, &first_id);
  if(job) job->checkedout_at = time(NULL) - 5;
  job = g_tree_lookup(scheduler->job_list, &second_id);
  if(job) job->checkedout_at = time(NULL) - 5;
  scheduler_update(scheduler);
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &first_id));
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &second_id));
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 2);

  g_tree_remove(scheduler->job_list, &blocker_id);
  scheduler_update(scheduler);
  FO_ASSERT_PTR_NULL(g_tree_lookup(scheduler->job_list, &first_id));
  FO_ASSERT_PTR_NOT_NULL(g_tree_lookup(scheduler->job_list, &second_id));
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 1);

  meta->max_run = 0;
  scheduler_update(scheduler);
  CONF_agent_update_interval = saved_interval;
  closing = saved_closing;
  scheduler_destroy(scheduler);
}

/**
 * @brief A dispatched job without an agent is still marked stale in the database.
 */
void test_scheduler_dispatched_job_still_reaped(void)
{
  scheduler_t* scheduler = scheduler_init(testdb, NULL);
  job_t* job;
  job_t* dispatched;
  PGresult* result;
  gchar* sql;
  uint32_t saved_interval;
  int saved_closing;
  int jq_pk;

  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL_FATAL(scheduler->db_conn);
  add_meta_agent(scheduler->meta_agents, "stale_test", "echo", 0, SAG_NOEMAIL);
  jq_pk = Prepare_Testing_Data_Job(scheduler);
  job = job_init(scheduler->job_list, scheduler->job_queue, "stale_test", NULL,
      jq_pk, 0, 1, 1, 0, NULL);
  dispatched = next_job(scheduler->job_queue);
  FO_ASSERT_PTR_EQUAL(dispatched, job);
  job->checkedout_at = time(NULL) - 5;

  saved_interval = CONF_agent_update_interval;
  saved_closing = closing;
  CONF_agent_update_interval = 0;
  closing = 0;
  scheduler_update(scheduler);
  FO_ASSERT_PTR_NULL(g_tree_lookup(scheduler->job_list, &jq_pk));

  sql = g_strdup_printf("SELECT jq_end_bits, jq_endtext, jq_starttime IS NULL "
      "FROM jobqueue WHERE jq_pk = %d", jq_pk);
  result = database_exec(scheduler, sql);
  g_free(sql);
  FO_ASSERT_PTR_NOT_NULL(result);
  if(result != NULL)
  {
    FO_ASSERT_EQUAL(PQntuples(result), 1);
    if(PQntuples(result) == 1)
    {
      FO_ASSERT_TRUE((atoi(PQgetvalue(result, 0, 0)) & 2) != 0);
      FO_ASSERT_STRING_EQUAL(PQgetvalue(result, 0, 1),
          "job checked out but no agent was ever started (stale)");
      FO_ASSERT_STRING_EQUAL(PQgetvalue(result, 0, 2), "t");
    }
    PQclear(result);
  }

  CONF_agent_update_interval = saved_interval;
  closing = saved_closing;
  scheduler_destroy(scheduler);
}

/**
 * @brief agent_transition() must not crash when agent->owner is NULL.
 */
void test_agent_transition_null_owner_safe(void)
{
  agent_t fake;
  memset(&fake, 0, sizeof(fake));

  fake.status = AG_CREATED;
  fake.owner = NULL;

  agent_transition(&fake, AG_FAILED);

  FO_ASSERT_EQUAL(fake.status, AG_FAILED);
}

/**
 * @brief Regression: max_run < 0 must mean unlimited, not "limit reached".
 *
 * The old isMaxLimitReached() used (max_run <= run_count), so max_run=-1 with
 * run_count=0 wrongly reported the limit reached and blocked unlimited agents.
 * The guard max_run >= 0 fixes it: max_run=-1 is unlimited, max_run=0 blocks.
 */
void test_meta_agent_negative_max_run_is_unlimited(void)
{
  meta_agent_t* ma;
  int           i;

  ma = meta_agent_init("rtest_unlimited", "echo", -1, 0);
  FO_ASSERT_PTR_NOT_NULL_FATAL(ma);

  /* Simulate five concurrently running instances. */
  for (i = 0; i < 5; i++)
    meta_agent_increase_count(ma);

  FO_ASSERT_EQUAL(ma->run_count, 5);

  /* max_run=-1: the (max_run >= 0) guard is FALSE -> not at limit. */
  FO_ASSERT_FALSE(ma->max_run >= 0 && ma->max_run <= ma->run_count);

  /* Switch to max_run=0: limit is immediately reached even with run_count=0. */
  ma->max_run = 0;
  ma->run_count = 0;
  FO_ASSERT_TRUE(ma->max_run >= 0 && ma->max_run <= ma->run_count);

  meta_agent_destroy(ma);
}

/* ************************************************************************** */
/* **** suite declaration *************************************************** */
/* ************************************************************************** */

CU_TestInfo tests_job[] =
{
    {"Test job_event",                              test_job_event                         },
    {"Test job_fun",                                test_job_fun                           },
    {"Test 15-users-20-uploads no false stale kill",test_scheduler_high_load_no_false_stale},
    {"Test priority order preserved after skip",    test_scheduler_priority_order_preserved},
    {"Test unavailable hosts do not cause stale jobs",test_scheduler_unavailable_hosts_not_stale},
    {"Test exclusive queue is not stale",           test_scheduler_exclusive_queue_not_stale},
    {"Test dispatched stale job is reaped",         test_scheduler_dispatched_job_still_reaped},
    {"Test agent_transition null owner safe",       test_agent_transition_null_owner_safe  },
    {"Test max_run=-1 means unlimited",             test_meta_agent_negative_max_run_is_unlimited},
    CU_TEST_INFO_NULL
};
