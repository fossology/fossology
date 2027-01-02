/*
 Author: Daniele Fognini, Andreas Wuerl
 SPDX-FileCopyrightText: © 2013-2015 Siemens AG
 SPDX-FileCopyrightText: © 2026 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

#ifndef MONK_AGENT_STRING_OPERATIONS_H
#define MONK_AGENT_STRING_OPERATIONS_H

#include <glib.h>
#include <string.h>
#include <stdint.h>

/** Hash of every year token while year matching is on. A year is 19xx or
 * 20xx, alone or as the start of a range ("2000-2009", "2024-25"),
 * optionally in brackets or followed by '.', ';' or ':'; consecutive years
 * form one token. Any two years are equal, so a phrase matches whichever
 * years a file states. */
#define YEAR_CANONICAL_HASH 0x00594541u /* "YEA" */

typedef struct {
  unsigned int length; /**< byte length of the token in the source text */
  unsigned int removedBefore; /**< delimiter bytes before this token */
  uint32_t hashedContent; /**< rolling hash of the token characters */
} Token;

#define token_length(token) (token).length

#define tokens_new() g_array_new(FALSE, FALSE, sizeof (Token))
#define tokens_free(p) g_array_free((p), TRUE)

#define tokens_index(tokens,i) &g_array_index((tokens), Token, (i))

/** Off by default, so licence texts keep their exact years. Set it before
 * any tokenizing starts; it is read, never written, by parallel scans. */
void setYearMatching(int enabled);

/** The hash a token's text has without the punctuation around it. */
uint32_t bareHash(const char* text, size_t length);

/** Collects the token hashes of copyright notices' holders, and whether a
 * notice named its holder with a <...> placeholder; stops with NULL. */
void setNoticeSink(GArray* sink, unsigned char* placeholderHolder);

/** Off by default; the licence scan drops copyright notices from both the
 * file and the licence texts. Set it before any tokenizing starts. */
void setCopyrightNoticeMasking(int enabled);

GArray* tokenize(const char* inputString, const char* delimiters);

int streamTokenize(const char* inputChunk, size_t inputSize, const char* delimiters,
        GArray** output, Token** remainder);

/** Same hash and length; any two years are equal whatever their length. */
#define tokenEquals(a, b) \
  (((a)->hashedContent == (b)->hashedContent) && \
   (((a)->length == (b)->length) || ((a)->hashedContent == YEAR_CANONICAL_HASH)))

int tokensEquals(const GArray* a, const GArray* b);

size_t token_position_of(size_t index, const GArray* tokens);

char* normalize_escape_string(char* input);

#endif // MONK_AGENT_STRING_OPERATIONS_H
