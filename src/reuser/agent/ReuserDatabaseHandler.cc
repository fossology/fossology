/*
 SPDX-License-Identifier: GPL-2.0-only
 Author: Dietmar Helmut Leher <helmut.leher.ext@vaillant-group.com>
 SPDX-FileCopyrightText: © 2026 Vaillant GmbH
*/

#include "ReuserDatabaseHandler.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <sstream>
#include <sys/wait.h>
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>

#include <unicode/unistr.h>

extern "C" {
#include "libfossagent.h"
}

using namespace fo;

// Construction

ReuserDatabaseHandler::ReuserDatabaseHandler(DbManager dbManager)
  : AgentDatabaseHandler(dbManager)
{
}

ReuserDatabaseHandler ReuserDatabaseHandler::spawn() const
{
  return ReuserDatabaseHandler(dbManager.spawn());
}

// Private helpers

/* Mirror of DecisionTypes.php; keep in sync if the PHP enum changes.
 * Types 1 and 2 do not exist in that enum; default covers them. */
namespace {
  constexpr int DT_WIP = 0;
  constexpr int DT_TO_BE_DISCUSSED = 3;
  constexpr int DT_IRRELEVANT = 4;
  constexpr int DT_IDENTIFIED = 5;
  constexpr int DT_DO_NOT_USE = 6;
  constexpr int DT_NON_FUNCTIONAL = 7;
}

int ReuserDatabaseHandler::getDecisionTypePriority(int decisionType)
{
  switch (decisionType)
  {
    case DT_IDENTIFIED: return 5;
    case DT_DO_NOT_USE: return 4;
    case DT_NON_FUNCTIONAL: return 3;
    case DT_IRRELEVANT: return 2;
    case DT_TO_BE_DISCUSSED: return 1;
    default: return 0;
  }
}

bool ReuserDatabaseHandler::isValidIdentifier(const std::string& s)
{
  if (s.empty()) return false;
  for (char c : s)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_'))
      return false;
  return true;
}

std::string ReuserDatabaseHandler::replaceUnicodeControlChars(
  const std::string& input)
{
  icu::UnicodeString us = icu::UnicodeString::fromUTF8(input);
  icu::UnicodeString result;
  for (int32_t i = 0; i < us.length(); ++i)
  {
    UChar32 cp = us.char32At(i);
    if (cp > 0xFFFF) ++i; // surrogate pair: char32At already consumed 2 units
    bool isControl = (cp <= 0x08)
                  || (cp == 0x0B)
                  || (cp == 0x0C)
                  || (cp >= 0x0E && cp <= 0x1F)
                  || (cp >= 0x7F && cp <= 0x9F);
    if (!isControl)
      result.append(cp);
  }
  std::string out;
  result.toUTF8String(out);
  return out;
}

std::string ReuserDatabaseHandler::shellEscape(const std::string& s)
{
  std::string r = "'";
  for (char c : s)
    r += (c == '\'') ? std::string("'\\''") : std::string(1, c);
  r += "'";
  return r;
}

int ReuserDatabaseHandler::diffLineCount(const std::string& a,
  const std::string& b)
{
  if (a.empty() || b.empty()) return -1;

  // Run diff directly (no pipeline) so pclose() returns diff's own exit code.
  // Redirect diff's stderr to suppress "no such file" noise.
  std::string cmd = "diff -- " + shellEscape(a) + " " + shellEscape(b)
                  + " 2>/dev/null";
  FILE* pipe = popen(cmd.c_str(), "r");
  if (!pipe) return -1;

  int lines = 0;
  char buf[4096];
  while (fgets(buf, sizeof(buf), pipe))
    ++lines;

  int status = pclose(pipe);
  // diff exit codes: 0 = identical, 1 = differences found, 2 = error.
  if (WIFEXITED(status) && WEXITSTATUS(status) == 2)
    return -1;

  return lines;
}

std::string ReuserDatabaseHandler::getRepoPathOfPfile(int pfileId)
{
  char* pfileName =
    getPFileNameForFileId(static_cast<unsigned long>(pfileId));
  if (!pfileName) return {};
  char* filePath = fo_RepMkPath("files", pfileName);
  free(pfileName);
  if (!filePath) return {};
  std::string result(filePath);
  free(filePath);
  return result;
}

// Upload-tree helpers

bool ReuserDatabaseHandler::getParentItemBounds(int uploadId,
  ItemTreeBounds& out)
{
  std::string table = queryUploadTreeTableName(uploadId);
  if (!isValidIdentifier(table)) return false;

  bool needsUploadFilter =
    (table == "uploadtree" || table == "uploadtree_a");

  QueryResult result =
    needsUploadFilter
    ? dbManager.queryPrintf(
        "SELECT uploadtree_pk, upload_fk, lft, rgt"
        " FROM %s WHERE parent IS NULL AND upload_fk=%d",
        table.c_str(), uploadId)
    : dbManager.queryPrintf(
        "SELECT uploadtree_pk, upload_fk, lft, rgt"
        " FROM %s WHERE parent IS NULL",
        table.c_str());

  if (!result || result.getRowCount() == 0) return false;

  auto row = result.getRow(0);
  out.uploadtree_pk = std::stoi(row[0]);
  out.uploadTreeTableName = table;
  out.upload_fk = std::stoi(row[1]);
  out.lft = std::stoi(row[2]);
  out.rgt = std::stoi(row[3]);
  return true;
}

// Reuse relationship queries

std::vector<ReuseTriple> ReuserDatabaseHandler::getReusedUploads(
  int uploadId, int groupId)
{
  std::vector<ReuseTriple> result;

  QueryResult qr = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetReusedUploads",
      "SELECT reused_upload_fk, reused_group_fk, reuse_mode"
      " FROM upload_reuse"
      " WHERE upload_fk=$1 AND group_fk=$2"
      " ORDER BY date_added DESC",
      int, int),
    uploadId, groupId);

  for (int i = 0; i < qr.getRowCount(); ++i)
  {
    auto row = qr.getRow(i);
    result.push_back({std::stoi(row[0]), std::stoi(row[1]),
                      std::stoi(row[2])});
  }
  return result;
}

