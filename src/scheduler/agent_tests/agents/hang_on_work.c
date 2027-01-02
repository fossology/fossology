/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @file
 * @brief Test agent that passes the startup test and hangs once it has work.
 *
 * It stops making progress, so the scheduler must kill it when its
 * heartbeat shows nothing processed.
 */

#include <libfossology.h>
#include <unistd.h>

int main(int argc, char** argv)
{
  fo_scheduler_connect(&argc, argv, NULL);
  if(fo_scheduler_next() != NULL)
    for(;;)
      pause();
  fo_scheduler_disconnect(0);
  return 0;
}
