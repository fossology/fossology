<!--
SPDX-FileCopyrightText: © Fossology contributors

SPDX-License-Identifier: GPL-2.0-only
-->

# Maintagent — Quick Usage & When To Use

## Purpose

- `maintagent` is the FOSSology maintenance agent. It runs database and
  repository housekeeping tasks (vacuum/analyze, reindex, remove orphaned
  files/rows, clean logs, remove expired tokens, etc.).

## Behavioral notes

- `maintagent` uses session-local temporary tables and a multi-step approach
  for several operations (notably `removeUploads()`).
  This differs from the older maintagent code which often executed single-statement
  DELETEs with embedded sub-selects.

- Example (what `maintagent` does in `removeUploads()`):
  1. Create a session temp table `tmp_ids_<pid>(id bigint)`.
  2. Insert candidate IDs into that temp table via `INSERT ... SELECT ...`.
  3. Execute a `DELETE FROM upload USING tmp_ids_<pid> WHERE upload.upload_pk = tmp_ids_<pid>.id;` (join-delete).
  4. Drop the temp table.

- Why this matters:
  - Avoids large client-side `IN (...)` lists and repeated subqueries by
    moving the candidate set into a server-side temp table and using a
    join-based delete; this can improve performance and reduce client/DB
    parsing overhead for large ID sets.
  - Session-local temp tables reduce risk of cross-session collisions
    because the name embeds the process id and is dropped when done.
  - The multi-step approach may change locking/transaction characteristics
    compared with a single large SQL statement — evaluate in a staging
    environment if you have heavy concurrency or strict locking needs.

## Build

From repository root (CMake build):

```sh
cmake -S . -B build -G Ninja
cmake --build build --parallel
sudo cmake --install build
```

## Example invocations

- Routine non-slow maintenance:

```sh
./maintagent -a
```

- Run all maintenance (including slow operations):

```sh
./maintagent -A
```

- Vacuum and analyze the database:

```sh
./maintagent -D
```

- Reindex all tables (run in maintenance window):

```sh
./maintagent -I
```

- Remove uploads with no pfiles:

```sh
./maintagent -R
```

- Preview orphaned upload reassignment:

```sh
./maintagent -x
```

- Apply orphaned upload reassignment:

```sh
./maintagent -X
```

The orphan reassignment operation creates or reuses a top-level `lost+found`
folder. Preview mode does not change the database. Apply mode repairs missing
folder 1 and its mode-0 link, advances both folder sequences, creates or reuses
`lost+found`, updates its description and permission level, and adds mode-2
upload links. If no direct-child folder named `lost+found` exists, apply creates
it. If an unsuitable direct-child folder named `lost+found` already exists,
apply creates the lowest unused fallback name (`lost+found1`, `lost+found2`,
and so on) instead of changing that existing folder.
`-x` preview is non-mutating;
`-X` applies. Existing `-v`, `-a`, and `-A` behavior is unchanged,
and `-a`/`-A` do not run orphan reassignment implicitly.

Orphan candidates are active uploads with modes 100 or 104 that are not marked
for deletion, have no mode-2 folder assignment, have an existing configured
uploadtree table, and have a root uploadtree row with `parent IS NULL`.
Repeated apply runs add only still-orphaned uploads and do not duplicate
folder links.

The operation sets `lost+found` to `folder_perm=10`. Upload visibility may
still depend on existing `upload_clearing`, `perm_upload`, or `public_perm`
records; the maintagent does not add or change those permissions.

## Verbosity and timing

- `-v` increases log verbosity (repeatable). Many log/debug prints are
  guarded by `agent_verbose`.
- At `agent_verbose >= 3` `maintagent` emits extra timing details via
  `log_action_start()`/`log_action_end()` (monotonic durations plus timestamps).
- Verbose mode only affects logging and detail level; it does not change SQL
  queries or add extra DB joins.

## Safety notes

- Many operations can delete rows/files. Test on a staging instance or
  run against a recent backup before using destructive options (e.g. `-Z`,
  `-R`, `-E`, `-g`, `-o`).
- Run long operations (reindex, vacuum, delete-old-gold) during off-peak
  windows to minimize impact.

## Config & logs

- The agent relies on `fo_scheduler_connect()` for DB/scheduler config. If
  you run standalone, ensure DB connection info (Db.conf / environment
  variables) is present.
- Check `src/maintagent/maintagent.conf` for module configuration defaults.
- Inspect scheduler and container logs when running under Docker; agents
  print START/END notices and progress to stdout which appear in the
  scheduler/service logs.

## Source locations

- maintagent sources: `src/maintagent/agent/` (main, process, utils, usage)