std::map<int, int> ReuserDatabaseHandler::getClearingDecisionMapByPfile(
  int uploadId, int groupId)
{
  std::map<int, int> result;

  std::string table = queryUploadTreeTableName(uploadId);
  if (!isValidIdentifier(table)) return result;

  bool needsUploadFilter =
    (table == "uploadtree" || table == "uploadtree_a");

  // Determine whether global (REPO) decisions should be applied.
  bool applyGlobal = true;
  QueryResult globalQr = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetGlobalDecision",
      // Cast int2 to boolean so PostgreSQL returns 't'/'f' regardless of storage
      // format ('1'/'0' vs 'true'/'false'); stringToBool only recognises 't'/'true'.
      "SELECT (ri_globaldecision != 0) FROM report_info WHERE upload_fk=$1",
      int),
    uploadId);
  if (globalQr && globalQr.getRowCount() > 0)
    applyGlobal = fo::stringToBool(globalQr.getRow(0)[0].c_str());

  // Omit scope=0 check to mirror PHP ClearingDao::getRelevantDecisionsCte.
  std::string joinCond =
    applyGlobal
    ? "(ut.pfile_fk = cd.pfile_fk AND cd.scope = 1)"
      " OR (ut.uploadtree_pk = cd.uploadtree_fk"
      " AND cd.scope = 0 AND cd.group_fk = " + std::to_string(groupId) + ")"
    : "(ut.uploadtree_pk = cd.uploadtree_fk"
      " AND cd.group_fk = " + std::to_string(groupId) + ")";

  std::string uploadFilter =
    needsUploadFilter
    ? " AND ut.upload_fk = " + std::to_string(uploadId)
    : "";

  // Integer-only list; no user input embedded.
  std::string replayedFilter;
  for (int decisionPk : replayedBulkDecisions)
    replayedFilter += (replayedFilter.empty() ? "" : ",")
      + std::to_string(decisionPk);
  if (!replayedFilter.empty())
    replayedFilter =
      " AND cd.clearing_decision_pk NOT IN (" + replayedFilter + ")";

  // Inner CTE: best decision per uploadtree_pk (ITEM before REPO, newest first).
  // Outer CTE: all rows kept for priority-based conflict resolution.
  QueryResult qr = dbManager.queryPrintf(
    "WITH per_item AS ("
    " SELECT DISTINCT ON(ut.uploadtree_pk)"
    "   cd.clearing_decision_pk AS id,"
    "   cd.pfile_fk AS pfile_id,"
    "   cd.decision_type AS dec_type"
    " FROM clearing_decision cd"
    " INNER JOIN %s ut ON (%s)%s"
    " WHERE cd.decision_type != 0%s"
    " ORDER BY ut.uploadtree_pk, cd.scope ASC,"
    "          cd.clearing_decision_pk DESC"
    "),"
    " per_pfile AS ("
    " SELECT id, pfile_id, dec_type"
    " FROM per_item"
    " ORDER BY pfile_id, id DESC"
    ")"
    " SELECT id, pfile_id, dec_type FROM per_pfile",
    table.c_str(), joinCond.c_str(), uploadFilter.c_str(),
    replayedFilter.c_str());

  std::map<int, int> resultTypes;

  for (int i = 0; i < qr.getRowCount(); ++i)
  {
    auto row = qr.getRow(i);
    int decId = std::stoi(row[0]);
    int pfileId = std::stoi(row[1]);
    int decType = std::stoi(row[2]);
    if (pfileId > 0) {
      auto it = result.find(pfileId);
      if (it == result.end()) {
        result[pfileId] = decId;
        resultTypes[pfileId] = decType;
      } else if (getDecisionTypePriority(decType) >
                 getDecisionTypePriority(resultTypes[pfileId])) {
        LOG_NOTICE("Reuser: conflicting decisions for pfile %d,"
                   " applying stronger decision type %d over %d.",
                   pfileId, decType, resultTypes[pfileId]);
        result[pfileId] = decId;
        resultTypes[pfileId] = decType;
      }
    }
  }
  return result;
}

std::map<int, std::vector<int>>
ReuserDatabaseHandler::getUploadTreePksForPfiles(
  int uploadId, const std::vector<int>& pfileIds)
{
  std::map<int, std::vector<int>> result;
  if (pfileIds.empty()) return result;

  std::string table = queryUploadTreeTableName(uploadId);
  if (!isValidIdentifier(table)) return result;

  // Integer-only array; no user input embedded.
  std::string arr;
  for (size_t i = 0; i < pfileIds.size(); ++i)
  {
    if (i > 0) arr += ",";
    arr += std::to_string(pfileIds[i]);
  }

  bool needsUploadFilter =
    (table == "uploadtree" || table == "uploadtree_a");

  QueryResult qr =
    needsUploadFilter
    ? dbManager.queryPrintf(
        "SELECT uploadtree_pk, pfile_fk FROM %s"
        " WHERE upload_fk=%d AND pfile_fk=ANY('{%s}'::int[])",
        table.c_str(), uploadId, arr.c_str())
    : dbManager.queryPrintf(
        "SELECT uploadtree_pk, pfile_fk FROM %s"
        " WHERE pfile_fk=ANY('{%s}'::int[])",
        table.c_str(), arr.c_str());

  for (int i = 0; i < qr.getRowCount(); ++i)
  {
    auto row = qr.getRow(i);
    int pk = std::stoi(row[0]);
    int pfileId = std::stoi(row[1]);
    if (pk > 0 && pfileId > 0)
      result[pfileId].push_back(pk);
  }
  return result;
}

// Clearing-decision operations

int ReuserDatabaseHandler::insertClearingEvent(
  int uploadId, int uploadTreeId, int userId, int groupId,
  int licenseId, bool removed, int type,
  const std::string& reportInfo, const std::string& comment,
  const std::string& ack, int jobId)
{
  // Strip Unicode control characters (mirrors PHP StringOperation).
  std::string safeReport = replaceUnicodeControlChars(reportInfo);
  std::string safeComment = replaceUnicodeControlChars(comment);
  std::string safeAck = replaceUnicodeControlChars(ack);
  const char* removedStr = removed ? "t" : "f";

  if (jobId <= 0)
  {
    // Mark existing decision as WIP first (mirrors ClearingDao::markDecisionAsWip).
    std::string table = queryUploadTreeTableName(uploadId);
    if (!isValidIdentifier(table))
      table = "uploadtree";

    dbManager.queryPrintf(
      "INSERT INTO clearing_decision"
      " (uploadtree_fk, pfile_fk, user_fk, group_fk, decision_type, scope)"
      " VALUES (%d,"
      " (SELECT pfile_fk FROM %s WHERE uploadtree_pk=%d),"
      " %d, %d, 0, 0)",
      uploadTreeId, table.c_str(), uploadTreeId, userId, groupId);

    QueryResult qr = dbManager.execPrepared(
      fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
        "reuserInsertClearingEvent",
        "INSERT INTO clearing_event"
        " (uploadtree_fk, user_fk, group_fk, type_fk, rf_fk,"
        "  removed, reportinfo, comment, acknowledgement)"
        " VALUES ($1,$2,$3,$4,$5,$6,$7,$8,$9)"
        " RETURNING clearing_event_pk",
        int, int, int, int, int, char*, char*, char*, char*),
      uploadTreeId, userId, groupId, type, licenseId,
      removedStr, safeReport.c_str(), safeComment.c_str(), safeAck.c_str());

    if (!qr || qr.getRowCount() == 0) return 0;
    return std::stoi(qr.getRow(0)[0]);
  }
  else
  {
    QueryResult qr = dbManager.execPrepared(
      fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
        "reuserInsertClearingEventWithJob",
        "INSERT INTO clearing_event"
        " (uploadtree_fk, user_fk, group_fk, type_fk, rf_fk,"
        "  removed, reportinfo, comment, acknowledgement, job_fk)"
        " VALUES ($1,$2,$3,$4,$5,$6,$7,$8,$9,$10)"
        " RETURNING clearing_event_pk",
        int, int, int, int, int, char*, char*, char*, char*, int),
      uploadTreeId, userId, groupId, type, licenseId,
      removedStr, safeReport.c_str(), safeComment.c_str(), safeAck.c_str(),
      jobId);

    if (!qr || qr.getRowCount() == 0) return 0;
    return std::stoi(qr.getRow(0)[0]);
  }
}

