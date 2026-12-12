/*
 Author: Maximilian Huber
 SPDX-FileCopyrightText: © 2018 TNG Technology Consulting GmbH

 SPDX-License-Identifier: GPL-2.0-only
*/

#include "serialize.h"

#include "monk.h"
#include "license.h"
#include "string_operations.h"
#include <stdio.h>
#include <errno.h>

/* Written before the licences. Tokens are only comparable when the file
 * being scanned was tokenized the same way, so a knowledgebase from another
 * tokenizer version is refused rather than matched against. */
static const char KNOWLEDGEBASE_MAGIC[8] = "MONKKB\0";
#define KNOWLEDGEBASE_VERSION 6u

/*
 * serialization
 */

int serializeToFile(Licenses* licenses, char* filename) {
  FILE* fp = fopen(filename, "w+");
  if (fp == NULL) {
    return 0;
  }
  int retCode = serialize(licenses, fp);
  fclose(fp);
  return retCode;
}

int serialize(Licenses* licenses, FILE* fp) {
  uint32_t version = KNOWLEDGEBASE_VERSION;
  uint32_t count = licenses->licenses->len;
  if (fwrite(KNOWLEDGEBASE_MAGIC, sizeof(KNOWLEDGEBASE_MAGIC), 1, fp) != 1 ||
      fwrite(&version, sizeof(version), 1, fp) != 1 ||
      fwrite(&count, sizeof(count), 1, fp) != 1)
    return 0;
  return serializeGArray(licenses->licenses, fp);
}

int serializeGArray(GArray* licenses, FILE* fp) {
  int retCode;
  for (guint i = 0; i < licenses->len; i++) {
    retCode = serializeOne(license_index(licenses, i), fp);
    if (retCode == 0) {
      return retCode;
    }
  }
  return 1;
}

int serializeOne(License* license, FILE* fp) {
  return serializeOneMeta(license, fp) &&
    serializeOneShortname(license, fp) &&
    serializeOneTokens(license->tokens, fp) &&
    (license->holderCount == 0 ||
     fwrite(license->holders, sizeof(uint32_t), license->holderCount, fp) == license->holderCount) &&
    serializeOneWords(license, fp);
}

/* each token's word without its punctuation, or the token itself */
int serializeOneWords(License* license, FILE* fp) {
  for (guint i = 0; i < license->tokens->len; i++) {
    uint32_t word = license->bare ? license->bare[i] : (tokens_index(license->tokens, i))->hashedContent;
    if (fwrite(&word, sizeof(word), 1, fp) != 1)
      return 0;
  }
  return 1;
}

int serializeOneMeta(License* license, FILE* fp) {
  SerializingMeta meta;
  memset(&meta, 0, sizeof meta); /* the padding is written too */
  meta.refId = license->refId;
  meta.shortnameLen = strlen(license->shortname);
  meta.tokensLen = license->tokens->len;
  meta.listed = license->listed;
  meta.laterVersions = license->laterVersions;
  meta.holderCount = license->holderCount;
  meta.templated = license->templated;
  meta.holderSpecific = license->holderSpecific;

  return fwrite(&meta, sizeof(SerializingMeta), 1, fp) == 1;
}

int serializeOneShortname(License* license, FILE* fp) {
  return fprintf(fp, "%s", license->shortname) > 0;
}

int serializeOneTokens(GArray* tokens, FILE* fp) {
  for (guint i = 0; i < tokens->len; i++) {
    if (fwrite(tokens_index(tokens,i), sizeof(Token), 1, fp) != 1) {
      return 0;
    }
  }
  return 1;
}

/*
 * deserialization
 */

Licenses* deserializeFromFile(char* filename, unsigned minAdjacentMatches, unsigned maxLeadingDiff) {
  FILE* fp = fopen(filename, "r");
  if(fp == NULL) {
    exit(3);
  }
  Licenses* result = deserialize(fp, minAdjacentMatches, maxLeadingDiff);
  fclose(fp);
  if (result == NULL) {
    fprintf(stderr, "ERROR: '%s' is not a knowledgebase of this monk version; "
            "write it again with monk -s\n", filename);
    exit(3);
  }
  return result;
}

