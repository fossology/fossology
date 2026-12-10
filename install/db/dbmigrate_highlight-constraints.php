<?php
/*
 SPDX-FileCopyrightText: © 2026 Shaheem Azmal M MD

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 * @file
 * @brief Remove orphaned highlight rows before their foreign keys are added.
 *
 * highlight, highlight_bulk and highlight_kotoba had no foreign keys, so rows of
 * deleted uploads and of undone clearing decisions were left behind. The schema
 * now references their parents with ON DELETE CASCADE; adding those constraints
 * fails while orphans exist, so this runs before the schema is applied.
 */

use Fossology\Lib\Db\DbManager;

/**
 * @param DbManager $dbManager
 * @param boolean $verbose
 */
function Migrate_Highlight_Constraints($dbManager, $verbose)
{
  if (!$dbManager->existsTable('highlight') ||
    DB_ConstraintExists('highlight_kotoba_clearing_event_fk_fkey',
    $GLOBALS["SysConf"]["DBCONF"]["dbname"])) {
    return; // new install, or the constraints are in place already
  }
  $references = [
    ["highlight", "fl_fk", "license_file", "fl_pk"],
    ["highlight_bulk", "clearing_event_fk", "clearing_event", "clearing_event_pk"],
    ["highlight_bulk", "lrb_fk", "license_ref_bulk", "lrb_pk"],
    ["highlight_kotoba", "clearing_event_fk", "clearing_event", "clearing_event_pk"]
  ];
  echo "*** Removing orphaned highlights for new constraints ***\n";
  $total = 0;
  $dbManager->begin();
  try {
    foreach ($references as list($table, $column, $parent, $key)) {
      if (!$dbManager->existsTable($table) || !$dbManager->existsTable($parent)) {
        continue;
      }
      $row = $dbManager->getSingleRow("WITH deleted AS (
          DELETE FROM $table t WHERE t.$column IS NOT NULL AND NOT EXISTS (
            SELECT 1 FROM $parent p WHERE p.$key = t.$column)
          RETURNING 1)
        SELECT count(*) AS count FROM deleted", [],
        __FUNCTION__ . ".$table.$column");
      $total += intval($row['count']);
      if ($verbose) {
        echo "$table.$column: removed $row[count] rows\n";
      }
    }
    $dbManager->commit();
  } catch (Exception $e) {
    $dbManager->rollback();
    throw $e;
  }
  echo "Removed $total orphaned highlight rows\n";
}