std::string ReuserDatabaseHandler::getLatestCopyrightAgentIds(int uploadId)
{
  auto cached = copyrightAgentIds.find(uploadId);
  if (cached != copyrightAgentIds.end()) return cached->second;

  std::string ids;
  bool complete = true;
  for (const std::string name : {"copyright", "reso"})
  {
    // ARS tables are created by the agent on its first run.
    const std::string ars = name + "_ars";
    QueryResult rExists = dbManager.queryPrintf(
      "SELECT to_regclass('%s') IS NOT NULL", ars.c_str());
    if (!rExists) { complete = false; continue; }
    if (rExists.getRowCount() == 0 ||
        !fo::stringToBool(rExists.getRow(0)[0].c_str()))
      continue;

    QueryResult rAgent = dbManager.queryPrintf(
      "SELECT agent_pk FROM agent INNER JOIN %s ON agent_fk = agent_pk"
      " WHERE agent_name = '%s' AND agent_enabled AND upload_fk = %d"
      "   AND ars_success"
      " ORDER BY agent_pk DESC LIMIT 1",
      ars.c_str(), name.c_str(), uploadId);
    if (!rAgent) { complete = false; continue; }
    if (rAgent.getRowCount() == 0) continue;

    if (!ids.empty()) ids += ",";
    ids += std::to_string(std::stoi(rAgent.getRow(0)[0]));
  }
  // A failed query is not cached, so a later decision asks again.
  if (complete) copyrightAgentIds[uploadId] = ids;
  return ids;
}

bool ReuserDatabaseHandler::updateCopyrightsForIrrelevant(int uploadId,
  int uploadTreeId, int groupId, int decType, const std::string& table)
{
  QueryResult rLatest = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserLatestDecisionType",
      "SELECT decision_type FROM clearing_decision"
      " WHERE uploadtree_fk=$1 AND group_fk=$2"
      " ORDER BY clearing_decision_pk DESC LIMIT 1",
      int, int),
    uploadTreeId, groupId);
  if (!rLatest) return false;

  const bool wasIrrelevant = rLatest.getRowCount() > 0 &&
    std::stoi(rLatest.getRow(0)[0]) == DT_IRRELEVANT;
  // Nothing to do unless the item becomes or stops being irrelevant.
  if (wasIrrelevant == (decType == DT_IRRELEVANT)) return true;

  const std::string agentIds = getLatestCopyrightAgentIds(uploadId);
  if (agentIds.empty()) return true;

  // Copyright findings on the item and everything below it.
  const std::string findings =
    " copyright cp, " + table + " ut, " + table + " item"
    " WHERE item.uploadtree_pk = " + std::to_string(uploadTreeId) +
    "   AND ut.upload_fk = item.upload_fk"
    "   AND ut.lft BETWEEN item.lft AND item.rgt"
    "   AND cp.pfile_fk = ut.pfile_fk"
    "   AND cp.agent_fk IN (" + agentIds + ")";
  const std::string sameEvent =
    " ce.copyright_fk = cp.copyright_pk"
    " AND ce.upload_fk = ut.upload_fk"
    " AND ce.uploadtree_fk = ut.uploadtree_pk";

  // Leaving irrelevant restores the copyrights; entering it hides them.
  if (wasIrrelevant)
  {
    const std::string sql =
      "UPDATE copyright_event ce SET scope = 1, is_enabled = true FROM" +
      findings + " AND" + sameEvent;
    return static_cast<bool>(dbManager.queryPrintf("%s", sql.c_str()));
  }

  const std::string deactivate =
    "UPDATE copyright_event ce SET scope = 2, is_enabled = false FROM" +
    findings + " AND" + sameEvent;
  if (!dbManager.queryPrintf("%s", deactivate.c_str())) return false;

  const std::string insert =
    "INSERT INTO copyright_event"
    " (upload_fk, copyright_fk, uploadtree_fk, is_enabled, scope)"
    " SELECT DISTINCT ut.upload_fk, cp.copyright_pk, ut.uploadtree_pk,"
    "        false, 2 FROM" + findings +
    " AND NOT EXISTS (SELECT 1 FROM copyright_event ce WHERE" + sameEvent + ")";
  return static_cast<bool>(dbManager.queryPrintf("%s", insert.c_str()));
}

int ReuserDatabaseHandler::createDecisionFromEvents(
  int uploadId, int uploadTreeId, int userId, int groupId,
  int decType, int scope, const std::vector<int>& eventIds)
{
  std::string table = queryUploadTreeTableName(uploadId);
  if (!isValidIdentifier(table))
    table = "uploadtree";

  if (!begin()) return 0;

  if (!updateCopyrightsForIrrelevant(uploadId, uploadTreeId, groupId,
        decType, table))
  {
    rollback();
    return 0;
  }

  // Remove stale WIP decisions for this item/group.
  QueryResult rRem = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserRemoveWipDecision",
      "DELETE FROM clearing_decision"
      " WHERE uploadtree_fk=$1 AND group_fk=$2 AND decision_type=0",
      int, int),
    uploadTreeId, groupId);

  if (!rRem) { rollback(); return 0; }

  QueryResult rIns = dbManager.queryPrintf(
    "INSERT INTO clearing_decision"
    " (uploadtree_fk, pfile_fk, user_fk, group_fk, decision_type, scope)"
    " VALUES (%d,"
    " (SELECT pfile_fk FROM %s WHERE uploadtree_pk=%d),"
    " %d, %d, %d, %d)"
    " RETURNING clearing_decision_pk",
    uploadTreeId, table.c_str(), uploadTreeId, userId, groupId, decType, scope);

  if (!rIns || rIns.getRowCount() == 0) { rollback(); return 0; }
  int decisionPk = std::stoi(rIns.getRow(0)[0]);

  // Link events to the new decision.
  // Former PHP's ClearingDao::createDecisionFromEvents did not check individual
  // insert results in the loop (freeResult without error check), so we match
  // that behaviour: log a warning on failure but continue and commit.
  auto* stmtLink = fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
    "reuserInsertClearingDecisionEvent",
    "INSERT INTO clearing_decision_event"
    " (clearing_decision_fk, clearing_event_fk) VALUES($1,$2)",
    int, int);

  for (int evPk : eventIds)
  {
    QueryResult rLink = dbManager.execPrepared(stmtLink, decisionPk, evPk);
    if (!rLink)
      LOG_WARNING("Reuser: failed to link clearing_event %d to"
                  " clearing_decision %d, continuing.", evPk, decisionPk);
  }

  if (!commit()) { rollback(); return 0; }
  return decisionPk;
}

int ReuserDatabaseHandler::createCopyOfClearingDecision(
  int uploadId, int newItemUploadTreePk, int userId, int groupId,
  int originalDecisionPk)
{
  // Fetch decision meta (type and scope).
  QueryResult rMeta = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetDecisionMeta",
      "SELECT decision_type, scope FROM clearing_decision"
      " WHERE clearing_decision_pk=$1",
      int),
    originalDecisionPk);

  if (!rMeta || rMeta.getRowCount() == 0) return 0;
  int decType = std::stoi(rMeta.getRow(0)[0]);
  int scope = std::stoi(rMeta.getRow(0)[1]);

  // type_fk and job_fk are not copied; copies always use USER type (1).
  QueryResult rEvents = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetEventsForDecision",
      "SELECT ce.rf_fk, ce.removed,"
      "       ce.reportinfo, ce.comment, ce.acknowledgement"
      " FROM clearing_event ce"
      " INNER JOIN clearing_decision_event cde"
      "   ON cde.clearing_event_fk = ce.clearing_event_pk"
      " WHERE cde.clearing_decision_fk=$1"
      " ORDER BY ce.clearing_event_pk ASC",
      int),
    originalDecisionPk);

  if (!rEvents) return 0;

  int jobId = fo_scheduler_jobId();
  std::vector<int> newEventIds;

  for (int i = 0; i < rEvents.getRowCount(); ++i)
  {
    auto row = rEvents.getRow(i);
    int rfFk = std::stoi(row[0]);
    bool isRemoved = (row[1] == "t" || row[1] == "true");
    // Always use USER type (1) for copied events - mirrors PHP behavior.
    int evType = 1;
    int evPk = insertClearingEvent(uploadId, newItemUploadTreePk,
                      userId, groupId,
                      rfFk, isRemoved, evType,
                      row[2], row[3], row[4], jobId);
    if (evPk > 0)
      newEventIds.push_back(evPk);
  }

  // Irrelevant, TBD and similar decisions on files without findings have no
  // events and must still be copied.
  if (newEventIds.empty() && rEvents.getRowCount() > 0) return 0;
  return createDecisionFromEvents(uploadId, newItemUploadTreePk, userId, groupId,
    decType, scope, newEventIds);
}

