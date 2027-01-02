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
#include <scheduler.h>
#include <logging.h>
#include <event.h>
#include <string.h>
#include <unistd.h>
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

/**
 * \brief Test that a config reload keeps the meta agent and host of live agents
 * \test
 * -# Create a meta agent and a host, an agent registered in scheduler->agents
 *    and an agent that is still starting (counted but not registered yet)
 * -# Call scheduler_clear_config() twice, like two reloads in a row
 * -# Check that both agents can still use their meta agent and host
 * -# Destroy the agents and check that the retired objects are released
 */
void test_scheduler_clear_config_keeps_live_agent_objects()
{
  scheduler_t* scheduler;
  meta_agent_t* ma;
  host_t* host;
  agent_t* registered;
  agent_t* starting;

  scheduler = scheduler_init(testdb, NULL);
  add_meta_agent(scheduler->meta_agents, "copyright", "copyright", 1, 0);
  ma = g_tree_lookup(scheduler->meta_agents, "copyright");
  host = host_init("localhost", "localhost", "/tmp", 10);
  host_insert(host, scheduler);

  /* two agents as agent_init() leaves them: counted on their meta agent and host */
  registered = g_new0(agent_t, 1);
  registered->type = ma;
  registered->host = host;
  registered->pid = 424242;
  registered->from_parent = -1;
  registered->to_parent = -1;
  starting = g_new0(agent_t, 1);
  starting->type = ma;
  starting->host = host;
  starting->from_parent = -1;
  starting->to_parent = -1;
  ma->refs = 2;
  host->refs = 2;
  /* only one has reached agent_create_event() */
  g_tree_insert(scheduler->agents, &registered->pid, registered);

  scheduler_clear_config(scheduler);
  FO_ASSERT_EQUAL(g_tree_nnodes(scheduler->meta_agents), 0);
  FO_ASSERT_EQUAL(g_tree_nnodes(scheduler->host_list), 0);
  FO_ASSERT_EQUAL(g_list_length(scheduler->retired_meta_agents), 1);
  FO_ASSERT_EQUAL(g_list_length(scheduler->retired_hosts), 1);

  /* a second reload while both agents still exist */
  add_meta_agent(scheduler->meta_agents, "copyright", "copyright", 1, 0);
  host_insert(host_init("localhost", "localhost", "/tmp", 10), scheduler);
  scheduler_clear_config(scheduler);
  FO_ASSERT_EQUAL(g_list_length(scheduler->retired_meta_agents), 1);
  FO_ASSERT_EQUAL(g_list_length(scheduler->retired_hosts), 1);

  /* what agent_death_event() does with an agent's objects */
  FO_ASSERT_STRING_EQUAL(starting->type->name, "copyright");
  FO_ASSERT_STRING_EQUAL(registered->host->name, "localhost");
  registered->type->valid = 0;
  host_decrease_load(registered->host);

  g_tree_remove(scheduler->agents, &registered->pid);
  scheduler_release_retired(scheduler);
  /* the agent that is still starting keeps them alive */
  FO_ASSERT_EQUAL(g_list_length(scheduler->retired_meta_agents), 1);
  FO_ASSERT_EQUAL(g_list_length(scheduler->retired_hosts), 1);
  FO_ASSERT_STRING_EQUAL(starting->host->name, "localhost");

  agent_destroy(starting);
  scheduler_release_retired(scheduler);
  FO_ASSERT_PTR_NULL(scheduler->retired_meta_agents);
  FO_ASSERT_PTR_NULL(scheduler->retired_hosts);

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
/* ************************************************************************** */
/* **** suite declaration *************************************************** */
/* ************************************************************************** */

extern event_loop_t* event_loop_get();

static gpointer log_from_thread(gpointer log)
{
  con_printf((log_t*)log, "line from another thread\n");
  return NULL;
}

/* Runs the queued log events for one log; other events stay queued in order. */
static int run_log_events_for(log_t* log)
{
  GQueue keep = G_QUEUE_INIT;
  event_t* e;
  int ran = 0;

  while((e = g_async_queue_try_pop(event_loop_get()->queue)) != NULL)
  {
    /* log_event's argument starts with the log pointer */
    if(e->name && strcmp(e->name, "log_event") == 0 && *(log_t**)e->argument == log)
    {
      e->func(NULL, e->argument);
      event_destroy(e);
      ran++;
    }
    else
      g_queue_push_tail(&keep, e);
  }
  while((e = g_queue_pop_head(&keep)) != NULL)
    g_async_queue_push(event_loop_get()->queue, e);
  return ran;
}

static log_t* temp_log(gchar** path)
{
  gint fd = g_file_open_tmp("fo_log_XXXXXX", path, NULL);
  close(fd);
  return log_new_FILE(fopen(*path, "w"), "test", "test", 0);
}

static int file_has_line(const gchar* path)
{
  gchar* text = NULL;
  int found = g_file_get_contents(path, &text, NULL, NULL) &&
      strstr(text, "line from another thread") != NULL;
  g_free(text);
  return found;
}

/**
 * \brief A line queued by another thread outlives the log's owner
 * \test
 * -# Queue a line for a job log from a second thread, as agent threads do
 * -# Destroy the log, as job_destroy() does, before the line is written
 * -# Run the queued event: the line is written to that log's file
 */
void test_log_outlives_owner()
{
  gchar* path = NULL;
  log_t* log = temp_log(&path);
  GThread* t;
  int ran;

  main_thread = g_thread_self();
  t = g_thread_new("logger", log_from_thread, log);
  g_thread_join(t);

  log_destroy(log);
  /* the macro evaluates its argument twice, so call once */
  ran = run_log_events_for(log);
  FO_ASSERT_EQUAL(ran, 1);
  FO_ASSERT_TRUE(file_has_line(path));

  unlink(path);
  g_free(path);
  main_thread = NULL;
}

/**
 * \brief A line queued for a retired main log goes to the new main log
 * \test
 * -# Queue a line for the main log from a second thread
 * -# Retire the main log, as a reload does, and install a new one
 * -# Run the queued event: the line is written to the new main log
 */
void test_log_retired_main_log()
{
  gchar* old_path = NULL;
  gchar* new_path = NULL;
  log_t* saved = main_log;
  log_t* old_log = temp_log(&old_path);
  GThread* t;
  int ran;

  main_thread = g_thread_self();
  t = g_thread_new("logger", log_from_thread, old_log);
  g_thread_join(t);

  log_retire(old_log);
  main_log = temp_log(&new_path);
  ran = run_log_events_for(old_log);
  FO_ASSERT_EQUAL(ran, 1);
  fflush(main_log->log_file);
  FO_ASSERT_TRUE(file_has_line(new_path));
  FO_ASSERT_FALSE(file_has_line(old_path));

  log_destroy(main_log);
  main_log = saved;
  log_retired_free();
  unlink(old_path);
  unlink(new_path);
  g_free(old_path);
  g_free(new_path);
  main_thread = NULL;
}

CU_TestInfo tests_scheduler[] =
{
    {"Test scheduler_sig_handle",       test_scheduler_sig_handle       },
    {"Test string is number",       test_string_is_num       },
//TODO not working  {"Test scheduler_daemonize",       test_scheduler_daemonize       },
    {"Test scheduler_clear_config",       test_scheduler_clear_config       },
    {"Test scheduler_clear_config keeps live agent objects", test_scheduler_clear_config_keeps_live_agent_objects },
    {"Test a queued log line outlives the log owner", test_log_outlives_owner },
    {"Test a queued line for a retired main log", test_log_retired_main_log },
    CU_TEST_INFO_NULL
};




