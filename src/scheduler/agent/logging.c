/*
 SPDX-FileCopyrightText: © 2010, 2011, 2012 Hewlett-Packard Development Company, L.P.

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * \file
 * \brief Log related operations
 */

/* local includes */
#include <event.h>
#include <logging.h>
#include <scheduler.h>

/* std library includes */
#define _GNU_SOURCE
#include <stdio.h>
#include <time.h>

/* unix includes */
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/* glib includes */
#include <glib.h>

/**
 * The main log, this is global because every function within the scheduler
 * should have access to the main log.
 */
log_t* main_log = NULL;

/* ************************************************************************** */
/* **** local functions ***************************************************** */
/* ************************************************************************** */

/**
 * Since events take a single parameter, we need to create a structure when more
 * than one parameter is necessary.
 */
typedef struct
{
    log_t* log;   ///< Log to use
    gchar* msg;   ///< Message to log
} log_event_args;

static void log_release(log_t* log);

/** Main logs replaced by a reload; kept until shutdown, see log_retire(). */
static GList* retired_logs = NULL;

/** Serialises writing and closing log files across threads. */
#if GLIB_CHECK_VERSION(2, 32, 0)
static GMutex write_lock;
#define WRITE_LOCK()   g_mutex_lock(&write_lock)
#define WRITE_UNLOCK() g_mutex_unlock(&write_lock)
#else
static GStaticMutex write_lock = G_STATIC_MUTEX_INIT;
#define WRITE_LOCK()   g_static_mutex_lock(&write_lock)
#define WRITE_UNLOCK() g_static_mutex_unlock(&write_lock)
#endif

/**
 * Event used to pass log messages to the main thread for processing instead of
 * processing them in a side thread. This is used so that prints will happen
 * in the correct order instead of intermixed.
 *
 * @param scheduler Related scheduler reference
 * @param pass  the arguments for the event
 */
static void log_event(scheduler_t* scheduler, log_event_args* pass)
{
  lprintf(pass->log, "%s", pass->msg);
  log_release(pass->log);
  g_free(pass->msg);
  g_free(pass);
}

/* ************************************************************************** */
/* **** logging functions *************************************************** */
/* ************************************************************************** */

/**
 * @brief Creates a new log
 *
 * This will open and set the parameters of a log_t type. This checks the name
 * given and checks if it is a directory. If it is a directory, it will try to
 * open a file named fossology.log inside the directory instead. If the file
 * cannot be opened, this will return NULL.
 *
 * @param log_name  The name or directory of the log file
 * @param pro_name  The name of the process printed to the log file, can be NULL
 * @param pro_pid   The pid of the process that this log file belongs to
 * @return          A new log_t structure
 */
log_t* log_new(gchar* log_name, gchar* pro_name, pid_t pro_pid)
{
  struct stat stats;
  log_t* ret = g_new0(log_t, 1);

  /* set the process name */
  if(pro_name == NULL)
    ret->pro_name = g_strdup(SCHE_PRONAME);
  else
    ret->pro_name = g_strdup(pro_name);
  ret->pro_pid = pro_pid;
  ret->refs = 1;

  /* set the logs name */
  if(strcmp(log_name, "stderr") != 0 && strcmp(log_name, "stdout") != 0 &&
      (stat(log_name, &stats) == 0) && S_ISDIR(stats.st_mode))
    ret->log_name = g_strdup_printf("%s/fossology.log", log_name);
  else
    ret->log_name = g_strdup(log_name);

  /* open the log file */
  if     (strcmp(ret->log_name, "stderr") == 0) { ret->log_file = stderr; }
  else if(strcmp(ret->log_name, "stdout") == 0) { ret->log_file = stdout; }
  else { ret->log_file = fopen(ret->log_name, "a"); }

  /* make sure that everything is valid */
  if(ret->log_file == NULL)
  {
    ERROR("could not open log file \"%s\"", ret->log_name);
    g_free(ret->pro_name);
    g_free(ret->log_name);
    return NULL;
  }

  return ret;
}

/**
 * @brief Creates a log file structure based on an already created FILE*
 *
 * @param log_file  The already existing FILE*
 * @param log_name  The name or directory of the log file
 * @param pro_name  The name of the process to write to the log file
 * @param pro_pid   The PID of the process to write to the log file
 * @return          A new log_t instance that can be used to write to
 */
log_t* log_new_FILE(FILE* log_file, gchar* log_name, gchar* pro_name, pid_t pro_pid)
{
  log_t* ret = g_new0(log_t, 1);

  if(pro_name == NULL)
    ret->pro_name = g_strdup(SCHE_PRONAME);
  else
    ret->pro_name = g_strdup(pro_name);
  ret->pro_pid = pro_pid;
  ret->refs = 1;

  ret->log_name = g_strdup(log_name);
  ret->log_file = log_file;

  V_JOB("NEW_LOG: log_name: \"%s\", pro_name: \"%s\", pro_pid: %d, log_file: %p\n",
      ret->log_name, ret->pro_name, ret->pro_pid, ret->log_file);

  return ret;
}

/**
 * @brief Drops one reference to a log, and frees it when none is left.
 *
 * @param log  the log to release
 */