// ARS record

int ReuserDatabaseHandler::writeArsRecord(int agentId, int uploadId,
  int arsId, bool success)
{
  return fo_WriteARS(dbManager.getConnection(), arsId, uploadId, agentId,
    "reuser_ars", nullptr, success ? 1 : 0);
}

// Reuse operations

bool ReuserDatabaseHandler::processUploadReuse(
  int uploadId, int reusedUploadId,
  int groupId, int reusedGroupId, int userId)
{
  auto reusedMap = getClearingDecisionMapByPfile(reusedUploadId, reusedGroupId);
  if (reusedMap.empty()) return true;

  auto currentMap = getClearingDecisionMapByPfile(uploadId, groupId);

  // Collect pfiles present in the reused upload but not yet cleared here.
  std::vector<int> toImport;
  for (const auto& kv : reusedMap)
    if (currentMap.find(kv.first) == currentMap.end())
      toImport.push_back(kv.first);

  if (toImport.empty()) return true;

  constexpr size_t chunkSize = 100;
  for (size_t i = 0; i < toImport.size(); i += chunkSize)
  {
    size_t end = std::min(i + chunkSize, toImport.size());
    std::vector<int> chunk(toImport.begin() + i, toImport.begin() + end);
    auto pkMap = getUploadTreePksForPfiles(uploadId, chunk);

    for (const auto& entry : pkMap)
    {
      int originalDecision = reusedMap.at(entry.first);
      for (int uploadtreePk : entry.second)
      {
        int newDecision = createCopyOfClearingDecision(
          uploadId, uploadtreePk, userId, groupId, originalDecision);
        if (newDecision > 0)
          fo_scheduler_heart(1);
      }
    }
  }
  return true;
}

bool ReuserDatabaseHandler::processEnhancedUploadReuse(
  int uploadId, int reusedUploadId,
  int groupId, int reusedGroupId, int userId)
{
  auto reusedMap = getClearingDecisionMapByPfile(reusedUploadId, reusedGroupId);
  if (reusedMap.empty()) return true;

  auto currentMap = getClearingDecisionMapByPfile(uploadId, groupId);

  std::vector<int> toImport;
  for (const auto& kv : reusedMap)
    if (currentMap.find(kv.first) == currentMap.end())
      toImport.push_back(kv.first);

  if (toImport.empty()) return true;

  std::string tableReused = queryUploadTreeTableName(reusedUploadId);
  std::string tableTarget = queryUploadTreeTableName(uploadId);
  if (!isValidIdentifier(tableReused) || !isValidIdentifier(tableTarget))
    return true;

  bool reusedNeedsFilter = (tableReused == "uploadtree" || tableReused == "uploadtree_a");
  bool targetNeedsFilter = (tableTarget == "uploadtree" || tableTarget == "uploadtree_a");

  std::string reusedFilter = reusedNeedsFilter
    ? " AND ur.upload_fk=" + std::to_string(reusedUploadId) : "";
  std::string targetFilter = targetNeedsFilter
    ? " AND ut.upload_fk=" + std::to_string(uploadId) : "";

  for (int pfileFk : toImport)
  {
    int originalDecision = reusedMap.at(pfileFk);

    std::string reusedPath = getRepoPathOfPfile(pfileFk);
    if (reusedPath.empty()) continue;

    // Find items in target upload with matching filename.
    QueryResult rr = dbManager.queryPrintf(
      "SELECT ut.uploadtree_pk, ut.pfile_fk"
      " FROM %s ur, %s ut"
      " WHERE ur.pfile_fk=%d%s"
      "   AND ut.ufile_name=ur.ufile_name%s",
      tableReused.c_str(), tableTarget.c_str(),
      pfileFk, reusedFilter.c_str(),
      targetFilter.c_str());

    for (int i = 0; i < rr.getRowCount(); ++i)
    {
      auto row = rr.getRow(i);
      int newItemPk = std::stoi(row[0]);
      int newPfileFk = std::stoi(row[1]);
      if (newItemPk <= 0 || newPfileFk <= 0) continue;

      std::string newPath = getRepoPathOfPfile(newPfileFk);
      if (newPath.empty()) continue;

      int diffCount = diffLineCount(reusedPath, newPath);
      if (diffCount < 0) return false; // diff failed
      if (diffCount < 5)
      {
        int newDecision = createCopyOfClearingDecision(
          uploadId, newItemPk, userId, groupId, originalDecision);
        if (newDecision > 0)
          fo_scheduler_heart(1);
      }
    }
  }
  return true;
}

bool ReuserDatabaseHandler::reuseMainLicense(
  int uploadId, int groupId, int reusedUploadId, int reusedGroupId)
{
  QueryResult r1 = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetReusedMainLicenses",
      "SELECT rf_fk FROM upload_clearing_license"
      " WHERE upload_fk=$1 AND group_fk=$2",
      int, int),
    reusedUploadId, reusedGroupId);

  std::set<int> reusedSet;
  for (int i = 0; i < r1.getRowCount(); ++i)
    reusedSet.insert(std::stoi(r1.getRow(i)[0]));

  if (reusedSet.empty()) return true;

  QueryResult r2 = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetTargetMainLicenses",
      "SELECT rf_fk FROM upload_clearing_license"
      " WHERE upload_fk=$1 AND group_fk=$2",
      int, int),
    uploadId, groupId);

  std::set<int> existingSet;
  for (int i = 0; i < r2.getRowCount(); ++i)
    existingSet.insert(std::stoi(r2.getRow(i)[0]));

  for (int rf : reusedSet)
  {
    if (existingSet.count(rf)) continue;
    QueryResult rIns = dbManager.execPrepared(
      fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
        "reuserInsertMainLicense",
        "INSERT INTO upload_clearing_license (upload_fk, group_fk, rf_fk)"
        " VALUES ($1,$2,$3)",
        int, int, int),
      uploadId, groupId, rf);
    if (!rIns) return false;
  }
  return true;
}

