/*
 SPDX-FileCopyrightText: © 2013 Hewlett-Packard Development Company, L.P.

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * \file
 * \brief Unit test for scheduler operations
 */

/* include functions to test */
#include <testRun.h>

/* scheduler includes */
#include <agent.h>
#include <host.h>
#include <job.h>
#include <scheduler.h>
#include <utils.h>

/**
 * Local function for testing data prepare
 */
int Prepare_Testing_Data_Scheduler(scheduler_t * scheduler)
{
  return Prepare_Testing_Data(scheduler);
}


/* ************************************************************************** */
/* **** scheduler function tests ******************************************** */
/* ************************************************************************** */

/**
 * \brief Test for scheduler_sig_handle()
 * \test
 * -# Initialize scheduler and database
 * -# Call scheduler_sig_handle() and scheduler_signal()
 */
void test_scheduler_sig_handle()
{
  scheduler_t* scheduler;

  scheduler = scheduler_init(testdb, NULL);

  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL(scheduler->db_conn);

  scheduler_sig_handle(1);
  scheduler_signal(scheduler);

  scheduler_destroy(scheduler);
}

/**
 * \brief Test for string_is_num()
 * \test
 * -# Call string_is_num() on a text, the return should be 0 (FALSE)
 * -# Call string_is_num() on a number, the return should be 1 (TRUE)
 */
void test_string_is_num()
{
  int res = 0;
  char* str = "a";
  char* str1 = "1";

  res = string_is_num(str);
  FO_ASSERT_EQUAL(res, 0);

  res = string_is_num(str1);
  FO_ASSERT_EQUAL(res, 1);
}

/**
 * \brief Test for scheduler_daemonize()
 * \test
 * -# Initialize scheduler and database
 * -# Call scheduler_daemonize(), the return should be OK
 * -# Call kill_scheduler(), the return should be -1
 */
void test_scheduler_daemonize()
{
  scheduler_t* scheduler;
  int res = 0;

  scheduler = scheduler_init(testdb, NULL);

  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL(scheduler->db_conn);

  res = scheduler_daemonize(scheduler);
  FO_ASSERT_EQUAL(res, 0);

  res = kill_scheduler(1);
  FO_ASSERT_EQUAL(res, -1);

  scheduler_destroy(scheduler);
}

/**
 * \brief Test for scheduler_clear_config()
 * \test
 * -# Initialize scheduler and database
 * -# Call scheduler_clear_config()
 * -# Check for config pointers to be NULL
 */
void test_scheduler_clear_config()
{
  scheduler_t* scheduler;

  scheduler = scheduler_init(testdb, NULL);

  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL(scheduler->db_conn);

  scheduler_clear_config(scheduler);
  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  FO_ASSERT_PTR_NULL(scheduler->host_queue);
  FO_ASSERT_PTR_NULL(scheduler->host_url);
  FO_ASSERT_PTR_NULL(scheduler->email_subject);
  FO_ASSERT_PTR_NULL(scheduler->sysconfig);

  scheduler_destroy(scheduler);
}
/*
void test_database_update_job()
{
  scheduler_t* scheduler;
  job_t* job;
  arg_int* params;
  int jq_pk;
  job_t tmp_job;

  scheduler = scheduler_init(testdb, NULL);

  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL(scheduler->db_conn);

  jq_pk = Prepare_Testing_Data(scheduler);

  params = g_new0(arg_int, 1);
  params->second = jq_pk;
  params->first = g_tree_lookup(scheduler->job_list, &params->second);
  job = params->first;
  if(params->first == NULL)
  {
    tmp_job.id             = params->second;
    tmp_job.status         = JB_NOT_AVAILABLE;
    tmp_job.running_agents = NULL;
    tmp_job.message        = NULL;

    job = &tmp_job;
  }

  FO_ASSERT_STRING_EQUAL(job_status_strings[job->status], "JOB_NOT_AVAILABLE");
  database_update_job(scheduler, job, JB_PAUSED);
  //job = g_tree_lookup(scheduler->job_list, &params->second);
  FO_ASSERT_STRING_EQUAL(job_status_strings[job->status], "JOB_NOT_AVAILABLE");

  g_free(params);
  scheduler_destroy(scheduler);
}

void test_database_job()
{
  scheduler_t* scheduler;
  job_t* job;
  arg_int* params;
  int jq_pk;
  job_t tmp_job;

  scheduler = scheduler_init(testdb, NULL);

  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL(scheduler->db_conn);

  jq_pk = Prepare_Testing_Data(scheduler);

  params = g_new0(arg_int, 1);
  params->second = jq_pk;
  params->first = g_tree_lookup(scheduler->job_list, &params->second);
  job = params->first;
  if(params->first == NULL)
  {
    tmp_job.id             = params->second;
    tmp_job.status         = JB_NOT_AVAILABLE;
    tmp_job.running_agents = NULL;
    tmp_job.message        = NULL;

    job = &tmp_job;
  }

  FO_ASSERT_STRING_EQUAL(job_status_strings[job->status], "JOB_NOT_AVAILABLE");

  printf("jq: %d\n", jq_pk);
  database_job_processed(jq_pk, 2);
  database_job_log(jq_pk, "test log");
  database_job_priority(scheduler, job, 1);

  g_free(params);
  scheduler_destroy(scheduler);
}

void test_email_notify()
{
  scheduler_t* scheduler;
  job_t* job;
  int jq_pk;

  scheduler = scheduler_init(testdb, NULL);

  FO_ASSERT_PTR_NULL(scheduler->db_conn);
  database_init(scheduler);
  email_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL(scheduler->db_conn);

  jq_pk = Prepare_Testing_Data(scheduler);
  job = job_init(scheduler->job_list, scheduler->job_queue, "ununpack", "localhost", -1, 0, 0, 0, NULL);
  job->id = jq_pk;

  database_update_job(scheduler, job, JB_FAILED);
  FO_ASSERT_STRING_EQUAL(job_status_strings[job->status], "JOB_CHECKEDOUT");

  scheduler_destroy(scheduler);
}
*/
/**
 * Scheduler with one free host and one agent type. No agent process is ever
 * spawned: the agent type is either at its limit (max 0) or invalidated.
 */
