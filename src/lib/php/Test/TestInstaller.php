<?php
/*
 SPDX-FileCopyrightText: © 2015 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Test;

require_once(dirname(dirname(dirname(__DIR__))) . "/vendor/autoload.php");

class TestInstaller
{
  /** @var string */
  private $sysConf;

  function __construct($sysConf)
  {
    $this->sysConf = $sysConf;
  }

  public function init()
  {
    $sysConf = $this->sysConf;

    $confFile = $sysConf."/fossology.conf";
    $fakeInstallationDir = "$sysConf/inst";

    $projectGroup = shell_exec('id -g -n');
    $projectUser = shell_exec('id -u -n');
    $config = "[FOSSOLOGY]\ndepth = 0\npath = $sysConf/repo\n" .
      "[DIRECTORIES]\nMODDIR = $fakeInstallationDir\n" .
      "PROJECTGROUP = $projectGroup\n" .
      "PROJECTUSER = $projectUser\n" .
      "PREFIX = $fakeInstallationDir\n" .
      "BINDIR = \$PREFIX/bin\n" .
      "SBINDIR = \$PREFIX/sbin\n" .
      "LIBEXECDIR = \$PREFIX/lib\n";
    file_put_contents($confFile, $config);

    if (! is_dir($fakeInstallationDir)) {
      mkdir($fakeInstallationDir, 0777, true);

      $libDir = dirname(dirname(dirname(__DIR__))) . "/lib";
      system("ln -sf $libDir $fakeInstallationDir/lib");

      if (! is_dir("$fakeInstallationDir/www/ui")) {
        mkdir("$fakeInstallationDir/www/ui/", 0777, true);
        touch("$fakeInstallationDir/www/ui/ui-menus.php");
      }
    }

    $topDir = dirname(__DIR__,4).'/build/install';
    system("install -D $topDir/VERSION $sysConf");
  }

  public function clear()
  {
    system("rm $this->sysConf/inst -rf");
    $versionFile = $this->sysConf."/VERSION";
    if (file_exists($versionFile)) {
      unlink($versionFile);
    }
    $confFile = $this->sysConf . "/fossology.conf";
    if (file_exists($confFile)) {
      unlink($confFile);
    }
  }

  public function install($srcDir)
  {
    if (!is_file("$srcDir/TestInstall.make")) {
      return false;
    }
    $sysConfDir = $this->sysConf;
    exec("make MODDIR=$sysConfDir DESTDIR= BINDIR=$sysConfDir SYSCONFDIR=$sysConfDir -C $srcDir --file=TestInstall.make install 2>&1", $unused, $rt);
    return ($rt != 0);
  }

  public function uninstall($srcDir)
  {
    if (!is_file("$srcDir/TestInstall.make")) {
      return false;
    }
    $sysConfDir = $this->sysConf;
    exec("make MODDIR=$sysConfDir DESTDIR= BINDIR=$sysConfDir SYSCONFDIR=$sysConfDir -C $srcDir --file=TestInstall.make uninstall 2>&1", $unused, $rt);
    $modEnabled = "$sysConfDir/mods-enabled";
    if (is_dir($modEnabled)) {
      rmdir($modEnabled);
    }
    return ($rt != 0);
  }

  public function cpRepo()
  {
    $testRepoDir = __DIR__;
    system("cp -a $testRepoDir/repo $this->sysConf/");
  }

  public function rmRepo()
  {
    system("rm $this->sysConf/repo -rf");
  }
}