bool ReuserDatabaseHandler::reuseConfSettings(
  int uploadId, int reusedUploadId)
{
  // Check that the reused upload has a report_info row.
  QueryResult rCheck = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserConfSettingsCheck",
      "SELECT 1 FROM report_info WHERE upload_fk=$1 LIMIT 1",
      int),
    reusedUploadId);

  if (!rCheck || rCheck.getRowCount() == 0) return true;

  if (!begin()) return false;

  // Remove any existing report_info for the target upload.
  QueryResult rDel = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserConfSettingsDelete",
      "DELETE FROM report_info WHERE upload_fk=$1",
      int),
    uploadId);

  if (!rDel) { rollback(); return false; }

  // Dynamically discover columns (excluding pk and upload_fk).
  // quote_ident ensures safe embedding in the subsequent INSERT.
  QueryResult rCols = dbManager.queryPrintf(
    "SELECT string_agg(quote_ident(column_name), ',')"
    " FROM information_schema.columns"
    " WHERE table_schema = current_schema()"
    "   AND table_name = 'report_info'"
    "   AND column_name != 'ri_pk'"
    "   AND column_name != 'upload_fk'");

  if (!rCols || rCols.getRowCount() == 0) { rollback(); return false; }
  std::string cols = rCols.getRow(0)[0];
  if (cols.empty()) { rollback(); return false; }

  // INSERT … SELECT copies all remaining columns from the reused upload.
  QueryResult rCopy = dbManager.queryPrintf(
    "INSERT INTO report_info(upload_fk, %s)"
    " SELECT %d, %s FROM report_info WHERE upload_fk=%d",
    cols.c_str(), uploadId, cols.c_str(), reusedUploadId);

  if (!rCopy) { rollback(); return false; }

  if (!commit()) { rollback(); return false; }
  return true;
}

bool ReuserDatabaseHandler::reuseCopyrights(
  int uploadId, int reusedUploadId, int userId)
{
  const std::string agentName = "copyright";

  // Resolve copyright agent id for both uploads.
  QueryResult rAgentT = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserCopyrightTargetAgentId",
      "SELECT agent_pk AS agent_id FROM agent"
      " LEFT JOIN copyright_ars ON agent_fk=agent_pk"
      " WHERE agent_name=$2 AND agent_enabled"
      "   AND upload_fk=$1 AND ars_success"
      " ORDER BY agent_pk DESC LIMIT 1",
      int, char*),
    uploadId, agentName.c_str());

  if (!rAgentT || rAgentT.getRowCount() == 0) return true;
  int targetAgentId = std::stoi(rAgentT.getRow(0)[0]);

  QueryResult rAgentR = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserCopyrightReusedAgentId",
      "SELECT agent_pk AS agent_id FROM agent"
      " LEFT JOIN copyright_ars ON agent_fk=agent_pk"
      " WHERE agent_name=$2 AND agent_enabled"
      "   AND upload_fk=$1 AND ars_success"
      " ORDER BY agent_pk DESC LIMIT 1",
      int, char*),
    reusedUploadId, agentName.c_str());

  if (!rAgentR || rAgentR.getRowCount() == 0) return true;
  int reusedAgentId = std::stoi(rAgentR.getRow(0)[0]);

  // Fetch existing copyright entries in the target upload, keyed by hash.
  std::string table = queryUploadTreeTableName(uploadId);
  if (!isValidIdentifier(table)) return true;

  bool needsUploadFilter = (table == "uploadtree" || table == "uploadtree_a");
  std::string uploadFilter = needsUploadFilter
    ? " AND UT.upload_fk = " + std::to_string(uploadId) : "";

  QueryResult rAll = dbManager.queryPrintf(
    "SELECT DISTINCT ON (C.copyright_pk, UT.uploadtree_pk)"
    "  C.copyright_pk, UT.uploadtree_pk, UT.upload_fk,"
    "  (CASE WHEN (CE.content IS NULL OR CE.content = '')"
    "        THEN C.content ELSE CE.content END) AS content,"
    "  (CASE WHEN (CE.hash IS NULL OR CE.hash = '')"
    "        THEN C.hash ELSE CE.hash END) AS hash"
    " FROM copyright C"
    " INNER JOIN %s UT ON C.pfile_fk = UT.pfile_fk%s"
    " LEFT JOIN copyright_event CE"
    "   ON CE.copyright_fk = C.copyright_pk"
    "  AND CE.upload_fk = %d"
    "  AND CE.uploadtree_fk = UT.uploadtree_pk"
    " WHERE C.content IS NOT NULL AND C.content <> ''"
    "   AND (CE.is_enabled IS NULL OR CE.is_enabled = 'true')"
    "   AND C.agent_fk = %d"
    " ORDER BY C.copyright_pk, UT.uploadtree_pk, content DESC",
    table.c_str(), uploadFilter.c_str(), uploadId, targetAgentId);

  // Index existing copyrights by hash.
  // hash -> list of {copyright_pk, uploadtree_pk, upload_fk}
  using Row3 = std::array<int, 3>;
  std::map<std::string, std::vector<Row3>> allMap;
  for (int i = 0; i < rAll.getRowCount(); ++i)
  {
    auto row = rAll.getRow(i);
    std::string hash = row[4];
    if (!hash.empty())
      allMap[hash].push_back(Row3{std::stoi(row[0]), std::stoi(row[1]),
                                   std::stoi(row[2])});
  }
  if (allMap.empty()) return true;

  // Fetch copyright events that were modified in the reused upload.
  // scope 1 == REPO (global events only).
  QueryResult rReused = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetReusedCopyrightEvents",
      "SELECT C.copyright_pk, CE.is_enabled, C.hash,"
      "       CE.content AS contentedited"
      " FROM copyright_event CE"
      " INNER JOIN copyright C ON C.copyright_pk = CE.copyright_fk"
      " WHERE CE.upload_fk=$1 AND CE.scope=$3 AND C.agent_fk=$2",
      int, int, int),
    reusedUploadId, reusedAgentId, 1 /* REPO scope */);

  for (int i = 0; i < rReused.getRowCount(); ++i)
  {
    auto rRow = rReused.getRow(i);
    std::string hash = rRow[2];
    if (hash.empty()) continue;

    auto it = allMap.find(hash);
    if (it == allMap.end() || it->second.empty()) continue;

    Row3 entry = it->second.back();
    it->second.pop_back();
    int copyrightPk = entry[0];
    int uploadtreePk = entry[1];
    int uploadFk = entry[2];
    bool isEnabled = fo::stringToBool(rRow[1].c_str());
    const std::string& contentEdited = rRow[3];

    // Check if a copyright_event already exists for this combination.
    QueryResult rExists = dbManager.execPrepared(
      fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
        "reuserCopyrightEventExists",
        "SELECT EXISTS("
        "  SELECT 1 FROM copyright_event"
        "  WHERE copyright_fk=$1 AND upload_fk=$2 AND uploadtree_fk=$3"
        ")::int",
        int, int, int),
      copyrightPk, uploadFk, uploadtreePk);

    bool eventExists = rExists && rExists.getRowCount() > 0
                    && std::stoi(rExists.getRow(0)[0]) != 0;

    // Former PHP's CopyrightDao::updateTable() called getSingleRow() without
    // checking the return value, and reuseCopyrights() always returned true
    // regardless. We match that behaviour: log a warning on failure but continue.
    if (!isEnabled)
    {
      QueryResult rWrite =
        eventExists
        ? dbManager.execPrepared(
            fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
              "reuserCopyrightEventDisableUpdate",
              "UPDATE copyright_event SET scope=$4, is_enabled=false"
              " WHERE upload_fk=$1 AND copyright_fk=$2 AND uploadtree_fk=$3",
              int, int, int, int),
            uploadFk, copyrightPk, uploadtreePk, 1)
        : dbManager.execPrepared(
            fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
              "reuserCopyrightEventDisableInsert",
              "INSERT INTO copyright_event"
              " (upload_fk, copyright_fk, uploadtree_fk, is_enabled, scope)"
              " VALUES($1,$2,$3,'f',$4)",
              int, int, int, int),
            uploadFk, copyrightPk, uploadtreePk, 1);
      if (!rWrite)
        LOG_WARNING("Reuser: failed to disable copyright_event"
                    " (copyright_fk=%d, uploadtree_fk=%d), continuing.",
                    copyrightPk, uploadtreePk);
    }
    else
    {
      QueryResult rWrite =
        eventExists
        ? dbManager.execPrepared(
            fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
              "reuserCopyrightEventUpdateContent",
              "UPDATE copyright_event SET upload_fk=$1, content=$4,"
              " hash=md5($4)"
              " WHERE copyright_fk=$2 AND uploadtree_fk=$3",
              int, int, int, char*),
            uploadFk, copyrightPk, uploadtreePk, contentEdited.c_str())
        : dbManager.execPrepared(
            fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
              "reuserCopyrightEventInsertContent",
              "INSERT INTO copyright_event"
              " (upload_fk, uploadtree_fk, copyright_fk,"
              "  is_enabled, content, hash)"
              " VALUES($1,$3,$2,'true',$4,md5($4))",
              int, int, int, char*),
            uploadFk, copyrightPk, uploadtreePk, contentEdited.c_str());
      if (!rWrite)
        LOG_WARNING("Reuser: failed to update copyright_event content"
                    " (copyright_fk=%d, uploadtree_fk=%d), continuing.",
                    copyrightPk, uploadtreePk);
    }
    fo_scheduler_heart(1);
  }
  return true;
}

