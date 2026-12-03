/*
 SPDX-FileCopyrightText: © 2014-15, 2018 Siemens AG
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>

#include "regex.hpp"
#include "regscan.hpp"
#include "copyrightUtils.hpp"
#include "cleanEntries.hpp"
#include <list>
#include <cstring>
#include <ostream>

using namespace std;

/**
 * \brief Create stream which follows agent output format
 * \param[out] out Stream to load data into
 * \param[in]  l   List of matches to create output stream
 */
ostream& operator<<(ostream& out, const list<match>& l)
{
  for (auto m = l.begin(); m != l.end(); ++m)
    out << '[' << m->start << ':' << m->end << ':' << m->type << ']';
  return out;
}

/**
 * \brief test data
 */
const char testContent[] = "© 2007 Hugh Jackman\n\n"
  "Copyright 2004 my company\n\n"
  "Copyrights by any strange people\n\n"
  "(C) copyright 2007-2011, 2013 my favourite company Google\n\n"
  "(C) 2007-2011, 2013 my favourite company Google\n\n"
  "if (c) { return -1 } \n\n"
  "Written by: me, myself and Irene.\n\n"
  "Authors all the people at ABC\n\n"
  "<author>Author1</author>"
  "<head>All the people</head>"
  "<author>Author1 Author2 Author3</author>"
  "<author>Author4</author><b>example</b>"
  "Apache\n\n"
  "This file is protected under pants 1 , 2 ,3\n\n"
  "Do not modify this document\n\n"
  "the shuttle is a space vehicle designed by NASA\n\n"
  "visit http://mysite.org/FAQ or write to info@mysite.org\n\n"
  "maintained by benjamin drieu <benj@debian.org>\n\n"
  "* Copyright (c) 1989, 1993\n" // Really just one newline here!
  "* The Regents of the University of California. All rights reserved.\n\n"
  "to be licensed as a whole"
  "/* Most of the following tests are stolen from RCS 5.7's src/conf.sh.  */";

class scannerTestSuite : public CPPUNIT_NS :: TestFixture {
  CPPUNIT_TEST_SUITE (scannerTestSuite);
  CPPUNIT_TEST (copyscannerTest);
  CPPUNIT_TEST (copyscannerDotPrefixedNameTest);
  CPPUNIT_TEST (copyscannerBracketedYearTest);
  CPPUNIT_TEST (copyscannerBracketedYearNoiseTest);
  CPPUNIT_TEST (copyscannerBracketedYearBoundariesTest);
  CPPUNIT_TEST (copyscannerCopySymByHolderTest);
  CPPUNIT_TEST (copyscannerCopySymPunctuatedHolderTest);
  CPPUNIT_TEST (copyscannerBareKeywordDiscardTest);
  CPPUNIT_TEST (copyscannerCopyrightedStatementTest);
  CPPUNIT_TEST (copyscannerCamelCaseHolderTest);
  CPPUNIT_TEST (copyscannerBinaryNoiseTest);
  CPPUNIT_TEST (copyscannerSpdxFullLineTest);
  CPPUNIT_TEST (copyscannerSpdxArrayTest);
  CPPUNIT_TEST (copyscannerProseExceptionTest);
  CPPUNIT_TEST (regAuthorTest);
  CPPUNIT_TEST (regIpraTest);
  CPPUNIT_TEST (regEccTest);
  CPPUNIT_TEST (regUrlTest);
  CPPUNIT_TEST (regEmailTest);
  CPPUNIT_TEST (regEmailReservedDomainTest);
  CPPUNIT_TEST (regEmailUrlQuickCheckTest);
  CPPUNIT_TEST (regKeywordTest);
  CPPUNIT_TEST (cleanEntries);

