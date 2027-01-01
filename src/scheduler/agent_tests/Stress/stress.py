#!/usr/bin/env python3
# SPDX-FileCopyrightText: © Fossology contributors
#
# SPDX-License-Identifier: GPL-2.0-only
"""
Stress test for the scheduler: many uploads at once, agents that crash or
hang, reloads and kills while agents run.

It creates its own test database and configuration, starts fo_scheduler on
the test agents, queues the jobs directly in the database and checks that
every job ends in the expected state and that the scheduler survives and
cleans up. Only the Python standard library, psql and php are needed.
"""

import argparse
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time

# The scheduler lowercases the whole command line, message included.
KILL_MESSAGE = "killed by o'brien in the stress test"


class Failure(Exception):
  pass


class Stress:
  def __init__(self, args):
    self.args = args
    self.agent_dir = os.path.abspath(os.path.join(args.scheduler_dir, "agent"))
    self.scheduler_bin = os.path.join(self.agent_dir, "fo_scheduler")
    self.cli_bin = os.path.join(self.agent_dir, "fo_cli")
    self.env_dir = None
    self.conf = None
    self.proc = None
    self.db = {}
    self.failures = []
    self.peak_connections = 0
    self.reloads_under_load = 0

  # helpers

  def log(self, text):
    print(text, flush=True)

  def check(self, ok, what):
    self.log(("PASS  " if ok else "FAIL  ") + what)
    if not ok:
      self.failures.append(what)

  def sql(self, query):
    env = dict(os.environ, PGPASSWORD=self.db.get("password", ""))
    out = subprocess.run(
        ["psql", "-X", "-q", "-At", "-v", "ON_ERROR_STOP=1",
         "-h", self.db.get("host", "localhost"), "-U", self.db["user"],
         "-d", self.db["dbname"], "-c", query],
        env=env, capture_output=True, text=True)
    if out.returncode != 0:
      raise Failure("sql failed: %s\n%s" % (query, out.stderr))
    return out.stdout.strip()

  def rows(self, query):
    text = self.sql(query)
    return [line.split("|") for line in text.splitlines()] if text else []

  def cli(self, *params):
    return subprocess.run([self.cli_bin, "--config=" + self.conf] + list(params),
                          capture_output=True, text=True, timeout=30)

  def command(self, text):
    """Send one raw command to the scheduler's port, as the UI does."""
    with socket.create_connection(("localhost", self.port), timeout=10) as s:
      s.sendall((text + "\n").encode())
      s.settimeout(2)
      try:
        s.recv(4096)
      except socket.timeout:
        pass

  def agent_pids(self):
    """Agents run from this run's own config folder, so other tests' agents
    are never counted or killed."""
    path = os.path.join(self.conf, "mods-enabled") + "/"
    return subprocess.run(["pgrep", "-f", "^" + re.escape(path)],
                          capture_output=True, text=True).stdout.split()

  def alive(self):
    return self.proc is not None and self.proc.poll() is None

  # setup

  def create_environment(self):
    out = subprocess.run(
        ["php", os.path.join(self.args.testdb, "createTestEnvironment.php"), "-f"],
        capture_output=True, text=True, timeout=300)
    path = out.stdout.strip().splitlines()[-1] if out.stdout.strip() else ""
    if os.path.isdir(path):
      self.env_dir = path              # purged by cleanup() even if setup failed
    if out.returncode != 0 or not os.path.isdir(path):
      raise Failure("could not create the test environment: %s" % out.stderr)
    with open(os.path.join(path, "Db.conf")) as f:
      for part in f.read().replace("\n", "").split(";"):
        if "=" in part:
          key, value = part.split("=", 1)
          self.db[key.strip()] = value.strip()

  def write_config(self):
    self.conf = tempfile.mkdtemp(prefix="fo_stress_")
    with socket.socket() as s:
      s.bind(("localhost", 0))
      self.port = s.getsockname()[1]
    with open(os.path.join(self.args.gen, "fossology.conf")) as f:
      text = f.read()
    text = re.sub(r"(?m)^port = .*$", "port = %d" % self.port, text)
    text = re.sub(r"(?m)^path = .*$", "path = %s/repo" % self.conf, text)
    text = text.replace("AGENT_DIR", self.conf)
    with open(os.path.join(self.conf, "fossology.conf"), "w") as f:
      f.write(text)
    shutil.copy(os.path.join(self.env_dir, "Db.conf"), self.conf)
    shutil.copy(os.path.join(self.args.gen, "VERSION"), self.conf)
    mods = os.path.join(self.conf, "mods-enabled")
    os.makedirs(mods)
    for agent in ("work_ok", "crash_on_work", "hang_on_work"):
      os.symlink(os.path.join(os.path.abspath(self.args.gen), "mods-enabled", agent),
                 os.path.join(mods, agent))

  def start_scheduler(self):
    self.scheduler_log = os.path.join(self.conf, "scheduler.log")
    self.stderr = open(os.path.join(self.conf, "scheduler.stderr"), "w")
    self.proc = subprocess.Popen(
        [self.scheduler_bin, "--config=" + self.conf, "--log=" + self.scheduler_log,
         "--verbose=%d" % self.args.verbose], stdout=self.stderr, stderr=subprocess.STDOUT)
    wanted = {"work_ok", "crash_on_work", "hang_on_work"}
    deadline = time.time() + 90
    while time.time() < deadline:
      if not self.alive():
        raise Failure("scheduler exited during startup")
      out = self.cli("-a")
      if out.returncode == 0 and wanted <= set(out.stdout.split()):
        return
      time.sleep(1)
    raise Failure("the test agents did not pass the startup test")

  # the workload

  def ids(self, sequence, count):
    return self.sql("SELECT string_agg(nextval('%s')::text, ',') FROM generate_series(1, %d)"
                    % (sequence, count)).split(",")

  def sql_script(self, statements):
    """Runs all statements in one transaction, so the scheduler never sees a
    half-inserted job graph (it reads the queue while the test runs)."""
    env = dict(os.environ, PGPASSWORD=self.db.get("password", ""))
    out = subprocess.run(
        ["psql", "-X", "-q", "-v", "ON_ERROR_STOP=1", "--single-transaction",
         "-h", self.db.get("host", "localhost"), "-U", self.db["user"], "-d", self.db["dbname"]],
        input="\n".join(statements) + "\n", env=env, capture_output=True, text=True)
    if out.returncode != 0:
      raise Failure("sql script failed:\n%s" % out.stderr)

  def queue_uploads(self):
    """Each upload is a small job graph: one root, scanners after it, one
    final job after all of them, like ununpack, the scanners and decider."""
    uploads = self.args.uploads
    mids = self.args.jobs_per_upload - 2
    user = self.ids("users_user_pk_seq", 1)[0]
    upload_ids = self.ids("upload_upload_pk_seq", uploads)
    job_ids = self.ids("job_job_pk_seq", uploads)
    entry_ids = iter(self.ids("jobqueue_jq_pk_seq", uploads * (mids + 2) + 1))
    sql = ["INSERT INTO users (user_pk, user_name, user_desc, user_seed, user_pass,"
           " user_perm, user_email, email_notify, root_folder_fk, default_folder_fk)"
           " VALUES (%s, 'stress', '', '', '', 10, '', 'n', 1, 1);" % user]
    self.uploads = []
    for n in range(uploads):
      upload, job = upload_ids[n], job_ids[n]
      sql.append("INSERT INTO upload (upload_pk, upload_desc, upload_filename, user_fk,"
                 " upload_mode, upload_origin) VALUES (%s, 'stress', 'stress-%d', %s, 100,"
                 " 'stress');" % (upload, n, user))
      sql.append("INSERT INTO job (job_pk, job_user_fk, job_queued, job_priority, job_name,"
                 " job_upload_fk) VALUES (%s, %s, now(), 0, 'stress-%d', %s);"
                 % (job, user, n, upload))

      def entry(kind, depends=(), args=None):
        pk = next(entry_ids)
        sql.append("INSERT INTO jobqueue (jq_pk, jq_job_fk, jq_type, jq_args, jq_end_bits)"
                   " VALUES (%s, %s, '%s', '%s', 0);" % (pk, job, kind, args or upload))
        for dep in depends:
          sql.append("INSERT INTO jobdepends (jdep_jq_fk, jdep_jq_depends_fk)"
                     " VALUES (%s, %s);" % (pk, dep))
        return pk

      plan = {"n": n, "blocker": None}
      if n == 4:
        # a root that cannot start for 25 seconds; the blocker succeeds, so
        # only the kill can fail the jobs after the root
        plan["blocker"] = entry("work_ok", args="slow")
      plan["root"] = entry("work_ok", [plan["blocker"]] if plan["blocker"] else [])
      kinds = ["work_ok"] * mids
      if n in (0, 1, 2):
        kinds[0] = "crash_on_work"
      if n == 3:
        kinds[0] = "hang_on_work"
      if n == 5:
        kinds[0] = "hang_on_work"     # left to the heartbeat watchdog
      plan["mids"] = [(kind, entry(kind, [plan["root"]])) for kind in kinds]
      plan["final"] = entry("work_ok", [pk for _, pk in plan["mids"]])
      self.uploads.append(plan)
    self.sql_script(sql)
    self.cli("-d")

  def all_entries(self):
    return [u["root"] for u in self.uploads] + [u["final"] for u in self.uploads] + \
        [pk for u in self.uploads for _, pk in u["mids"]] + \
        [u["blocker"] for u in self.uploads if u["blocker"]]

  def state(self):
    ids = ",".join(self.all_entries())
    return {pk: (int(bits), text, started == "t", ended == "t") for pk, bits, text, started, ended in self.rows(
        "SELECT jq_pk, jq_end_bits, coalesce(jq_endtext,''), jq_starttime IS NOT NULL,"
        " jq_endtime IS NOT NULL FROM jobqueue WHERE jq_pk IN (%s)" % ids)}

  def connections(self):
    return int(self.sql("SELECT count(*) FROM pg_stat_activity WHERE datname = '%s'"
                        " AND pid <> pg_backend_pid()" % self.db["dbname"]) or 0)

  def run(self):
    start = time.time()
    reloads = 0
    killed_queued = killed_running = killed_finished = False
    hang3 = self.uploads[3]["mids"][0][1]
    root4 = self.uploads[4]["root"]
    last = self.uploads[-1]
    while True:
      if not self.alive():
        raise Failure("scheduler died during the run (exit %s)" % self.proc.returncode)
      st = self.state()
      self.peak_connections = max(self.peak_connections, self.connections())
      done = sum(1 for v in st.values() if v[3])
      elapsed = time.time() - start

      # one reload per second at the start, alternating the signal and the
      # command; the slow job keeps work running well past the last one
      if reloads < self.args.reloads:
        if reloads % 2:
          self.cli("-r")
        else:
          os.kill(self.proc.pid, signal.SIGHUP)
        reloads += 1
        if done < len(st):
          self.reloads_under_load += 1

      # a queued job, not in memory, whose dependents must fail with it
      if not killed_queued:
        self.command('kill %s "%s"' % (root4, KILL_MESSAGE))
        killed_queued = True
      # a running job: killed through the job, not the watchdog
      if not killed_running and st[hang3][2] and not st[hang3][3]:
        self.command('kill %s "%s"' % (hang3, KILL_MESSAGE))
        killed_running = True
      # a finished job: a late kill must change nothing
      if not killed_finished and st[last["root"]][3]:
        self.command('kill %s "late kill"' % last["root"])
        killed_finished = True

      if done == len(st):
        break
      if elapsed > self.args.timeout:
        raise Failure("%d of %d jobs still unfinished after %ds"
                      % (len(st) - done, len(st), self.args.timeout))
      time.sleep(1)
    self.elapsed = time.time() - start
    self.reloads = reloads
    self.log("all %d jobs ended in %.0fs, %d reloads, peak %d database connections"
             " (the test agents do not connect)"
             % (len(st), self.elapsed, reloads, self.peak_connections))

  # checks

  def verify(self):
    st = self.state()

    def completed(pk):
      return st[pk][3] and st[pk][0] & 2 == 0

    def failed(pk, text=None):
      return st[pk][3] and st[pk][0] & 2 == 2 and (text is None or st[pk][1] == text)

    for u in self.uploads:
      n = u["n"]
      broken = [pk for kind, pk in u["mids"] if kind != "work_ok"]
      if n in (0, 1, 2):
        self.check(failed(broken[0]), "upload %d: the crashed agent's job failed" % n)
        self.check(failed(u["final"], "dependency failed"),
                   "upload %d: the job after it failed as a dependent" % n)
      elif n == 5:
        self.check(failed(broken[0]), "upload 5: the hung agent was killed by the watchdog")
        self.check(failed(u["final"], "dependency failed"),
                   "upload 5: the job after it failed as a dependent")
      elif n == 3:
        self.check(failed(broken[0], KILL_MESSAGE),
                   "upload 3: the running job killed by command failed with the message")
        self.check(failed(u["final"], "dependency failed"),
                   "upload 3: the job after it failed as a dependent")
      elif n == 4:
        self.check(failed(u["root"], KILL_MESSAGE),
                   "upload 4: the queued job killed by command failed with the message")
        self.check(all(failed(pk, "dependency failed") for _, pk in u["mids"])
                   and failed(u["final"], "dependency failed"),
                   "upload 4: all %d jobs after it failed as dependents" % (len(u["mids"]) + 1))
        self.check(completed(u["blocker"]), "upload 4: the slow job before it completed")
        continue
      healthy = [pk for kind, pk in u["mids"] if kind == "work_ok"] + [u["root"]]
      if n > 5:
        healthy.append(u["final"])
      self.check(all(completed(pk) for pk in healthy),
                 "upload %d: all %d healthy jobs completed" % (n, len(healthy)))
    last = self.uploads[-1]
    self.check(completed(last["root"]) and st[last["root"]][1] != KILL_MESSAGE,
               "a late kill of a finished job changed nothing")
    self.check(self.reloads_under_load == self.args.reloads,
               "all %d reloads were sent while jobs were running (%d were)"
               % (self.args.reloads, self.reloads_under_load))
    self.check(self.alive(), "the scheduler survived the whole run")

  def shutdown(self):
    self.cli("-s")
    try:
      code = self.proc.wait(timeout=60)
    except subprocess.TimeoutExpired:
      self.proc.kill()
      code = self.proc.wait()
      self.check(False, "the scheduler stopped within 60s of a stop command")
      return
    self.check(code == 0, "the scheduler exited cleanly (exit %d)" % code)
    time.sleep(1)
    left = self.agent_pids()
    self.check(not left, "no agent process left running (%d found)" % len(left))
    self.check(self.connections() == 0, "all database connections closed")
    self.stderr.close()
    with open(self.scheduler_log, errors="replace") as f:
      log_text = f.read()
    with open(self.stderr.name, errors="replace") as f:
      err_text = f.read()
    self.check("FATAL" not in log_text, "no FATAL in the scheduler log")
    self.check("AddressSanitizer" not in err_text and "LeakSanitizer" not in err_text,
               "no sanitizer report")

  def report(self):
    """Print every job, so a CI failure can be read without rerunning it."""
    try:
      ids = ",".join(self.all_entries())
      for row in self.rows(
          "SELECT jq_pk, jq_type, jq_end_bits, coalesce(jq_endtext,'-'),"
          " coalesce(to_char(jq_starttime,'HH24:MI:SS'),'-'),"
          " coalesce(to_char(jq_endtime,'HH24:MI:SS'),'-') FROM jobqueue"
          " WHERE jq_pk IN (%s) ORDER BY jq_pk" % ids):
        self.log("  job %s %-14s bits=%s %-40s start=%s end=%s" % tuple(row))
    except Exception as e:
      self.log("  (no job report: %s)" % e)

  def dump_logs(self):
    """CI keeps only the test output, so print the scheduler's own evidence."""
    for name, tail in (("scheduler.stderr", None), ("scheduler.log", 80)):
      path = os.path.join(self.conf or "", name)
      if self.conf and os.path.isfile(path):
        with open(path, errors="replace") as f:
          lines = f.read().splitlines()
        self.log("---- %s (%s) ----" % (name, "all" if tail is None else "last %d lines" % tail))
        for line in (lines if tail is None else lines[-tail:]):
          self.log("  " + line)

  def cleanup(self):
    if self.alive():
      self.proc.kill()
      self.proc.wait()
    if self.conf:
      for pid in self.agent_pids():
        try:
          os.kill(int(pid), signal.SIGKILL)
        except (ProcessLookupError, ValueError):
          pass
    if self.env_dir:
      subprocess.run(["php", os.path.join(self.args.testdb, "purgeTestEnvironment.php"),
                      "-c", self.env_dir], capture_output=True)
      shutil.rmtree(self.env_dir, ignore_errors=True)
    if self.conf and not self.failures:
      shutil.rmtree(self.conf, ignore_errors=True)
    elif self.conf:
      self.log("scheduler log kept in " + self.conf)