std::vector<int> ReuserDatabaseHandler::getPreviousBulkIds(int uploadId, int groupId, int userId)
{
  std::vector<int> bulkIds;

  QueryResult qr = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetPreviousBulkIds",
      "SELECT jq_args FROM upload_reuse, jobqueue, job"
      " WHERE upload_fk=$1 AND group_fk=$2"
      "  AND (reuse_mode & 8) = 8"
      "  AND EXISTS(SELECT * FROM group_user_member gum WHERE gum.group_fk=upload_reuse.group_fk AND gum.user_fk=$3)"
      "  AND jq_type=$4 AND jq_job_fk=job_pk"
      "  AND job_upload_fk=reused_upload_fk AND job_group_fk=reused_group_fk"
      "  ORDER BY jq_pk",
      int, int, int, char*),
    uploadId, groupId, userId, (char*)"monkbulk");

  std::set<int> seenBulkIds;
  for (int i = 0; i < qr.getRowCount(); ++i)
  {
    std::string jqArgs = qr.getRow(i)[0];
    std::stringstream ss(jqArgs);
    std::string line;
    while (std::getline(ss, line, '\n'))
    {
      if (!line.empty())
      {
        try {
          int bulkId = std::stoi(line);
          if (seenBulkIds.insert(bulkId).second)
          {
            bulkIds.push_back(bulkId);
          }
        } catch (...) {}
      }
    }
  }

  return bulkIds;
}

bool ReuserDatabaseHandler::processBulkReuser(int uploadId, int groupId, int userId)
{
  std::vector<int> bulkIds = getPreviousBulkIds(uploadId, groupId, userId);
  if (bulkIds.empty()) {
    return true;
  }

  int minTime = 4;
  int maxTime = 60;
  std::vector<int> replayJqPks;

  for (int bulkId : bulkIds) {
    int jqPk = rerunBulkAndDeciderOnUpload(uploadId, groupId, userId, bulkId);
    if (jqPk <= 0) {
      continue;
    }
    replayJqPks.push_back(jqPk);

    fo_scheduler_heart(1);

    const char* fossologyTest = std::getenv("FOSSOLOGY_TEST");
    if (fossologyTest && std::string(fossologyTest) == "1") {
      continue;
    }

    while (isJobQueueRunning(jqPk)) {
      fo_scheduler_heart(0);
      int timeInSec = getEstimatedTime(jqPk);
      if (timeInSec > maxTime) {
        sleep(maxTime);
      } else if (timeInSec < minTime) {
        sleep(minTime);
      } else {
        sleep(timeInSec);
      }
    }
  }

  for (int jqPk : replayJqPks)
    rememberReplayedBulkDecisions(groupId, jqPk);

  return true;
}

void ReuserDatabaseHandler::rememberReplayedBulkDecisions(int groupId, int jqPk)
{
  // Only decisions built purely from the replay: anything a user added or
  // decided otherwise while the replay was running stays a review.
  QueryResult qr = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetReplayedBulkDecisions",
      "SELECT DISTINCT cd.clearing_decision_pk FROM clearing_decision cd"
      " INNER JOIN clearing_decision_event cde"
      "   ON cde.clearing_decision_fk = cd.clearing_decision_pk"
      " INNER JOIN clearing_event ce"
      "   ON ce.clearing_event_pk = cde.clearing_event_fk"
      " INNER JOIN jobqueue jq ON jq.jq_job_fk = ce.job_fk"
      " WHERE jq.jq_pk = $1 AND cd.group_fk = $2 AND cd.decision_type = $3"
      "   AND NOT EXISTS(SELECT 1 FROM clearing_decision_event ude"
      "     INNER JOIN clearing_event ue"
      "       ON ue.clearing_event_pk = ude.clearing_event_fk"
      "     WHERE ude.clearing_decision_fk = cd.clearing_decision_pk"
      "       AND ue.type_fk = $4)",
      int, int, int, int),
    jqPk, groupId, DT_IDENTIFIED, 1 /* ClearingEventTypes::USER */);

  for (int i = 0; i < qr.getRowCount(); ++i)
    replayedBulkDecisions.insert(std::stoi(qr.getRow(i)[0]));
}

