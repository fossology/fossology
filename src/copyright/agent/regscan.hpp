/*
 SPDX-FileCopyrightText: © 2015 Siemens AG
 SPDX-FileCopyrightText: © 2026 Fossology contributors
 Author: Florian Krügel

 SPDX-License-Identifier: GPL-2.0-only
*/

#ifndef REGSCAN_HPP_
#define REGSCAN_HPP_

#include "scanners.hpp"
#include "regex.hpp"
#include "regexConfProvider.hpp"
#include <sstream>

/**
 * \class regexScanner
 * \brief Provides a regex scanner using predefined regexs
 */
class regexScanner : public scanner
{
  /**
   * \var rx::regex _reg
   * Regex to be used during scan
   */
  rx::regex _reg;
  /**
   * \var string _type
   * Type of regex to use
   * \var string _identity
   * Identity of regex
   */
  const string _type, _identity;
  /**
   * \var int _index
   * Index of regex
   */
  int _index;

  /**
   * \brief Check if a text can contain a match of this scanner
   * \param str Text to check
   * \return false if the text lacks what every match has to contain
   *         ('@' for emails, "://" for URLs), true otherwise
   */
  bool canContainMatch(const string& str) const;

public:
  void ScanString(const string& str, list<match>& results) const;

  regexScanner(const string& type,
               const string& identity,
               int index = 0);
  regexScanner(const string& type,
               std::istringstream& stream,
               int index = 0);
} ;


#endif