static scheduler_t* queued_job_scheduler(int max, int special)
{
  scheduler_t* scheduler = scheduler_init(testdb, NULL);

  database_init(scheduler);
  FO_ASSERT_PTR_NOT_NULL(scheduler->db_conn);
  add_meta_agent(scheduler->meta_agents, "queued_test", "echo", max,
      special | SAG_NOEMAIL);
  host_insert(host_init("test_host", "localhost", ".", 1), scheduler);
  scheduler->s_pause = FALSE;

  return scheduler;
}

static arg_int* job_params(job_t* job)
{
  arg_int* params = g_new0(arg_int, 1);
  params->first = job;
  params->second = job->id;
  return params;
}

/**
 * \brief A job cancelled while waiting in the queue is never started
 * \test
 * -# Queue a job and call job_fail_event(), as the "kill" command does
 * -# Call scheduler_update(), the job must be gone from the queue and job list
 */
void test_scheduler_killed_queued_job()
{
  scheduler_t* scheduler = queued_job_scheduler(0, 0);
  int jq_pk = 900001;
  job_t* job = job_init(scheduler->job_list, scheduler->job_queue,
      "queued_test", NULL, jq_pk, 0, 1, 1, 0, NULL);

  job->message = g_strdup("Killed by user");
  job_fail_event(scheduler, job);
  scheduler_update(scheduler);

  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 0);
  FO_ASSERT_PTR_NULL(g_tree_lookup(scheduler->job_list, &jq_pk));

  scheduler_destroy(scheduler);
}

/**
 * \brief A job paused while waiting in the queue starts only after a restart
 * \test
 * -# Queue a job, pause it and call scheduler_update(), it must stay queued
 * -# Restart it, it must be a CHECKEDOUT job again, waiting for an agent
 * -# Make the agent type available, the job must be dispatched
 */
void test_scheduler_paused_queued_job()
{
  scheduler_t* scheduler = queued_job_scheduler(-1, 0);
  meta_agent_t* meta = g_tree_lookup(scheduler->meta_agents, "queued_test");
  int jq_pk = 900002;
  job_t* job = job_init(scheduler->job_list, scheduler->job_queue,
      "queued_test", NULL, jq_pk, 0, 1, 1, 0, NULL);

  /* dispatching an invalidated agent type removes the job without a process */
  meta->valid = FALSE;
  job_pause_event(scheduler, job_params(job));
  scheduler_update(scheduler);

  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 1);
  FO_ASSERT_PTR_NOT_NULL_FATAL(g_tree_lookup(scheduler->job_list, &jq_pk));
  FO_ASSERT_EQUAL(job->status, JB_PAUSED);

  meta->max_run = 0;
  job_restart_event(scheduler, job_params(job));
  scheduler_update(scheduler);
  FO_ASSERT_EQUAL(job->status, JB_CHECKEDOUT);

  meta->max_run = -1;
  scheduler_update(scheduler);
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 0);
  FO_ASSERT_PTR_NULL(g_tree_lookup(scheduler->job_list, &jq_pk));

  scheduler_destroy(scheduler);
}

/**
 * \brief An exclusive job held back by the scheduler can also be paused
 * \test
 * -# Queue an exclusive job while another job is active, so it is held
 * -# Pause it and let the other job finish, it must return to the queue
 */
void test_scheduler_paused_held_job()
{
  scheduler_t* scheduler = queued_job_scheduler(-1, SAG_EXCLUSIVE);
  meta_agent_t* meta = g_tree_lookup(scheduler->meta_agents, "queued_test");
  int blocker_id = -1;
  int jq_pk = 900003;
  job_t* job;

  /* a startup job (negative id) counts as active */
  job_init(scheduler->job_list, scheduler->job_queue, "queued_test", NULL,
      blocker_id, 0, 0, 0, 10, NULL);
  job = job_init(scheduler->job_list, scheduler->job_queue, "queued_test", NULL,
      jq_pk, 0, 1, 1, -10, NULL);
  meta->valid = FALSE;
  scheduler_update(scheduler);
  /* popped from the queue and held (negative ids are never queued) */
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 0);

  job_pause_event(scheduler, job_params(job));
  g_tree_remove(scheduler->job_list, &blocker_id);
  scheduler_update(scheduler);

  FO_ASSERT_PTR_NOT_NULL_FATAL(g_tree_lookup(scheduler->job_list, &jq_pk));
  FO_ASSERT_EQUAL((int)g_sequence_get_length(scheduler->job_queue), 1);

  scheduler_destroy(scheduler);
}

/* ************************************************************************** */
/* **** suite declaration *************************************************** */
/* ************************************************************************** */

CU_TestInfo tests_scheduler[] =
{
    {"Test scheduler_sig_handle",       test_scheduler_sig_handle       },
    {"Test string is number",       test_string_is_num       },
//TODO not working  {"Test scheduler_daemonize",       test_scheduler_daemonize       },
    {"Test scheduler_clear_config",       test_scheduler_clear_config       },
    {"Test killed queued job",       test_scheduler_killed_queued_job       },
    {"Test paused queued job",       test_scheduler_paused_queued_job       },
    {"Test paused held exclusive job",       test_scheduler_paused_held_job       },
    CU_TEST_INFO_NULL
};