def main():
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--gen", required=True, help="agent_tests/gen/agents in the build tree")
  parser.add_argument("--scheduler-dir", required=True, help="src/scheduler in the build tree")
  parser.add_argument("--testdb", required=True, help="src/testing/db in the source tree")
  parser.add_argument("--uploads", type=int, default=10)
  parser.add_argument("--jobs-per-upload", type=int, default=20)
  parser.add_argument("--reloads", type=int, default=8)
  parser.add_argument("--timeout", type=int, default=420)
  parser.add_argument("--verbose", type=int, default=952)
  args = parser.parse_args()
  if args.uploads < 6 or args.jobs_per_upload < 4:
    parser.error("needs at least 6 uploads and 4 jobs per upload")

  test = Stress(args)
  try:
    test.create_environment()
    test.write_config()
    test.start_scheduler()
    test.queue_uploads()
    test.log("queued %d jobs in %d uploads" % (len(test.all_entries()), args.uploads))
    test.run()
    test.verify()
    test.shutdown()
  except Failure as e:
    test.check(False, str(e))
  except Exception as e:
    test.check(False, "unexpected error: %r" % e)
  finally:
    if test.failures and test.db:
      test.report()
    if test.failures:
      test.dump_logs()
    test.cleanup()
  test.log("%s: %d failure(s)" % ("FAILED" if test.failures else "PASSED", len(test.failures)))
  return 1 if test.failures else 0


if __name__ == "__main__":
  sys.exit(main())
