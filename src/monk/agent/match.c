/*
 Authors: Daniele Fognini, Andreas Wuerl, Marion Deveaud
 SPDX-FileCopyrightText: © 2013-2015 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

#include "match.h"

#include <math.h>

#include "license.h"
#include "file_operations.h"

static inline void doFindAllMatches(const File* file, const GArray* licenseArray,
                                    guint tPos, guint sPos,
                                    unsigned maxAllowedDiff, unsigned minAdjacentMatches,
                                    GArray* matches) {
  if (!licenseArray) {
    /* we hope to get here very often */
    return;
  }

  for (guint i = 0; i < licenseArray->len; i++) {
    License* license = license_index(licenseArray, i);
    findDiffMatches(file, license, tPos, sPos, matches, maxAllowedDiff, minAdjacentMatches);
  }
}

GArray* findAllMatchesBetween(const File* file, const Licenses* licenses,
        unsigned maxAllowedDiff, unsigned minAdjacentMatches, unsigned maxLeadingDiff) {
  GArray* matches = g_array_new(FALSE, FALSE, sizeof(Match*));

  const GArray* textTokens = file->tokens;
  const guint textLength = textTokens->len;
  const GArray* shortLicenses = getShortLicenseArray(licenses);

  for (guint tPos = 0; tPos < textLength; tPos++) {
    for (guint sPos = 0; sPos <= maxLeadingDiff; sPos++) {
      const GArray* availableLicenses = getLicenseArrayFor(licenses, sPos, textTokens, tPos);
      doFindAllMatches(file, availableLicenses, tPos, sPos, maxAllowedDiff, minAdjacentMatches, matches);
    }

    /* now search short licenses only fully (i.e. maxAllowedDiff = 0, minAdjacentMatches = 1) */
    doFindAllMatches(file, shortLicenses, tPos, 0, 0, 1, matches);
  }

  return filterNonOverlappingMatches(matches);
}

void match_array_free(GArray* matches) {
#if GLIB_CHECK_VERSION(2, 32, 0)
  g_array_set_clear_func(matches, match_destroyNotify);
#else
  for (unsigned int i=0; i< matches->len; ++i) {
    Match* tmp = g_array_index(matches, Match*, i);
    match_free(tmp);
  }
#endif
  g_array_free(matches, TRUE);
}

int matchFileWithLicenses(MonkState* state, const File* file, const Licenses* licenses, const MatchCallbacks* callbacks) {
  GArray* matches = findAllMatchesBetween(file, licenses,
          MAX_ALLOWED_DIFF_LENGTH, MIN_ADJACENT_MATCHES, MAX_LEADING_DIFF);
  int result = processMatches(state, file, matches, callbacks);

  // we are done: free memory
  match_array_free(matches);

  return result;
}

static char* getFileName(MonkState* state, long pFileId) {
  char* pFile = queryPFileForFileId(state->dbManager, pFileId);

  if (!pFile) {
    printf("file not found for pFileId=%ld\n", pFileId);
    return NULL;
  }
  char* pFileName;

#ifdef MONK_MULTI_THREAD
#pragma omp critical(getFileName)
#endif
  {
    pFileName = fo_RepMkPath("files", pFile);
  }

  if (!pFileName) {
    printf("file '%s' not found\n", pFile);
  }

  free(pFile);

  return pFileName;
}

int matchPFileWithLicenses(MonkState* state, long pFileId, const Licenses* licenses, const MatchCallbacks* callbacks, char* delimiters) {
  File file;
  file.id = pFileId;
  int result = 0;

  file.fileName = getFileName(state, pFileId);

  if (file.fileName != NULL) {
    result = readTokensFromFile(file.fileName, &(file.tokens), delimiters);

    if (result) {
      result = matchFileWithLicenses(state, &file, licenses, callbacks);

      tokens_free(file.tokens);
    }

    free(file.fileName);
  }

  return result;
}

