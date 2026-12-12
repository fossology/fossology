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
#define KNOWLEDGEBASE_VERSION 2u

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
  if (fwrite(KNOWLEDGEBASE_MAGIC, sizeof(KNOWLEDGEBASE_MAGIC), 1, fp) != 1 ||
      fwrite(&version, sizeof(version), 1, fp) != 1)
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
    serializeOneTokens(license->tokens, fp);
}

int serializeOneMeta(License* license, FILE* fp) {
  SerializingMeta meta = { .refId = license->refId,
                           .shortnameLen = strlen(license->shortname),
                           .tokensLen = license->tokens->len };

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

Licenses* deserialize(FILE* fp, unsigned minAdjacentMatches, unsigned maxLeadingDiff) {
  char magic[sizeof(KNOWLEDGEBASE_MAGIC)];
  uint32_t version;
  if (fread(magic, sizeof(magic), 1, fp) != 1 ||
      memcmp(magic, KNOWLEDGEBASE_MAGIC, sizeof(magic)) != 0 ||
      fread(&version, sizeof(version), 1, fp) != 1 ||
      version != KNOWLEDGEBASE_VERSION)
    return NULL;

  GArray* licenses = g_array_new(TRUE, FALSE, sizeof(License));

  SerializingMeta meta;
  while (fread(&meta, sizeof(SerializingMeta), 1, fp) == 1) {
    License license = { .refId = meta.refId };

    license.shortname = calloc(1,(size_t) meta.shortnameLen + 1);
    if(fread(license.shortname, sizeof(char), meta.shortnameLen, fp) != meta.shortnameLen){
      strerror(errno);
    }

    license.tokens = deserializeTokens(fp, meta.tokensLen);

    g_array_append_vals(licenses, &license, 1);
  }

  return buildLicenseIndexes(licenses, minAdjacentMatches, maxLeadingDiff);
}

GArray* deserializeTokens(FILE* fp, guint tokensLen) {
  Token* freadResult = malloc(sizeof(Token) * tokensLen);
  if(fread(freadResult, sizeof(Token), tokensLen, fp) != tokensLen){
    strerror(errno);
  }

  GArray* tokens = g_array_new(FALSE, FALSE, sizeof(Token));
  g_array_append_vals(tokens,
                      freadResult,
                      tokensLen);
  free(freadResult);

  return tokens;
}
