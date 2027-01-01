<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\UI\Page;

// Capture scheduling without creating uploads or jobs in a real database.
function JobAddUpload(...$args)
{
  $GLOBALS['vcsUploadCalls']++;
  return 12;
}

function JobAddJob(...$args)
{
  return 34;
}

function JobQueueAdd($jobId, $agent, $args, ...$unused)
{
  $GLOBALS['vcsJobArgs'] = $args;
  return 56;
}

function plugin_find_id($name)
{
  return $name;
}