char* formatMatchArray(GArray* matchInfo) {
  GString* stringBuilder = g_string_new("");

  size_t len = matchInfo->len;
  for (size_t i = 0; i < len; i++) {
    DiffMatchInfo* current = &g_array_index(matchInfo, DiffMatchInfo, i);

    if (current->text.length > 0) {
      g_string_append_printf(stringBuilder,
              "t[%zu+%zu] %s ",
              current->text.start, current->text.length, current->diffType);
    }
    else {
      g_string_append_printf(stringBuilder,
              "t[%zu] %s ",
              current->text.start, current->diffType);
    }

    if (current->search.length > 0) {
      g_string_append_printf(stringBuilder,
              "s[%zu+%zu]",
              current->search.start, current->search.length);
    }
    else {
      g_string_append_printf(stringBuilder,
              "s[%zu]",
              current->search.start);
    }

    if (i < len - 1) {
      g_string_append_printf(stringBuilder, ", ");
    }
  }

  return g_string_free(stringBuilder, FALSE);
}

static unsigned short match_rank(Match* match) {
  if (match->type == MATCH_TYPE_FULL) {
    return 100;
  }
  else {
    DiffResult* diffResult = match->ptr.diff;
    const License* license = match->license;
    unsigned int licenseLength = license->tokens->len;
    /* an absent appendix does not count against the terms */
    if (license->termsEnd > 0 && diffResult->reach <= license->termsEnd)
      licenseLength = license->termsEnd;
    size_t numberOfMatches = diffResult->matched;
    size_t numberOfAdditions = diffResult->added;

    // calculate result percentage as jaccard index
    double rank = (100.0 * numberOfMatches) / (licenseLength + numberOfAdditions);
    int result = (int) rank;

    result = MIN(result, 99);
    result = MAX(result, 1);

    diffResult->rank = rank;
    diffResult->percentual = (unsigned short) result;

    return (unsigned short) result;
  }
}

static int match_isFull(const Match* match) {
  return match->type == MATCH_TYPE_FULL;
}

size_t match_getStart(const Match* match) {
  if (match_isFull(match)) {
    return match->ptr.full->start;
  }
  else {
    GArray* matchedInfo = match->ptr.diff->matchedInfo;

    DiffPoint firstDiff = g_array_index(matchedInfo, DiffMatchInfo, 0).text;

    return firstDiff.start;
  }
}

size_t match_getEnd(const Match* match) {
  if (match_isFull(match)) {
    return match->ptr.full->length + match->ptr.full->start;
  }
  else {
    GArray* matchedInfo = match->ptr.diff->matchedInfo;

    DiffPoint lastDiff = g_array_index(matchedInfo, DiffMatchInfo, matchedInfo->len - 1).text;

    return lastDiff.start + lastDiff.length;
  }
}

static int match_includes(const Match* big, const Match* small) {
  return (match_getStart(big) <= match_getStart(small)) && (match_getEnd(big) >= match_getEnd(small));
}

/* Matches of nested licence texts sharing this much of the shorter one's
 * text compete for it. */
#define SAME_TEXT_OVERLAP 0.9

static int match_mostlyOverlaps(const Match* a, const Match* b) {
  size_t start = MAX(match_getStart(a), match_getStart(b));
  size_t end = MIN(match_getEnd(a), match_getEnd(b));
  size_t shorter = MIN(match_getEnd(a) - match_getStart(a), match_getEnd(b) - match_getStart(b));
  return end > start && (end - start) >= SAME_TEXT_OVERLAP * shorter;
}

// make sure to call it after a match_rank or the result will be junk
double match_getRank(const Match* match) {
  if (match_isFull(match)) {
    return 100.0;
  }
  else {
    return match->ptr.diff->rank;
  }
}

static int compareMatchByRank(const Match* matchA, const Match* matchB) {
  double matchARank = match_getRank(matchA);
  double matchBRank = match_getRank(matchB);

  if (matchARank > matchBRank) {
    return 1;
  }
  if (matchARank < matchBRank) {
    return -1;
  }

  return 0;
}

/* profiling says there is no need to cache the comparison */
static int licenseIncludes(const License* big, const License* small) {
  const GArray* tokensBig = big->tokens;
  const GArray* tokensSmall = small->tokens;

  const guint bigLen = tokensBig->len;
  const guint smallLen = tokensSmall->len;

  if (smallLen == 0) {
    return 1;
  }

  if (smallLen > bigLen) {
    return 0;
  }

  for (guint i = 0; i < bigLen; i++) {
    unsigned n = smallLen;
    if (matchNTokens(tokensBig, i, bigLen, tokensSmall, 0, smallLen, n)) {
      return 1;
    }
  }

  return 0;
}