static void log_release(log_t* log)
{
  if(!g_atomic_int_dec_and_test(&log->refs))
    return;

  if(log->pro_name) g_free(log->pro_name);
  if(log->log_name) g_free(log->log_name);

  WRITE_LOCK();
  if(log->log_file && log->log_file != stdout && log->log_file != stderr)
    fclose(log->log_file);
  if(log->log_file != stdout && log->log_file != stderr)
    log->log_file = NULL;
  WRITE_UNLOCK();

  log->pro_name = NULL;
  log->log_name = NULL;

  g_free(log);
}

/**
 * @brief Releases the owner's reference to a log.
 *
 * Messages that other threads queued for this log still hold a reference,
 * so the log is closed and freed only after the last of them is written.
 *
 * @param log  the log to destroy
 */
void log_destroy(log_t* log)
{
  log_release(log);
}

/**
 * @brief Retires a main log that a reload replaced.
 *
 * Other threads may still hold the old main_log pointer and take a reference
 * on it, so it is never freed before shutdown. Its file is closed now, and
 * any later message for it goes to the current main log.
 *
 * @param log  the replaced main log
 */
void log_retire(log_t* log)
{
  WRITE_LOCK();
  if(log->log_file && log->log_file != stdout && log->log_file != stderr)
    fclose(log->log_file);
  log->log_file = NULL;
  WRITE_UNLOCK();
  retired_logs = g_list_prepend(retired_logs, log);
}

/**
 * @brief Releases the main logs retired by reloads. Called at shutdown.
 */
void log_retired_free(void)
{
  g_list_free_full(retired_logs, (GDestroyNotify)log_release);
  retired_logs = NULL;
}

/**
 * @brief Main logging function.
 *
 * This will print the time stamp for the log and the
 * scheduler's pid, followed by whatever is to be printed to the log. This
 * function will also make sure that the log is open, and if it isn't open
 * it using whatever the log_name is currently set to. This should be used
 * almost identically to a normal printf
 *
 * @param log The log to print to
 * @param fmt The format for the printed data
 * @return 1 on success, 0 otherwise
 */
int lprintf(log_t* log, const char* fmt, ...)
{
  va_list args;
  int rc;

  if(!fmt) return 0;

  va_start(args, fmt);
  if(log == NULL || log->log_file == NULL)
  {
    rc = vlprintf(main_log, fmt, args);
  }
  else
  {
    rc = vlprintf(log, fmt, args);
  }
  va_end(args);

  return rc;
}

/**
 * @brief The provides the same functionality for lprintf as vprintf does for
 * printf.
 *
 * If somebody wanted to create a custom logging function, they could simply
 * use this function within a va_start va_end pair.
 *
 * @param log The log to print to
 * @param fmt The formatting string for the print
 * @param args The arguemtn for the print in and form of a va_list
 * @return 1 on success, 0 otherwise
 */
int vlprintf(log_t* log, const char* fmt, va_list args)
{
  /* whether the next text starts a new line; shared by all logs */
  static int n_line = 1;

  /* locals */
  time_t t = time(NULL);
  struct tm tm;
  char* tmp, * curr, * save = NULL;
  char time_buf[64];
  int e_line, ok = 1;

  if(!fmt) return 0;

  strftime(time_buf, sizeof(time_buf), "%F %T", localtime_r(&t, &tm));
  tmp = g_strdup_vprintf(fmt, args);
  e_line = tmp[0] != '\0' && tmp[strlen(tmp) - 1] == '\n';

  /* agent threads also log directly, so one message is written at a time */
  WRITE_LOCK();
  if(log && log->log_file == NULL)
    log = main_log;               /* a retired main log */
  if(!log || !log->log_file)
    ok = 0;

  curr = ok ? strtok_r(tmp, "\n", &save) : NULL;
  while(curr != NULL && ok)
  {
    if(n_line && fprintf(log->log_file, "%s %s [%d] :: ", time_buf,
        log->pro_name, log->pro_pid) <= 0)
      ok = 0;
    else if(fprintf(log->log_file, "%s", curr) <= 0)
      ok = 0;
    else
    {
      n_line = ((curr = strtok_r(NULL, "\n", &save)) != NULL);
      if(n_line && fprintf(log->log_file, "\n") <= 0)
        ok = 0;
    }
  }

  if(ok && e_line)
  {
    n_line = 1;
    if(fprintf(log->log_file, "\n") <= 0)
      ok = 0;
  }

  if(log && log->log_file)
    fflush(log->log_file);
  WRITE_UNLOCK();

  g_free(tmp);
  return ok;
}

/**
 * Function that allows for printing to the log file concurrently. This will
 * create an event that prints the log file instead of printing it itself. This
 * does have the disadvantage that two call of clprintf right next to each other
 * will not necessarily fall next to each other in the log.
 *
 * @param log  The log to print to
 * @param s_name  Name of the source file printing the log
 * @param s_line  Line number of the source file
 * @param fmt  The format string like any normal printf function
 * @return  If the printf was successful.
 */
int clprintf(log_t* log, char* s_name, uint16_t s_line, const char* fmt, ...)
{
  va_list args;
  int ret = 1;
  log_event_args* pass;

  if(!fmt) return 0;
  if(!log) return 0;

  va_start(args, fmt);
  if(g_thread_self() != main_thread)
  {
    pass = g_new0(log_event_args, 1);
    g_atomic_int_inc(&log->refs);
    pass->log = log;
    pass->msg = g_strdup_vprintf(fmt, args);
    event_signal_ext(log_event, pass, "log_event", s_name, s_line);
  }
  else
  {
    ret = vlprintf(log, fmt, args);
  }
  va_end(args);

  return ret;
}


