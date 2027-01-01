/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @file
 * @brief Test agent that does its work and finishes normally.
 *
 * It works briefly on each item, so reloads in the stress test find agents
 * still running. An item "slow" takes 25 seconds; it sends a heartbeat every
 * second, since the library only sends one every 30 seconds and the test
 * configuration kills an agent silent for 10.
 */

#include <libfossology.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char** argv)
{
  fo_scheduler_connect(&argc, argv, NULL);
  srand(getpid());
  char* item;
  int i;

  while((item = fo_scheduler_next()) != NULL)
  {
    if(strcmp(item, "slow") == 0)
      for(i = 0; i < 25; i++)
      {
        sleep(1);
        fo_scheduler_heart(1);
        raise(SIGALRM);          /* the library's heartbeat, sent now */
      }
    else
      usleep(200000 + rand() % 600000);
    fo_scheduler_heart(1);
  }
  fo_scheduler_disconnect(0);
  return 0;
}