/* How clearly one licence's own words must outweigh the other's. */
#define OWN_WORDS_RATIO 1.5
#define OWN_WORDS_MIN 10.0
/* Own words decide only between near-equals: a holder's name is also a
 * licence's own word. Further apart, a match that found none of its own
 * words does not beat the higher rank. */
#define OWN_WORDS_RANK_GAP 10.0
/* How clearly one licence must miss more of its own words than the other. */
#define MISSING_OWN_MIN 5.0

/* Scores this close do not tell two licence texts apart. */
#define SAME_SCORE_MARGIN 0.02

/* Which of two licences explaining a text about equally to report: the one
 * in the SPDX list. 0 when the scores differ or both are listed or not. */
static int preferListed(const Match* thisMatch, const Match* otherMatch,
                        double thisScore, double otherScore) {
  if (thisMatch->license->listed == otherMatch->license->listed)
    return 0;
  if (fabs(thisScore - otherScore) > SAME_SCORE_MARGIN * MAX(thisScore, otherScore))
    return 0;
  return thisMatch->license->listed ? 1 : -1;
}

/* The listed licence on a near tie, else the higher score; 0 on a tie. */
static int compareScores(const Match* thisMatch, const Match* otherMatch,
                         double thisScore, double otherScore) {
  int listed = preferListed(thisMatch, otherMatch, thisScore, otherScore);
  if (listed)
    return listed;
  /* the same terms found: claim no later versions than the text states */
  if (thisScore == otherScore && thisMatch->license->laterVersions != otherMatch->license->laterVersions)
    return otherMatch->license->laterVersions - thisMatch->license->laterVersions;
  return (thisScore > otherScore) - (thisScore < otherScore);
}

/* What `counts` sets aside besides the other text's words: the holder's
 * words, and with them the notice's own words. */
#define NOT_HOLDER_OR_GRANTOR 1
#define NOT_HOLDER 2

/* a licence token as a word, without the punctuation around it */
static uint32_t wordOf(const License* license, guint t) {
  return license->bare ? license->bare[t] : (tokens_index(license->tokens, t))->hashedContent;
}

/* Whether a licence token counts: with `shared`, only its own words, those
 * the other text lacks, less what `notHolder` sets aside. */
static int counts(const License* license, const License* shared, int notHolder, uint32_t hash, uint32_t word) {
  return !shared || (!licenseHasWord(shared, word) &&
                     !(notHolder && (licenseHasHolderWord(license, hash) || licenseHasHolderWord(license, word))) &&
                     !(notHolder == NOT_HOLDER_OR_GRANTOR && isNoticeWord(word)));
}

/* By weight, the own words against `other`, holders and grantors aside, that
 * a match skipped between the first and the last licence words it found: a
 * title before them or an appendix after them is not a missing term. */
static double missedOwnWeight(const Match* match, const License* other) {
  if (match_isFull(match))
    return 0;
  const License* license = match->license;
  const GArray* info = match->ptr.diff->matchedInfo;
  size_t from = license->tokens->len, to = 0;
  double found = 0;
  for (guint i = 0; i < info->len; i++) {
    const DiffMatchInfo* part = &g_array_index(info, DiffMatchInfo, i);
    if (!part->diffType || strcmp(part->diffType, DIFF_TYPE_MATCH) != 0 || part->search.length == 0)
      continue;
    from = MIN(from, part->search.start);
    to = MAX(to, MIN(part->search.start + part->search.length, license->tokens->len));
    for (size_t t = part->search.start; t < part->search.start + part->search.length && t < license->tokens->len; t++)
      if (counts(license, other, 1, (tokens_index(license->tokens, t))->hashedContent, wordOf(license, t)))
        found += license->weights[t];
  }
  double own = 0;
  for (size_t t = from; t < to; t++)
    if (counts(license, other, 1, (tokens_index(license->tokens, t))->hashedContent, wordOf(license, t)))
      own += license->weights[t];
  return own - found;
}

