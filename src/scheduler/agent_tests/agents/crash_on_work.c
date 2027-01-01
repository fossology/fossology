/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @file
 * @brief Test agent that passes the startup test and dies once it has work.
 *
 * It kills itself with SIGKILL, like an agent killed for using too much
 * memory, so the scheduler gets no BYE.
 */

#include <libfossology.h>
#include <signal.h>
#include <unistd.h>

int main(int argc, char** argv)
{
  fo_scheduler_connect(&argc, argv, NULL);
  if(fo_scheduler_next() != NULL)
    kill(getpid(), SIGKILL);
  fo_scheduler_disconnect(0);
  return 0;
}