  CPPUNIT_TEST_SUITE_END ();

private:
  /**
   * \brief Runs scanner on content and check matches against expectedStrings
   * \param sc              Scanner to use
   * \param content         Content to scan
   * \param type            Match type
   * \param expectedStrings Expected strings from scanner result
   */
  void scannerTest (const scanner& sc, const char* content, const string& type, list<const char*> expectedStrings)
  {
    list<match> matches;
    list<match> expected;
    sc.ScanString(content, matches);

    for (auto s = expectedStrings.begin(); s != expectedStrings.end(); ++s)
    {
      const char * p = strstr(content, *s);
      if (p)
      {
        int pos = p - content;
        expected.push_back(match(pos, pos+strlen(*s), type));
      }
      // else: expected string is not contained in original string
    }
    CPPUNIT_ASSERT_EQUAL(expected, matches);
  }

protected:
  /**
   * \brief Test copyright scanner
   * \test
   * -# Create a copyright scanner
   * -# Load test data and expected data
   * -# Test using scannerTest()
   */
  void copyscannerTest()
  {
    // Test copyright matcher
    hCopyrightScanner sc;

    scannerTest(sc, testContent, "statement", { "© 2007 Hugh Jackman",
      "Copyright 2004 my company",
      "Copyrights by any strange people",
      "(C) copyright 2007-2011, 2013 my favourite company Google",
      "(C) 2007-2011, 2013 my favourite company Google",
      "Copyright (c) 1989, 1993\n* The Regents of the University of California."
    });
  }

  /**
   * \brief Test copyright scanner with dot-prefixed names like .NET Foundation
   * \test
   */
  void copyscannerDotPrefixedNameTest()
  {
    hCopyrightScanner sc;
    // © followed by a dot-prefixed name (.NET) must be fully preserved
    const char* content1 = "Copyright \xc2\xa9 .NET Foundation and contributors\n";
    scannerTest(sc, content1, "statement",
      {"Copyright \xc2\xa9 .NET Foundation and contributors"});

    // Standalone © (no 'copyright' keyword) with dot-prefixed name
    const char* content2 = "\xc2\xa9 .NET Foundation and contributors\n";
    scannerTest(sc, content2, "statement",
      {"\xc2\xa9 .NET Foundation and contributors"});

    // Year-qualified form must still work
    const char* content3 = "Copyright \xc2\xa9 2021 .NET Foundation\n";
    scannerTest(sc, content3, "statement",
      {"Copyright \xc2\xa9 2021 .NET Foundation"});
  }