/* reads exactly `bytes` or fails */
static int readAll(FILE* fp, void* into, size_t bytes) {
  return bytes == 0 || fread(into, 1, bytes, fp) == bytes;
}

static void freeLicense(License* license) {
  if (license->tokens)
    tokens_free(license->tokens);
  free(license->shortname);
  g_free(license->holders);
  g_free(license->bare);
}

/* A knowledgebase that ends early or claims more than it holds is refused
 * whole: a licence read from the wrong place would match as another. */
Licenses* deserialize(FILE* fp, unsigned minAdjacentMatches, unsigned maxLeadingDiff) {
  char magic[sizeof(KNOWLEDGEBASE_MAGIC)];
  uint32_t version, count;
  if (fread(magic, sizeof(magic), 1, fp) != 1 ||
      memcmp(magic, KNOWLEDGEBASE_MAGIC, sizeof(magic)) != 0 ||
      fread(&version, sizeof(version), 1, fp) != 1 ||
      version != KNOWLEDGEBASE_VERSION ||
      fread(&count, sizeof(count), 1, fp) != 1)
    return NULL;

  long start = ftell(fp);
  if (start < 0 || fseek(fp, 0, SEEK_END) != 0)
    return NULL;
  long end = ftell(fp);
  if (end < start || fseek(fp, start, SEEK_SET) != 0)
    return NULL;

  GArray* licenses = g_array_new(TRUE, FALSE, sizeof(License));
  int ok = 1;
  for (;;) {
    SerializingMeta meta;
    size_t got = fread(&meta, 1, sizeof(meta), fp);
    if (got == 0 && feof(fp))
      break;
    long at = ftell(fp);
    if (got != sizeof(meta) || at < 0 ||
        (unsigned long long) meta.shortnameLen + (unsigned long long) meta.tokensLen * (sizeof(Token) + sizeof(uint32_t)) +
        (unsigned long long) meta.holderCount * sizeof(uint32_t) > (unsigned long long) (end - at)) {
      ok = 0;
      break;
    }
    License license = { .refId = meta.refId, .listed = meta.listed, .laterVersions = meta.laterVersions,
                        .templated = meta.templated, .holderSpecific = meta.holderSpecific,
                        .holderCount = meta.holderCount };
    license.shortname = calloc(1, (size_t) meta.shortnameLen + 1);
    license.holders = g_new(uint32_t, meta.holderCount ? meta.holderCount : 1);
    license.bare = g_new(uint32_t, meta.tokensLen ? meta.tokensLen : 1);
    if (readAll(fp, license.shortname, meta.shortnameLen))
      license.tokens = deserializeTokens(fp, meta.tokensLen);
    if (!license.tokens) {
      freeLicense(&license);
      ok = 0;
      break;
    }
    g_array_append_vals(licenses, &license, 1);
    License* kept = &g_array_index(licenses, License, licenses->len - 1);
    if (!readAll(fp, kept->holders, sizeof(uint32_t) * meta.holderCount) ||
        !readAll(fp, kept->bare, sizeof(uint32_t) * meta.tokensLen)) {
      ok = 0;
      break;
    }
  }

  /* a file cut between two licences reads cleanly to its end: the count says it is short */
  if (!ok || licenses->len != count) {
    for (guint i = 0; i < licenses->len; i++)
      freeLicense(&g_array_index(licenses, License, i));
    g_array_free(licenses, TRUE);
    return NULL;
  }
  return buildLicenseIndexes(licenses, minAdjacentMatches, maxLeadingDiff);
}

/* the tokens of one licence, or NULL when the file ends early */
GArray* deserializeTokens(FILE* fp, guint tokensLen) {
  GArray* tokens = g_array_sized_new(FALSE, FALSE, sizeof(Token), tokensLen);
  g_array_set_size(tokens, tokensLen);
  if (!readAll(fp, tokens->data, sizeof(Token) * tokensLen)) {
    g_array_free(tokens, TRUE);
    return NULL;
  }
  return tokens;
}