/* By weight, the licence tokens a match found that count. */
static double countedWeight(const Match* match, const License* shared, int notHolder) {
  const License* license = match->license;
  double found = 0;
  if (match_isFull(match)) {
    for (guint t = 0; t < license->tokens->len; t++)
      if (counts(license, shared, notHolder, (tokens_index(license->tokens, t))->hashedContent, wordOf(license, t)))
        found += license->weights[t];
    return found;
  }
  const GArray* info = match->ptr.diff->matchedInfo;
  for (guint i = 0; i < info->len; i++) {
    const DiffMatchInfo* part = &g_array_index(info, DiffMatchInfo, i);
    if (!part->diffType || strcmp(part->diffType, DIFF_TYPE_MATCH) != 0)
      continue;
    size_t end = MIN(part->search.start + part->search.length, license->tokens->len);
    for (size_t t = part->search.start; t < end; t++)
      if (counts(license, shared, notHolder, (tokens_index(license->tokens, t))->hashedContent, wordOf(license, t)))
        found += license->weights[t];
  }
  return found;
}


static double matchedWeight(const Match* match, const License* shared) {
  return countedWeight(match, shared, 0);
}

/* How much telling licence text a match found, by weight, times its rank. */
static double weightedScore(const Match* match) {
  const License* license = match->license;
  if (!license->weights || license->weightTotal <= 0)
    return match_getRank(match);
  if (match_isFull(match))
    return license->weightTotal * 100.0;
  return matchedWeight(match, NULL) * match_getRank(match);
}

/* Of two licences matching the same text, the one whose own words (those
 * the other lacks) the text contains, when the other's are clearly absent;
 * 0 when this does not decide. */
static int compareOwnWords(const Match* thisMatch, const Match* otherMatch) {
  const License* a = thisMatch->license;
  const License* b = otherMatch->license;
  if (!a->words || !b->words || !a->weights || !b->weights)
    return 0;
  /* by weight, the words each found that the other licence's text lacks;
   * against a template, a text's holder fills the template's placeholder */
  int genericA = a->templated && !a->holderCount, genericB = b->templated && !b->holderCount;
  double ownA = genericB ? countedWeight(thisMatch, b, NOT_HOLDER) : matchedWeight(thisMatch, b);
  double ownB = genericA ? countedWeight(otherMatch, a, NOT_HOLDER) : matchedWeight(otherMatch, a);
  /* the same terms, one text naming its holder only by a placeholder and
   * the other naming one: the first is the licence, the other one holder's
   * copy of it */
  if (genericA != genericB && (genericA ? b : a)->holderCount && !(genericA ? b : a)->holderSpecific &&
      countedWeight(thisMatch, b, 1) == 0 && countedWeight(otherMatch, a, 1) == 0 &&
      !licenseIncludes(a, b) && !licenseIncludes(b, a))
    return genericA ? 1 : -1;
  double gap = match_getRank(thisMatch) - match_getRank(otherMatch);
  if (fabs(gap) > OWN_WORDS_RANK_GAP) {
    if (gap > 0 && ownB < OWN_WORDS_MIN)
      return 1;
    if (gap < 0 && ownA < OWN_WORDS_MIN)
      return -1;
    return 0;
  }
  /* and only on more of its own wording found than missed: one shared
   * clause is not the licence */
  if (ownA > OWN_WORDS_RATIO * ownB + OWN_WORDS_MIN &&
      countedWeight(thisMatch, b, NOT_HOLDER_OR_GRANTOR) >= missedOwnWeight(thisMatch, b))
    return 1;
  if (ownB > OWN_WORDS_RATIO * ownA + OWN_WORDS_MIN &&
      countedWeight(otherMatch, a, NOT_HOLDER_OR_GRANTOR) >= missedOwnWeight(otherMatch, a))
    return -1;
  /* else a licence that found little of its own wording and clearly misses
   * more of it than the other is a variant whose terms the text lacks */
  double foundA = countedWeight(thisMatch, b, 1), foundB = countedWeight(otherMatch, a, 1);
  double missingA = missedOwnWeight(thisMatch, b), missingB = missedOwnWeight(otherMatch, a);
  /* and it covers no more of its own wording than the other covers of its */
  int aCoversLess = foundA * (foundB + missingB) <= foundB * (foundA + missingA);
  int bCoversLess = foundB * (foundA + missingA) <= foundA * (foundB + missingB);
  /* against a licence with no wording of its own, which lies inside it, a
   * licence that found some of its extra terms is not beaten on the rest */
  if (foundA < OWN_WORDS_MIN && aCoversLess && (foundB + missingB > 0 || foundA == 0) &&
      missingA > OWN_WORDS_RATIO * missingB + MISSING_OWN_MIN)
    return -1;
  if (foundB < OWN_WORDS_MIN && bCoversLess && (foundA + missingA > 0 || foundB == 0) &&
      missingB > OWN_WORDS_RATIO * missingA + MISSING_OWN_MIN)
    return 1;
  return 0;
}