int ReuserDatabaseHandler::rerunBulkAndDeciderOnUpload(int uploadId, int groupId, int userId, int bulkId)
{
  ItemTreeBounds bounds;
  if (!getParentItemBounds(uploadId, bounds)) {
    return 0;
  }
  int nTopItem = bounds.uploadtree_pk;

  QueryResult qrBulk = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetBulkUploadtree",
      "SELECT uploadtree_fk FROM license_ref_bulk WHERE lrb_pk=$1",
      int),
    bulkId);
  if (qrBulk.getRowCount() == 0) {
    LOG_WARNING("Reuser: no license_ref_bulk row found for lrb_pk %d", bulkId);
    return 0;
  }
  int bulkUploadtreeFk = 0;
  try {
    bulkUploadtreeFk = std::stoi(qrBulk.getRow(0)[0]);
  } catch (...) {
    LOG_WARNING("Reuser: invalid uploadtree_fk for lrb_pk %d", bulkId);
    return 0;
  }

  int pUID = 0;
  std::string ufileName;
  int ufileMode = 0;

  QueryResult qrEntry = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetUploadtreeEntry1",
      "SELECT upload_fk, ufile_name, ufile_mode FROM uploadtree WHERE uploadtree_pk=$1",
      int),
    bulkUploadtreeFk);
  if (qrEntry.getRowCount() > 0) {
    pUID = std::stoi(qrEntry.getRow(0)[0]);
    ufileName = qrEntry.getRow(0)[1];
    ufileMode = std::stoi(qrEntry.getRow(0)[2]);
  } else {
    QueryResult qrEntry2 = dbManager.execPrepared(
      fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
        "reuserGetUploadtreeEntry2",
        "SELECT upload_fk, ufile_name, ufile_mode FROM uploadtree_a WHERE uploadtree_pk=$1",
        int),
      bulkUploadtreeFk);
    if (qrEntry2.getRowCount() > 0) {
      pUID = std::stoi(qrEntry2.getRow(0)[0]);
      ufileName = qrEntry2.getRow(0)[1];
      ufileMode = std::stoi(qrEntry2.getRow(0)[2]);
    } else {
      LOG_WARNING("Reuser: no uploadtree entry found for lrb_pk %d uploadtree_fk %d",
                  bulkId, bulkUploadtreeFk);
      return 0;
    }
  }

  ItemTreeBounds pBounds;
  if (!getParentItemBounds(pUID, pBounds)) {
    LOG_WARNING("Reuser: getParentItemBounds failed for upload %d", pUID);
    return 0;
  }
  int pTopItem = pBounds.uploadtree_pk;

  int topItem = 0;
  if (pTopItem == bulkUploadtreeFk) {
    topItem = nTopItem;
  } else {
    // Find the corresponding entry in the new upload
    QueryResult qrMatch = dbManager.execPrepared(
      fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
        "reuserGetMatchingEntry1",
        "SELECT uploadtree_pk FROM uploadtree WHERE upload_fk=$1 AND ufile_name=$2 AND ufile_mode=$3",
        int, char*, int),
      uploadId, ufileName.c_str(), ufileMode);
    if (qrMatch.getRowCount() > 0) {
      try {
        topItem = std::stoi(qrMatch.getRow(0)[0]);
      } catch (...) {
        LOG_WARNING("Reuser: invalid matching uploadtree entry for upload %d", uploadId);
      }
    }
    if (topItem == 0) {
      QueryResult qrMatch2 = dbManager.execPrepared(
        fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
          "reuserGetMatchingEntry2",
          "SELECT uploadtree_pk FROM uploadtree_a WHERE upload_fk=$1 AND ufile_name=$2 AND ufile_mode=$3",
          int, char*, int),
        uploadId, ufileName.c_str(), ufileMode);
      if (qrMatch2.getRowCount() > 0) {
        try {
          topItem = std::stoi(qrMatch2.getRow(0)[0]);
        } catch (...) {
          LOG_WARNING("Reuser: invalid matching uploadtree_a entry for upload %d", uploadId);
        }
      }
    }
  }
  if (topItem == 0) {
    LOG_WARNING("Reuser: no matching uploadtree entry in new upload %d for"
                " ufile_name='%s' ufile_mode=%d", uploadId, ufileName.c_str(), ufileMode);
    return 0;
  }

  QueryResult qrClone = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserCloneBulk",
      "INSERT INTO license_ref_bulk (user_fk,group_fk,rf_text,upload_fk,uploadtree_fk,ignore_irrelevant,bulk_delimiters,scan_findings) "
      "SELECT $1 AS user_fk, $2 AS group_fk,rf_text,$3 AS upload_fk, $4 as uploadtree_fk, ignore_irrelevant, bulk_delimiters, scan_findings "
      "FROM license_ref_bulk WHERE lrb_pk=$5 RETURNING lrb_pk",
      int, int, int, int, int),
    userId, groupId, uploadId, topItem, bulkId);
  if (qrClone.getRowCount() == 0) {
    LOG_WARNING("Reuser: clone license_ref_bulk failed for lrb_pk %d", bulkId);
    return 0;
  }
  int newBulkId = 0;
  try {
    newBulkId = std::stoi(qrClone.getRow(0)[0]);
  } catch (...) {
    LOG_WARNING("Reuser: invalid newBulkId from RETURNING for lrb_pk %d", bulkId);
    return 0;
  }

  dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserCloneBulkLic",
      "INSERT INTO license_set_bulk (lrb_fk, rf_fk, removing, comment, reportinfo, acknowledgement) "
      "SELECT $1 as lrb_fk, rf_fk, removing, comment, reportinfo, acknowledgement FROM license_set_bulk WHERE lrb_fk=$2",
      int, int),
    newBulkId, bulkId);

  QueryResult qrUpload = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetUploadFilename",
      "SELECT upload_filename FROM upload WHERE upload_pk=$1",
      int),
    uploadId);
  if (qrUpload.getRowCount() == 0) {
    LOG_WARNING("Reuser: no upload row found for upload_pk %d", uploadId);
    return 0;
  }
  std::string uploadName = qrUpload.getRow(0)[0];

  QueryResult qrJob = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserCreateJob",
      "INSERT INTO job (job_user_fk, job_group_fk, job_queued, job_priority, job_name, job_upload_fk)"
      " VALUES ($1, $2, now(), 0, $3, $4) RETURNING job_pk",
      int, int, char*, int),
    userId, groupId, uploadName.c_str(), uploadId);
  if (qrJob.getRowCount() == 0) {
    LOG_WARNING("Reuser: failed to create job for upload %d", uploadId);
    return 0;
  }
  int jobPk = 0;
  try {
    jobPk = std::stoi(qrJob.getRow(0)[0]);
  } catch (...) {
    LOG_WARNING("Reuser: invalid job_pk from RETURNING for upload %d", uploadId);
    return 0;
  }

  std::string newBulkIdStr = std::to_string(newBulkId);
  QueryResult qrMonk = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserScheduleMonkBulk",
      "INSERT INTO jobqueue (jq_job_fk, jq_type, jq_args, jq_runonpfile, jq_starttime, jq_endtime, jq_end_bits, jq_host, jq_cmd_args)"
      " VALUES ($1, 'monkbulk', $2, NULL, NULL, NULL, 0, NULL, NULL) RETURNING jq_pk",
      int, char*),
    jobPk, newBulkIdStr.c_str());
  if (qrMonk.getRowCount() <= 0) {
    LOG_WARNING("Reuser: failed to schedule monkbulk for job %d", jobPk);
    return 0;
  }
  int monkJqPk = 0;
  try {
    monkJqPk = std::stoi(qrMonk.getRow(0)[0]);
  } catch (...) {
    LOG_WARNING("Reuser: invalid monkbulk jq_pk for job %d", jobPk);
    return 0;
  }

  QueryResult qrAdjCheck = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserCheckAdj2Nest",
      "SELECT jq_pk FROM jobqueue, job WHERE job_pk=jq_job_fk"
      " AND jq_type='adj2nest' AND job_upload_fk=$1",
      int),
    uploadId);
  int adj2nestJqPk = 0;
  if (qrAdjCheck.getRowCount() > 0) {
    adj2nestJqPk = std::stoi(qrAdjCheck.getRow(0)[0]);
  } else {
    std::string uploadIdStr = std::to_string(uploadId);
    QueryResult qrAdj = dbManager.execPrepared(
      fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
        "reuserScheduleAdj2Nest",
        "INSERT INTO jobqueue (jq_job_fk, jq_type, jq_args, jq_runonpfile, jq_starttime, jq_endtime, jq_end_bits, jq_host, jq_cmd_args)"
        " VALUES ($1, 'adj2nest', $2, NULL, NULL, NULL, 0, NULL, NULL) RETURNING jq_pk",
        int, char*),
      jobPk, uploadIdStr.c_str());
    if (qrAdj.getRowCount() > 0) {
      adj2nestJqPk = std::stoi(qrAdj.getRow(0)[0]);
    }
  }

  std::string uploadIdStr = std::to_string(uploadId);

  if (!dbManager.begin()) {
    LOG_WARNING("Reuser: failed to begin transaction for scheduling upload %d", uploadId);
    return 0;
  }

  QueryResult qrDecider = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserScheduleDecider",
      "INSERT INTO jobqueue (jq_job_fk, jq_type, jq_args, jq_runonpfile, jq_starttime, jq_endtime, jq_end_bits, jq_host, jq_cmd_args)"
      " VALUES ($1, 'deciderjob', $2, NULL, NULL, NULL, 0, NULL, NULL) RETURNING jq_pk",
      int, char*),
    jobPk, uploadIdStr.c_str());
  if (qrDecider.getRowCount() <= 0) {
    LOG_WARNING("Reuser: failed to schedule deciderjob for job %d", jobPk);
    dbManager.rollback();
    return 0;
  }
  int deciderJqPk = 0;
  try {
    deciderJqPk = std::stoi(qrDecider.getRow(0)[0]);
  } catch (...) {
    LOG_WARNING("Reuser: invalid deciderjob jq_pk for job %d", jobPk);
    dbManager.rollback();
    return 0;
  }

  QueryResult qrDepMonk = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserAddDependencyMonk",
      "INSERT INTO jobdepends (jdep_jq_fk, jdep_jq_depends_fk) VALUES ($1, $2)",
      int, int),
    deciderJqPk, monkJqPk);
  if (!qrDepMonk) {
    LOG_WARNING("Reuser: failed to add monkbulk dependency for job %d", jobPk);
    dbManager.rollback();
    return 0;
  }

  if (adj2nestJqPk > 0) {
    QueryResult qrDepAdj = dbManager.execPrepared(
      fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
        "reuserAddDependencyAdj",
        "INSERT INTO jobdepends (jdep_jq_fk, jdep_jq_depends_fk) VALUES ($1, $2)",
        int, int),
      deciderJqPk, adj2nestJqPk);
    if (!qrDepAdj) {
      LOG_WARNING("Reuser: failed to add adj2nest dependency for job %d", jobPk);
      dbManager.rollback();
      return 0;
    }
  }

  if (!dbManager.commit()) {
    LOG_WARNING("Reuser: failed to commit scheduling for job %d", jobPk);
    dbManager.rollback();
    return 0;
  }

  notifySchedulerOfDatabaseChange();
  return deciderJqPk;
}

