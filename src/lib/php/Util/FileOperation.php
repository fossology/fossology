<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Util;

class FileOperation
{
  /** Group rwx, setgid keeps the group, no access for others like the repository. */
  const REPOSITORY_DIR_MODE = 02770;

  /**
   * @brief Create a repository directory the web server and agents share
   *
   * Group write keeps an owner change from locking anyone out. mkdir()
   * applies the umask, hence the chmod.
   * @param string $dir Directory to create
   * @return bool True if the directory exists afterwards
   */
  public static function createRepositoryDir($dir)
  {
    if (is_dir($dir)) {
      return true;
    }
    if (!@mkdir($dir, self::REPOSITORY_DIR_MODE, true) && !is_dir($dir)) {
      return false;
    }
    @chmod($dir, self::REPOSITORY_DIR_MODE);
    return true;
  }
}