  /**
   * \brief Preserve bracketed numeric years after a copyright symbol.
   * \test
   */
  void copyscannerBracketedYearTest()
  {
    hCopyrightScanner sc;
    const char* valid[] = {
      "Copyright (c) [2021] [Marvin Countryman]",
      "Copyright (C) [1999] Marvin Countryman",
      "Copyright (c)[2021] [Marvin Countryman]",
      "Copyright (c)\t[ 2021 ] [Marvin Countryman]",
      "Copyright (c) [\t2021\t] [Marvin Countryman]",
      "Copyright \xc2\xa9 [2021] [Marvin Countryman]",
      "Copyright &copy; [2021] [Marvin Countryman]",
      "Copyrighted (C) [2021] [Marvin Countryman]",
      "Copyright (c) 2021 [Marvin Countryman]",
      "Copyright [2021] [Marvin Countryman]",
      "Copyright (c) 2021 Marvin Countryman"
    };

    for (const char* statement : valid)
    {
      for (const char* ending : {"", "\n"})
      {
        list<match> matches;
        sc.ScanString(string(statement) + ending, matches);
        const string message = string("Expected full active match for: ") + statement;
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, (size_t)1, matches.size());
        const match& finding = matches.front();
        CPPUNIT_ASSERT_MESSAGE(message, finding.is_enabled);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, string("statement"), finding.type);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, 0, finding.start);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, (int)strlen(statement), finding.end);
      }
    }
  }

  /**
   * \brief Brackets must not exempt placeholders or noise from cleanup.
   * \test
   */
  void copyscannerBracketedYearNoiseTest()
  {
    hCopyrightScanner sc;
    const char* noise[] = {
      "Copyright (c) [year] [name]\n",
      "Copyright (c) [yyyy] [name]\n",
      "Copyright (c) [Marvin Countryman]\n",
      "Copyright (c) [c] [name]\n",
      "Copyright (c) [] [name]\n",
      "Copyright (c) [202] [name]\n",
      "Copyright (c) [20210] [name]\n",
      "Copyright (c) [2021suffix] [name]\n",
      "Copyright (c) [2021 [name]\n",
      "Copyright (c) [[2021]] [name]\n",
      "Copyright (c) {year} {name}\n",
      "Copyright (c) <year> <name>\n",
      "Copyright (c) $year $name\n",
      "Copyright (c) %year% %name%\n"
    };

    for (const char* statement : noise)
    {
      list<match> matches;
      sc.ScanString(statement, matches);
      for (const auto& finding : matches)
        CPPUNIT_ASSERT_MESSAGE(
          string("Expected no active match for: ") + statement,
          !finding.is_enabled);
    }
  }

  /**
   * \brief Preserve offsets and separation from the following statement.
   * \test
   */
  void copyscannerBracketedYearBoundariesTest()
  {
    hCopyrightScanner sc;
    const char* content =
      "// Copyright (c) [2021] [Marvin Countryman]. All rights reserved.\n"
      "// Copyright (c) 2022 Another Company\n";
    scannerTest(sc, content, "statement", {
      "Copyright (c) [2021] [Marvin Countryman].",
      "Copyright (c) 2022 Another Company"
    });

    list<match> matches;
    sc.ScanString(content, matches);
    for (const auto& finding : matches)
      CPPUNIT_ASSERT_MESSAGE("Both copyright statements must stay active",
        finding.is_enabled);
  }

  /**
   * \brief A copyright symbol followed by "by <holder>" without a year must
   * not be stripped down to a bare keyword by REG_STRIP_COPYSYM_NONYEAR.
   * \test
   */
  void copyscannerCopySymByHolderTest()
  {
    hCopyrightScanner sc;
    const char* valid[] = {
      "Copyright(c) by Mei Qingguang",
      "Copyright (c) by Mei Qingguang",
      "Copyright (C) by Heiko Eissfeldt",
      "Copyright \xc2\xa9 by Mei Qingguang"
    };

    for (const char* statement : valid)
    {
      for (const char* ending : {"", "\n"})
      {
        list<match> matches;
        sc.ScanString(string(statement) + ending, matches);
        const string message = string("Expected full active match for: ") + statement;
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, (size_t)1, matches.size());
        const match& finding = matches.front();
        CPPUNIT_ASSERT_MESSAGE(message, finding.is_enabled);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, 0, finding.start);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, (int)strlen(statement), finding.end);
      }
    }

    // Full MIT header: the grant text must be stripped, holder kept.
    const char* mit =
      "This software is licensed under the MIT License.\n\n"
      "Copyright(c) by Mei Qingguang\n\n"
      "Permission is hereby granted, free of charge, to any person obtaining a copy\n"
      "of this software and associated documentation files (the \"Software\"), to deal\n"
      "in the Software without restriction.\n";
    scannerTest(sc, mit, "statement", {"Copyright(c) by Mei Qingguang"});

    // "by" alone still leaves nothing to keep.
    const char* bare[] = {"Copyright (c) by\n", "(c) by\n"};
    for (const char* statement : bare)
    {
      list<match> matches;
      sc.ScanString(statement, matches);
      for (const auto& finding : matches)
        CPPUNIT_ASSERT_MESSAGE(
          string("Expected no active match for: ") + statement,
          !finding.is_enabled);
    }
  }

  /**
   * \brief A copyright symbol separated from the holder by punctuation
   * (e.g. "Copyright (c), Data Geekery GmbH") must not be stripped down to
   * a bare keyword by REG_STRIP_COPYSYM_NONYEAR.
   * \test
   */
  void copyscannerCopySymPunctuatedHolderTest()
  {
    hCopyrightScanner sc;
    const char* valid[] = {
      "Copyright (c), Data Geekery GmbH, contact@datageekery.com",
      "Copyright (c), Data Geekery GmbH",
      "Copyright (C): Data Geekery GmbH",
      "Copyright (c); Data Geekery GmbH",
      "Copyright (c),Data Geekery GmbH",
      "Copyright \xc2\xa9, Data Geekery GmbH",
      "Copyright (c), 2021 Data Geekery GmbH",
      "Copyright (c), by Data Geekery GmbH"
    };

    for (const char* statement : valid)
    {
      for (const char* ending : {"", "\n"})
      {
        list<match> matches;
        sc.ScanString(string(statement) + ending, matches);
        const string message = string("Expected full active match for: ") + statement;
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, (size_t)1, matches.size());
        const match& finding = matches.front();
        CPPUNIT_ASSERT_MESSAGE(message, finding.is_enabled);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, string("statement"), finding.type);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, 0, finding.start);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(message, (int)strlen(statement), finding.end);
      }
    }

    // Full Apache header: license grant stripped, holder kept.
    const char* apache =
      "/*\n"
      " * Copyright (c), Data Geekery GmbH, contact@datageekery.com\n"
      " *\n"
      " * Licensed under the Apache License, Version 2.0 (the \"License\");\n"
      " * you may not use this file except in compliance with the License.\n"
      " */\n"
      "package com.fasterxml.jackson.module.blackbird.util;\n";
    scannerTest(sc, apache, "statement",
      {"Copyright (c), Data Geekery GmbH, contact@datageekery.com"});

    // Punctuation followed by noise must still be stripped/discarded.
    const char* noise[] = {
      "Copyright (c), 0x1234\n",
      "Copyright (c), {year} {name}\n",
      "Copyright (c),\n"
    };
    for (const char* statement : noise)
    {
      list<match> matches;
      sc.ScanString(statement, matches);
      for (const auto& finding : matches)
        CPPUNIT_ASSERT_MESSAGE(
          string("Expected no active match for: ") + statement,
          !finding.is_enabled);
    }
  }

  /**
   * \brief Test that bare copyright keywords produce no matches
   * \test
   */
  void copyscannerBareKeywordDiscardTest()
  {
    hCopyrightScanner sc;

    // All bare-keyword variants must produce NO match
    const char* bare[] = {
      "copyright\n",
      "Copyright\n",
      "COPYRIGHT\n",
      "Copyrights\n",
      nullptr
    };
    for (int i = 0; bare[i]; ++i)
    {
      list<match> matches;
      sc.ScanString(bare[i], matches);
      CPPUNIT_ASSERT_MESSAGE(
        string("Expected no match for bare keyword: ") + bare[i],
        matches.empty());
    }

    // Strings with real content must still produce exactly one match each
    const char* valid[] = {
      "Copyright 2021 .NET Foundation\n",
      "Copyright (c) 2004 My Company\n",
      "Copyright \xc2\xa9 .NET Foundation and contributors\n",
      nullptr
    };
    for (int i = 0; valid[i]; ++i)
    {
      list<match> matches;
      sc.ScanString(valid[i], matches);
      CPPUNIT_ASSERT_MESSAGE(
        string("Expected one match for valid copyright: ") + valid[i],
        matches.size() == 1);
    }
  }

  /**
   * \brief Regression: "copyrighted" statements and names like "Tom" must not
   * be falsely deactivated by REG_EXCEPTION_COPY.
   * \test
   */
  void copyscannerCopyrightedStatementTest()
  {
    hCopyrightScanner sc;

    // All must produce exactly one active match
    const char* valid[] = {
      "Copyrighted (C) 1994 Normunds Saumanis (normunds@rx.tech.swh.lv)\n",
      "Copyrighted (C) 1994, 1995, 1996 Normunds Saumanis (normunds@fi.ibm.com)\n",
      "copyrighted (C) 1993 by Hartmut Schirmer\n",
      "copyrighted 1992 by Mark Adler version c10p1, 10 January 1993\n",
      "copyrighted 1990 Mark Adler\n",
      "Copyright (C) Tom Long Nguyen (tom.l.nguyen@intel.com)\n",
      "Copyright (C) Torres Martinez\n",
      "Copyright (C) Tobias Schmidt\n",
      "Copyright (C) Tomas Novak\n",
      nullptr
    };
    for (int i = 0; valid[i]; ++i)
    {
      list<match> matches;
      sc.ScanString(valid[i], matches);
      // Must have at least one match and every match must be active
      CPPUNIT_ASSERT_MESSAGE(
        string("Expected active match for: ") + valid[i],
        !matches.empty() && matches.front().is_enabled);
    }
  }

  /**
   * \brief Regression: REG_EXCEPTION_COPY carries a To[A-Z][a-zA-Z]{4,} branch
   * to skip camelCase identifiers such as Copyright.ToString(). The expression
   * is compiled with icase, which makes [A-Z] match lowercase too, degrading the
   * branch into "any word starting with to". Holder names such as TOSHIBA then
   * matched and were deactivated. The branch is guarded with (?-i:...) so only
   * real camelCase matches.
   * \test
   */
  void copyscannerCamelCaseHolderTest()
  {
    hCopyrightScanner sc;

    // Holder names beginning with "to" in any casing must stay active
    const char* holders[] = {
      "Copyright TOSHIBA CORPORATION, 2022. Part of the SW360 Portal Project.\n",
      "Copyright Toshiba Software Development (Vietnam) Co., Ltd., 2022. Part of the SW360 Portal Project.\n",
      "Copyright (C) TOSHIBA CORPORATION, 2025. Part of the SW360 Frontend Project.\n",
      "Copyright (C) Toshiba Software Development (Vietnam) Co., Ltd., 2025. Part of the SW360 Frontend Project.\n",
      "Copyright TOSHIBA TEC CORPORATION, 2023\n",
      "Copyright TORONTO DOMINION BANK, 2019\n",
      "Copyright TOYOTA MOTOR CORPORATION, 2018\n",
      "Copyright TOMTOM INTERNATIONAL BV, 2021\n",
      nullptr
    };
    for (int i = 0; holders[i]; ++i)
    {
      list<match> matches;
      sc.ScanString(holders[i], matches);
      CPPUNIT_ASSERT_MESSAGE(
        string("Expected active match for holder: ") + holders[i],
        !matches.empty() && matches.front().is_enabled);
    }

    // Genuine camelCase identifiers must still be deactivated
    const char* identifiers[] = {
      "Copyright.ToString() returns the assembly attribute\n",
      "copyright.ToArray().Select(x => x.Holder)\n",
      "Copyright ToUpperInvariant helper for holder names\n",
      nullptr
    };
    for (int i = 0; identifiers[i]; ++i)
    {
      list<match> matches;
      sc.ScanString(identifiers[i], matches);
      bool hasActive = !matches.empty() && matches.front().is_enabled;
      CPPUNIT_ASSERT_MESSAGE(
        string("Expected no active match for identifier: ") + identifiers[i],
        !hasActive);
    }
  }

  /**
   * \brief Regression: binary-file content with a short ASCII prefix before
   * non-ASCII bytes must not be reported as active copyright statements.
   * \test
   */
  void copyscannerBinaryNoiseTest()
  {
    hCopyrightScanner sc;

    // Each string is © + short ASCII run + non-ASCII noise.
    // None must produce an active match.
    const char* noise[] = {
      // 3-char ASCII prefix then non-ASCII
      "\xc2\xa9 sjw\xc2\xa8noise\n",
      "\xc2\xa9 OMr\xc2\xa5more\n",
      "\xc2\xa9 tGa\xc3\x89garbage\n",
      // 4-char ASCII prefix then non-ASCII
      "\xc2\xa9 ZgU,\xc2\xb5garbage\n",
      "\xc2\xa9 VJs0\xc3\x93noise\n",
      // 7-char ASCII prefix then non-ASCII
      "\xc2\xa9 NuXnHl{\xc2\xa4" "noise\n",
      // 8-char ASCII prefix then non-ASCII
      "\xc2\xa9 KtCtdy\x22s\xc3\xa8noise\n",
      nullptr
    };

    for (int i = 0; noise[i]; ++i)
    {
      list<match> matches;
      sc.ScanString(noise[i], matches);
      bool hasActive = !matches.empty() && matches.front().is_enabled;
      CPPUNIT_ASSERT_MESSAGE(
        string("Expected no active match for binary noise string #") + to_string(i),
        !hasActive);
    }
  }

  /**
   * \brief Regression: SPDX-FileCopyrightText = [...] TOML array format must
   * yield one active match per quoted element, not a single merged string.
   * \test
   */
  void copyscannerSpdxArrayTest()
  {
    hCopyrightScanner sc;

    // Normal closed array: 1 deactivated header + 3 active elements
    {
      const char content[] =
        "SPDX-FileCopyrightText = [\n"
        "\"2026 Fraunhofer-Institut f\xC3\xBCr Produktionstechnik und Automatisierung IPA\",\n"
        "\"2026 Hilscher Gesellschaft f\xC3\xBCr Systemautomation mbH\",\n"
        "\"2026 Siemens AG\",\n"
        "]\n";

      list<match> matches;
      sc.ScanString(content, matches);

      CPPUNIT_ASSERT_EQUAL_MESSAGE("Expected 4 matches total", (size_t)4, matches.size());

      auto it = matches.begin();
      CPPUNIT_ASSERT_MESSAGE("Header must be inactive", !it->is_enabled);
      ++it;
      for (int i = 1; i <= 3; ++i, ++it)
        CPPUNIT_ASSERT_MESSAGE(
          string("Array element ") + to_string(i) + " must be active", it->is_enabled);
    }

    // Malformed array (no closing ]): scan must continue past the block and
    // still detect copyright statements that follow it.
    {
      const char content[] =
        "SPDX-FileCopyrightText = [\n"
        "\"2026 Company A\",\n"
        "\"2026 Company B\",\n"
        // no closing ]
        "Copyright 2021 Google LLC\n";

      list<match> matches;
      sc.ScanString(content, matches);

      bool foundGoogle = false;
      for (auto& m : matches) {
        int len = m.end - m.start;
        if (len > 0 && strncmp(content + m.start, "Copyright 2021 Google", 21) == 0)
          foundGoogle = true;
      }
      CPPUNIT_ASSERT_MESSAGE(
        "Copyright after unclosed SPDX array must still be detected", foundGoogle);
    }
  }

  /**
   * \brief Regression: SPDX-FileCopyrightText entries must be detected as
   * individual single-line statements and their match range must cover the
   * full line in the original content.
   * \test
   */
  void copyscannerSpdxFullLineTest()
  {
    hCopyrightScanner sc;

    // Two lines with German umlauts (ü = \xC3\xBC), one plain ASCII line.
    const char content[] =
      "// SPDX-FileCopyrightText: 2026 Fraunhofer-Institut f\xC3\xBCr Produktionstechnik und Automatisierung IPA\n"
      "// SPDX-FileCopyrightText: 2026 Hilscher Gesellschaft f\xC3\xBCr Systemautomation mbH\n"
      "// SPDX-FileCopyrightText: 2026 Siemens AG\n";

    list<match> matches;
    sc.ScanString(content, matches);

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Expected 3 SPDX matches", (size_t)3, matches.size());

    // Verify each match is active and its end position reaches the line's '\n'
    const char* lineStarts[3];
    lineStarts[0] = strstr(content, "SPDX-FileCopyrightText: 2026 Fraunhofer");
    lineStarts[1] = strstr(content, "SPDX-FileCopyrightText: 2026 Hilscher");
    lineStarts[2] = strstr(content, "SPDX-FileCopyrightText: 2026 Siemens");

    int i = 0;
    for (auto& m : matches)
    {
      CPPUNIT_ASSERT_MESSAGE(
        string("Match ") + to_string(i) + " must be active",
        m.is_enabled);

      int expectedStart = lineStarts[i] - content;
      int expectedEnd   = (int)(strchr(lineStarts[i], '\n') - content);

      CPPUNIT_ASSERT_EQUAL_MESSAGE(
        string("Match ") + to_string(i) + " start",
        expectedStart, m.start);
      CPPUNIT_ASSERT_EQUAL_MESSAGE(
        string("Match ") + to_string(i) + " end must reach line end",
        expectedEnd, m.end);
      ++i;
    }
  }

  /**
   * \brief Regression: license-prose strings that contain "copyright" as a
   * common noun must be deactivated, not stored as active findings.
   * \test
   * Covers five false-positive categories found in the atarashi test corpus:
   * - "copyrights appearing in" (verb-follow — appear\w* fix)
   * - "COPYRIGHT TO DETECT"      (new keyword: to)
   * - "copyright work"           (new keyword: work)
   * - "copyright protection"     (new keyword: protection)
   * - "copyrighted interfaces"   (new keyword: interfaces?)
   * - "copyright in/of/on X"     (new keywords: in, of, on)
   * Legitimate copyright statements with year or symbol must still be KEPT.
   */
  void copyscannerProseExceptionTest()
  {
    hCopyrightScanner sc;

    // All must produce NO active match (either deactivated or discarded)
    const char* prose[] = {
      "copyrights appearing in this test file\n",
      "copyrights appears in the documentation\n",
      "COPYRIGHT TO DETECT This section uses the standard header\n",
      "copyright work that can be distributed\n",
      "copyright protection under the terms of this License\n",
      "copyrighted interfaces, the original copyright holder\n",
      "copyright in the work, if the License is applied\n",
      "copyright of this Package, but belong to whoever generated\n",
      "copyright on material distributed under this License\n",
      nullptr
    };
    for (int i = 0; prose[i]; ++i)
    {
      list<match> matches;
      sc.ScanString(prose[i], matches);
      bool hasActive = !matches.empty() && matches.front().is_enabled;
      CPPUNIT_ASSERT_MESSAGE(
        string("Expected no active match for prose: ") + prose[i],
        !hasActive);
    }

    // These must remain KEPT — year or (C)+year acts as holder separator
    const char* valid[] = {
      "Copyright (C) 2021 Toronto Inc.\n",
      "Copyright 2021 Workday Inc.\n",
      "Copyright (C) 2021 Interface Logic Inc.\n",
      "Copyright (C) 2021 In-N-Out Burgers\n",
      nullptr
    };
    for (int i = 0; valid[i]; ++i)
    {
      list<match> matches;
      sc.ScanString(valid[i], matches);
      CPPUNIT_ASSERT_MESSAGE(
        string("Expected active match for: ") + valid[i],
        !matches.empty() && matches.front().is_enabled);
    }
  }

  /**
   * \brief Test copyright scanner for author
   * \test
   * -# Create a author scanner
   * -# Load test data and expected data
   * -# Test using scannerTest()
   */
  void regAuthorTest()
  {
    regexScanner sc("author", "copyright");
    scannerTest(sc, testContent, "author", {
      "Written by: me, myself and Irene.",
      "Authors all the people at ABC",
      "Author1",
      "Author1 Author2 Author3",
      "Author4",
      "maintained by benjamin drieu <benj@debian.org>"
    });
  }

  /**
   * \brief Test Ipra scanner
   * \test
   * -# Create a Ipra scanner
   * -# Load test data and expected data
   * -# Test using scannerTest()
   */
  void regIpraTest () {
    regexScanner sc("ipra", "ipra");
    scannerTest(sc, testContent, "ipra", { "US patents 1 , 2 ,3" });
  }

  /**
   * \brief Test ECC scanner
   * \test
   * -# Create a ECC scanner
   * -# Load test data and expected data
   * -# Test using scannerTest()
   */
  void regEccTest () {
    regexScanner sc("ecc", "ecc");
    scannerTest(sc, testContent, "ecc", { "space vehicle designed by NASA" });
  }

  /**
   * \brief Test copyright scanner for URL
   * \test
   * -# Create a URL scanner
   * -# Load test data and expected data
   * -# Test using scannerTest()
   */
  void regUrlTest () {
    regexScanner sc("url", "copyright");
    scannerTest(sc, testContent, "url", { "http://mysite.org/FAQ" });
  }

  /**
   * \brief Test copyright scanner for email
   * \test
   * -# Create a email scanner
   * -# Load test data and expected data
   * -# Test using scannerTest()
   */
  void regEmailTest () {
    regexScanner sc("email", "copyright",1);
    scannerTest(sc, testContent, "email", { "info@mysite.org", "benj@debian.org" });
  }

  /**
   * \brief Test email scanner skips reserved domains (RFC 2606)
   * \test
   * -# Create a email scanner
   * -# Scan addresses in example.{com,net,org}, .test and .invalid
   * -# Check that they are not reported, not even truncated
   * -# Check that other addresses are reported unchanged
   */
  void regEmailReservedDomainTest () {
    const char content[] =
      "alice@example.com\n"
      "<bob@example.net>\n"
      "(carol@example.org)\n"
      "dave@server.test\n"
      "erin@host.invalid\n"
      "grace@sub.example.com\n"
      "frank@realcompany.de\n"
      "john@myexample.com\n"
      "maria@example.community\n"
      "Contact paul@kernel.org.\n"
      "sam@mail.co.uk\n";
    regexScanner sc("email", "copyright", 1);
    scannerTest(sc, content, "email", { "frank@realcompany.de",
      "john@myexample.com", "maria@example.community", "paul@kernel.org",
      "sam@mail.co.uk" });
  }

  /**
   * \brief Test that the e-mail and URL scanners skip texts that cannot match
   * \test
   * -# Create an e-mail scanner and a URL scanner
   * -# Scan text without '@' and without "://"
   * -# Check that nothing is reported
   * -# Scan text that has only one of the two markers and check that only
   *    the matching scanner reports something
   */
  void regEmailUrlQuickCheckTest () {
    regexScanner email("email", "copyright", 1);
    regexScanner url("url", "copyright");

    const char plain[] = "Just some text, www.example.org and mailto info.\n";
    scannerTest(email, plain, "email", {});
    scannerTest(url, plain, "url", {});
    scannerTest(email, "", "email", {});
    scannerTest(url, "", "url", {});

    // markers without a complete match
    scannerTest(email, "at sign @ and @mysite.org only", "email", {});
    scannerTest(url, "scheme :// without host or http: only", "url", {});

    const char onlyEmail[] = "Contact info@mysite.org for details\n";
    scannerTest(email, onlyEmail, "email", { "info@mysite.org" });
    scannerTest(url, onlyEmail, "url", {});

    const char onlyUrl[] = "See HTTPS://MYSITE.ORG/FAQ for details\n";
    scannerTest(url, onlyUrl, "url", { "HTTPS://MYSITE.ORG/FAQ" });
    scannerTest(email, onlyUrl, "email", {});
  }

  /**
   * \brief Test copyright scanner for keywords
   * \test
   * -# Create a keyword scanner
   * -# Load test data and expected data
   * -# Test using scannerTest()
   */
  void regKeywordTest () {
    regexScanner sc("keyword", "keyword");
    scannerTest(sc, testContent, "keyword", {"patent", "licensed as", "stolen from"});
  }

  /**
   * \brief Test cleanMatch() to remove non-UTF8 text and extra spaces
   * \test
   * -# Load test data and expected data
   * -# Generate matches to clean each line in the file
   * -# Call cleanMatch() to clean each line
   * -# Check if cleaned test data matches expected data
   */
  void cleanEntries () {
    // Binary content
    string actualFileContent;
    ReadFileToString("../testdata/testdata142", actualFileContent);

    vector<string> binaryStrings;
    std::stringstream *ss = new std::stringstream(actualFileContent);
    string temp;

    while (std::getline(*ss, temp)) {
      binaryStrings.push_back(temp);
    }

    // Simulate matches. Each line is a match
    vector<match> matches;
    int pos = 0;
    int size = binaryStrings.size();
    for (int i = 0; i < size; i++)
    {
      int length = binaryStrings[i].length();
      matches.push_back(
        match(pos, pos + length, "statement"));
      pos += length + 1;
    }

    // Expected data
    string expectedFileContent;
    ReadFileToString("../testdata/testdata142_exp", expectedFileContent);

    delete(ss);
    ss = new std::stringstream(expectedFileContent);
    vector<string> expectedStrings;
    while (std::getline(*ss, temp)) {
      expectedStrings.push_back(temp);
    }

    vector<string> actualStrings;
    for (size_t i = 0; i < matches.size(); i ++)
    {
      actualStrings.push_back(cleanMatch(actualFileContent, matches[i]));
    }

    CPPUNIT_ASSERT(expectedStrings == actualStrings);
  }
};

CPPUNIT_TEST_SUITE_REGISTRATION( scannerTestSuite );