static size_t matchedTokens(const Match* match) {
  return match_isFull(match) ? match->license->tokens->len : match->ptr.diff->matched;
}

int licensesDiffer(const License *thisLicense, const License *otherLicense) {
	return (thisLicense->refId != otherLicense->refId);
}

/* N.B. this is only a partial order of matches
 *
 * =0   not comparable
 * >0   thisMatch >= otherMatch
 * <0   thisMatch < otherMatch
 *
 **/
int match_partialComparator(const Match* thisMatch, const Match* otherMatch) {
  const int thisIncludesOther = match_includes(thisMatch, otherMatch);
  const int otherIncludesThis = match_includes(otherMatch, thisMatch);
  const License *thisLicense = thisMatch->license;
  const License *otherLicense = otherMatch->license;

  int nested = match_mostlyOverlaps(thisMatch, otherMatch) &&
               (!licensesDiffer(thisLicense, otherLicense) ||
                licenseIncludes(thisLicense, otherLicense) ||
                licenseIncludes(otherLicense, thisLicense));

  /* different licences on the same text: their own words decide first;
   * an exact text never loses on them */
  if (licensesDiffer(thisLicense, otherLicense) &&
      (thisIncludesOther || otherIncludesThis || match_mostlyOverlaps(thisMatch, otherMatch)) &&
      !match_isFull(thisMatch) && !match_isFull(otherMatch)) {
    int byOwnWords = compareOwnWords(thisMatch, otherMatch);
    if (byOwnWords)
      return byOwnWords;
  }

  //Verify if matches overlap; on mostly the same text one licence is enough
  if (thisIncludesOther || otherIncludesThis || nested || match_mostlyOverlaps(thisMatch, otherMatch)) {
    if (match_isFull(thisMatch) && thisIncludesOther) {
      return 1;
    }
    if (match_isFull(otherMatch) && otherIncludesThis) {
      return -1;
    }

    //Verify if licenses overlap
    if (licensesDiffer(thisLicense, otherLicense)) {
      int thisIncludesOtherText = licenseIncludes(thisLicense, otherLicense);
      if (thisIncludesOtherText || licenseIncludes(otherLicense, thisLicense)) {
        /* one text contains the other: the match that found more of its
         * own text wins, so a superset needs its extra text in the file */
        int byScore = compareScores(thisMatch, otherMatch,
          matchedTokens(thisMatch) * match_getRank(thisMatch),
          matchedTokens(otherMatch) * match_getRank(otherMatch));
        if (byScore)
          return byScore;
        return thisIncludesOtherText ? -1 : 1;
      }
      if (match_isFull(otherMatch) && thisIncludesOther) {
        //a complete different license is included in this match
        return 0;
      }
      int byScore = compareScores(thisMatch, otherMatch,
        weightedScore(thisMatch), weightedScore(otherMatch));
      if (byScore)
        return byScore;
    }

    return (compareMatchByRank(thisMatch, otherMatch) >= 0) ? 1 : -1;
  }
  return 0;
}

/*
 * finds the maximal matches according to match_partialComparator
 * destructively filter matches array: input array and discarded matches are automatically freed
 **/
GArray* filterNonOverlappingMatches(GArray* matches) {
  const guint len = matches->len;

  /* profiling says this is not time critical and worst case is O(n^2) with any algorithm */
  /* instead of removing elements from the array set them to NULL and create a new array at the end */
  for (guint i = 0; i < len; i++) {
    Match* thisMatch = match_array_index(matches, i);
    if (thisMatch == NULL) {
      continue;
    }

    for (guint j = i + 1; j < len; j++) {
      Match* otherMatch = match_array_index(matches, j);
      if (otherMatch == NULL) {
        continue;
      }

      gint comparison = match_partialComparator(thisMatch, otherMatch);

      if (comparison > 0) {
        match_free(otherMatch);
        match_array_index(matches, j) = NULL;
      }
      else if (comparison < 0) {
        match_free(thisMatch);
        match_array_index(matches, i) = NULL;
        break;
      }
    }
  }

  GArray* result = g_array_new(FALSE, FALSE, sizeof(Match*));
  for (guint i = 0; i < len; i++) {
    Match* thisMatch = match_array_index(matches, i);
    if (thisMatch) {
      g_array_append_val(result, thisMatch);
    }
  }

  g_array_free(matches, TRUE);

  return result;
}