bool ReuserDatabaseHandler::isJobQueueRunning(int jqPk)
{
  QueryResult qr = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserIsJobQueueRunning",
      "SELECT jq_end_bits FROM jobqueue WHERE jq_pk = $1",
      int),
    jqPk);

  if (qr.getRowCount() == 0) {
    return false;
  }

  try {
    int endBits = std::stoi(qr.getRow(0)[0]);
    return !(endBits == 1 || endBits == 2);
  } catch (...) {
    return false;
  }
}

int ReuserDatabaseHandler::getEstimatedTime(int jqPk)
{
  QueryResult qrJob = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetJobFkFromJqPk",
      "SELECT jq_job_fk FROM jobqueue WHERE jq_pk = $1",
      int),
    jqPk);
  if (qrJob.getRowCount() == 0) {
    return 0;
  }
  int jobPk = 0;
  std::string valJob;
  try {
    valJob = qrJob.getRow(0)[0];
    if (!valJob.empty()) {
      jobPk = std::stoi(valJob);
    }
  } catch (const std::exception& e) {
    LOG_WARNING("Reuser: failed to parse job FK for jqPk %d (val='%s'): %s",
                jqPk, valJob.c_str(), e.what());
    return 0;
  } catch (...) {
    LOG_WARNING("Reuser: unknown error parsing job FK for jqPk %d (val='%s')",
                jqPk, valJob.c_str());
    return 0;
  }

  QueryResult qrUnpack = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetUnunpackProcessed",
      "SELECT jq_itemsprocessed FROM jobqueue WHERE jq_type = 'ununpack' AND jq_end_bits = 1 AND jq_job_fk = $1",
      int),
    jobPk);
  if (qrUnpack.getRowCount() == 0) {
    return 0;
  }
  int ununpackProcessed = 0;
  std::string valUnpack;
  try {
    valUnpack = qrUnpack.getRow(0)[0];
    if (!valUnpack.empty()) {
      ununpackProcessed = std::stoi(valUnpack);
    }
  } catch (const std::exception& e) {
    LOG_WARNING("Reuser: failed to parse ununpack processed count (val='%s'): %s",
                valUnpack.c_str(), e.what());
    return 0;
  } catch (...) {
    LOG_WARNING("Reuser: unknown error parsing ununpack processed count (val='%s')",
                valUnpack.c_str());
    return 0;
  }

  if (ununpackProcessed <= 0) {
    return 0;
  }

  QueryResult qrAgents = dbManager.execPrepared(
    fo_dbManager_PrepareStamement(dbManager.getStruct_dbManager(),
      "reuserGetEstimatedTimeAgents",
      "SELECT jq_itemsprocessed, EXTRACT(EPOCH FROM (now() - jq_starttime)) AS burn_time FROM jobqueue "
      "WHERE jq_type <> 'ununpack' AND jq_type <> 'reportgen' AND jq_type <> 'decider' AND jq_type <> 'softwareHeritage' "
      "  AND jq_job_fk = $1 AND jq_endtime IS NULL AND jq_starttime IS NOT NULL",
      int),
    jobPk);

  double maxCompletionTime = 0.0;
  bool foundEstimate = false;

  for (int i = 0; i < qrAgents.getRowCount(); ++i) {
    int jqItemsProcessed = 0;
    double burnTime = 0.0;
    std::string val0, val1;
    try {
      val0 = qrAgents.getRow(i)[0];
      val1 = qrAgents.getRow(i)[1];
      if (!val0.empty()) {
        jqItemsProcessed = std::stoi(val0);
      }
      if (!val1.empty()) {
        burnTime = std::stod(val1);
      }
    } catch (const std::exception& e) {
      LOG_WARNING("Reuser: failed to parse agent jobqueue row (val0='%s', val1='%s'): %s",
                  val0.c_str(), val1.c_str(), e.what());
      continue;
    } catch (...) {
      LOG_WARNING("Reuser: unknown error parsing agent jobqueue row (val0='%s', val1='%s')",
                  val0.c_str(), val1.c_str());
      continue;
    }

    if (burnTime > 0.0) {
      double filesPerSec = static_cast<double>(jqItemsProcessed) / burnTime;
      if (filesPerSec > 0.0) {
        double timeOfCompletion = static_cast<double>(ununpackProcessed - jqItemsProcessed) / filesPerSec;
        if (timeOfCompletion > maxCompletionTime) {
          maxCompletionTime = timeOfCompletion;
        }
        foundEstimate = true;
      }
    }
  }

  if (!foundEstimate) {
    return 0;
  }

  return static_cast<int>(maxCompletionTime + 0.5);
}

void ReuserDatabaseHandler::notifySchedulerOfDatabaseChange()
{
  char* host = fo_sysconfig("FOSSOLOGY", "address");
  char* port = fo_sysconfig("FOSSOLOGY", "port");
  if (!host || !port) return;

  struct addrinfo hints, *servs, *curr = nullptr;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host, port, &hints, &servs) != 0) {
    return;
  }

  int fd = -1;
  for (curr = servs; curr != nullptr; curr = curr->ai_next) {
    fd = socket(curr->ai_family, hints.ai_socktype, curr->ai_protocol);
    if (fd < 0) continue;
    if (connect(fd, curr->ai_addr, curr->ai_addrlen) == 0) {
      break;
    }
    close(fd);
    fd = -1;
  }
  freeaddrinfo(servs);

  if (fd >= 0) {
    if (write(fd, "database", 8) < 0) {
      // ignore
    }
    close(fd);
  }
}