int processMatch(MonkState* state, const File* file, const Match* match, const MatchCallbacks* callbacks) {
  const License* license = match->license;
  if (match->type == MATCH_TYPE_DIFF) {
    DiffResult* diffResult = match->ptr.diff;

    convertToAbsolutePositions(diffResult->matchedInfo, file->tokens, license->tokens);
    return callbacks->onDiff(state, file, license, diffResult);
  }
  else {
    DiffMatchInfo matchInfo;
    matchInfo.text = getFullHighlightFor(file->tokens, match->ptr.full->start, match->ptr.full->length);
    matchInfo.search = getFullHighlightFor(license->tokens, 0, license->tokens->len);
    matchInfo.diffType = FULL_MATCH;

    return callbacks->onFull(state, file, license, &matchInfo);
  }
}

int processMatches(MonkState* state, const File* file, const GArray* matches, const MatchCallbacks* callbacks) {
  if (callbacks->ignore && callbacks->ignore(state, file)) {
    return 1;
  }

  if (callbacks->onAll) {
    return callbacks->onAll(state, file, matches);
  }

  callbacks->onBeginOutput(state);

  const guint matchCount = matches->len;

  int result = 1;
  if (matchCount == 0) {
    result = callbacks->onNo(state, file);
  }

  for (guint matchIndex = 0; result && (matchIndex < matchCount); matchIndex++) {
    const Match* match = match_array_index(matches, matchIndex);
    result &= processMatch(state, file, match, callbacks);
    if (matchIndex != matchCount - 1) {
      callbacks->onBetweenIndividualOutputs(state);
    }
  }

  callbacks->onEndOutput(state);

  return result;
}

Match* diffResult2Match(DiffResult* diffResult, const License* license) {
  Match* newMatch = malloc(sizeof(Match));
  newMatch->license = license;

  /* it's full only if we have no diffs and the license was not truncated */
  if (diffResult->matchedInfo->len == 1 && (diffResult->matched == license->tokens->len)) {
    newMatch->type = MATCH_TYPE_FULL;
    newMatch->ptr.full = malloc(sizeof(DiffPoint));
    *(newMatch->ptr.full) = g_array_index(diffResult->matchedInfo, DiffMatchInfo, 0).text;
    diffResult_free(diffResult);
  }
  else {
    newMatch->type = MATCH_TYPE_DIFF;
    newMatch->ptr.diff = diffResult;

  }
  return newMatch;
}

void findDiffMatches(const File* file, const License* license,
        size_t textStartPosition, size_t searchStartPosition,
        GArray* matches,
        unsigned int maxAllowedDiff, unsigned int minAdjacentMatches) {

  if (!matchNTokens(file->tokens, textStartPosition, file->tokens->len,
          license->tokens, searchStartPosition, license->tokens->len,
          minAdjacentMatches)) {
    return;
  }

  DiffResult* diffResult = findMatchAsDiffs(file->tokens, license->tokens,
          textStartPosition, searchStartPosition,
          maxAllowedDiff, minAdjacentMatches, license->termsEnd);

  if (diffResult) {
    Match* newMatch = diffResult2Match(diffResult, license);

    if (match_rank(newMatch) > MIN_ALLOWED_RANK)
      g_array_append_val(matches, newMatch);
    else {
      match_free(newMatch);
    }
  }
}

#if GLIB_CHECK_VERSION(2, 32, 0)

void match_destroyNotify(gpointer matchP) {
  match_free(*((Match**) matchP));
}

#endif

void match_free(Match* match) {
  if (match->type == MATCH_TYPE_DIFF) {
    diffResult_free(match->ptr.diff);
  }
  else {
    free(match->ptr.full);
  }
  free(match);
}
