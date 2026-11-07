<?php
/*
 SPDX-FileCopyrightText: © 2026 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Reuser {

  /* RepPath() needs the reppath binary and a file repository. This stand-in
     resolves a pfile id to its file the same way, by pfile_pk alone, but in
     a temporary directory. Dir2Browse() only builds the breadcrumb. */
  function RepPath($pfileId, $repo = "files")
  {
    return \ReuseFileDiffViewPluginTest::repPath($pfileId);
  }

  function Dir2Browse()
  {
    return '';
  }

}

namespace {

  use Fossology\Lib\Auth\Auth;
  use Fossology\Lib\Dao\UploadDao;
  use Fossology\Lib\Dao\UploadPermissionDao;
  use Fossology\Lib\Db\DbManager;
  use Fossology\Lib\Test\TestPgDb;
  use Fossology\Reuser\ReuseFileDiffViewPlugin;
  use Mockery as M;
  use Monolog\Handler\NullHandler;
  use Monolog\Logger;

  require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
  require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');

  /**
   * @class ReuseFileDiffViewPluginTest
   * @brief Access checks of the reuse file diff view, against a real test db
   * @runTestsInSeparateProcesses
   * @preserveGlobalState disabled
   *
   * Group A may read uploads 1 and 3, group B may read upload 2. A user of
   * group A must not be able to read group B's files or clearing decisions
   * by passing group B's ids as reuse, currentPfile or reusedPfile.
   */
  class ReuseFileDiffViewPluginTest extends \PHPUnit\Framework\TestCase
  {
    const GROUP_A = 2;
    const GROUP_B = 3;

    /** @var TestPgDb */
    private $testDb;
    /** @var DbManager */
    private static $dbManager;
    /** @var string */
    private static $repoDir;
    /** @var ReuseFileDiffViewPlugin */
    private $plugin;
    /** @var array|null */
    private $renderedVars;

    protected function setUp(): void
    {
      /* Set first: tearDown() empties this directory, also after a failed setUp() */
      self::$repoDir = sys_get_temp_dir() . '/reusediffview-' . getmypid();
      $this->testDb = new TestPgDb('reusediffview');
      self::$dbManager = $this->testDb->getDbManager();
      $this->testDb->createPlainTables(['upload', 'uploadtree', 'pfile',
        'perm_upload', 'license_ref', 'license_file', 'clearing_decision',
        'clearing_decision_event', 'clearing_event']);
      @mkdir(self::$repoDir);

      foreach ([1 => 'a-target.zip', 2 => 'b-private.zip', 3 => 'a-reused.zip'] as $uploadId => $name) {
        $this->insert('upload', ['upload_pk' => $uploadId, 'upload_filename' => $name,
          'uploadtree_tablename' => 'uploadtree', 'public_perm' => Auth::PERM_NONE]);
      }
      $perms = [[1, self::GROUP_A], [3, self::GROUP_A], [2, self::GROUP_B]];
      foreach ($perms as $i => $perm) {
        $this->insert('perm_upload', ['perm_upload_pk' => $i + 1, 'perm' => Auth::PERM_ADMIN,
          'upload_fk' => $perm[0], 'group_fk' => $perm[1]]);
      }

      /* pfile => [upload, uploadtree_pk, content] */
      $files = [
        10 => [1, 101, "shared line\nA current\n"],
        11 => [3, 301, "shared line\nA reused\n"],
        20 => [2, 201, "B SECRET LINE\n"],
        21 => [2, 202, "B other file\n"],
      ];
      foreach ($files as $pfileId => list($uploadId, $itemId, $content)) {
        $sha1 = sha1($content);
        $md5 = md5($content);
        $size = strlen($content);
        $this->insert('pfile', ['pfile_pk' => $pfileId, 'pfile_sha1' => $sha1,
          'pfile_md5' => $md5, 'pfile_sha256' => hash('sha256', $content),
          'pfile_size' => $size]);
        file_put_contents(self::$repoDir . "/$sha1.$md5.$size", $content);
        $this->insert('uploadtree', ['uploadtree_pk' => $itemId, 'upload_fk' => $uploadId,
          'pfile_fk' => $pfileId, 'ufile_mode' => 33188, 'lft' => 1, 'rgt' => 2,
          'ufile_name' => "file$pfileId"]);
      }

      /* Group B's scanner finding on pfile 21 and decision on item 202 */
      $this->insert('license_ref', ['rf_pk' => 1, 'rf_shortname' => 'GroupB-Concluded']);
      $this->insert('license_ref', ['rf_pk' => 2, 'rf_shortname' => 'GroupB-Scanned']);
      $this->insert('license_file', ['fl_pk' => 1, 'rf_fk' => 2, 'pfile_fk' => 21]);
      $this->insert('clearing_event', ['clearing_event_pk' => 1, 'uploadtree_fk' => 202,
        'rf_fk' => 1, 'removed' => false, 'type_fk' => 1, 'group_fk' => self::GROUP_B]);
      $this->insert('clearing_decision', ['clearing_decision_pk' => 1, 'uploadtree_fk' => 202,
        'pfile_fk' => 21, 'group_fk' => self::GROUP_B]);
      $this->insert('clearing_decision_event', ['clearing_decision_fk' => 1,
        'clearing_event_fk' => 1]);

      /* A logged-in, normal user of group A */
      $_SESSION = [Auth::USER_NAME => 'alice', Auth::USER_LEVEL => Auth::PERM_WRITE];
      $GLOBALS['SysConf'] = ['auth' => [Auth::GROUP_ID => self::GROUP_A]];
      $GLOBALS['Plugins'] = ['browse' => (object) ['State' => PLUGIN_STATE_READY]];

      $logger = new Logger('test');
      $logger->pushHandler(new NullHandler());
      $template = M::mock();
      $template->shouldReceive('render')->andReturnUsing(function ($vars) {
        $this->renderedVars = $vars;
        return 'rendered';
      });
      $twig = M::mock();
      $twig->shouldReceive('load')->andReturn($template);
      $services = [
        'session' => M::mock('Symfony\Component\HttpFoundation\Session\SessionInterface'),
        'twig.environment' => $twig,
        'logger' => $logger,
        'ui.component.menu' => M::mock('Fossology\Lib\UI\Component\Menu')->shouldIgnoreMissing(''),
        'ui.component.micromenu' => M::mock('Fossology\Lib\UI\Component\MicroMenu'),
        'db.manager' => self::$dbManager,
        'dao.upload' => new UploadDao(self::$dbManager, $logger,
          new UploadPermissionDao(self::$dbManager, $logger)),
      ];
      $GLOBALS['container'] = M::mock('ContainerBuilder');
      $GLOBALS['container']->shouldReceive('get')->andReturnUsing(function ($name) use ($services) {
        return $services[$name];
      });

      require_once(dirname(dirname(dirname(__DIR__))) . '/reuser/ui/ReuseFileDiffViewPlugin.php');
      $this->plugin = $GLOBALS['Plugins'][ReuseFileDiffViewPlugin::NAME];
    }

    protected function tearDown(): void
    {
      array_map('unlink', glob(self::$repoDir . '/*'));
      @rmdir(self::$repoDir);
      M::close();
      if ($this->testDb) {
        $this->testDb->fullDestruct();
      }
      $this->testDb = null;
    }

    private function insert($table, $row)
    {
      self::$dbManager->insertTableRow($table, $row);
    }

    /**
     * @param int $pfileId
     * @return string|null path of the pfile in the test repository
     */
    public static function repPath($pfileId)
    {
      $row = self::$dbManager->getSingleRow("SELECT * FROM pfile WHERE pfile_pk = $1",
        [$pfileId], __METHOD__);
      if (empty($row['pfile_sha1'])) {
        return null;
      }
      return self::$repoDir . "/$row[pfile_sha1].$row[pfile_md5].$row[pfile_size]";
    }

    /**
     * Request the diff view the way index.php does, through getResponse().
     * A PHP warning or notice on the way fails the test.
     * @return \Symfony\Component\HttpFoundation\Response
     */
    private function requestDiff($reuseId, $currentPfile, $reusedPfile)
    {
      $_GET = ['mod' => ReuseFileDiffViewPlugin::NAME, 'upload' => 1, 'item' => 101,
        'reuse' => $reuseId, 'currentPfile' => $currentPfile, 'reusedPfile' => $reusedPfile];
      set_error_handler(function ($level, $message, $file, $line) {
        throw new \ErrorException($message, 0, $level, $file, $line);
      }, E_WARNING | E_NOTICE);
      try {
        return $this->plugin->getResponse();
      } finally {
        restore_error_handler();
      }
    }

    /**
     * @return string file lines and license names handed to the template
     */
    private function renderedText()
    {
      if ($this->renderedVars === null) {
        return '';
      }
      return json_encode([array_column($this->renderedVars['diffData'], 'content'),
        array_keys($this->renderedVars['allLicenses'])]);
    }

    /**
     * @test
     * -# Request a diff of an own file against a file of group B's upload,
     *    passing group B's upload as reuse.
     * -# Check that neither the file nor group B's clearing decision is shown.
     */
    public function testReuseUploadOfOtherGroupIsRefused()
    {
      $response = $this->requestDiff(2, 10, 21);

      $this->assertStringNotContainsString('B other file', $this->renderedText());
      $this->assertStringNotContainsString('GroupB-Concluded', $this->renderedText());
      $this->assertSame(403, $response->getStatusCode());
    }

    /**
     * @test
     * -# Request a diff with a currentPfile of group B, passing uploads that
     *    group A may read as upload and reuse.
     * -# Check that the file is not shown.
     */
    public function testCurrentPfileOutsideTheUploadIsRefused()
    {
      $response = $this->requestDiff(3, 20, 11);

      $this->assertStringNotContainsString('B SECRET LINE', $this->renderedText());
      $this->assertSame(404, $response->getStatusCode());
    }

    /**
     * @test
     * -# Request a diff with a reusedPfile of group B, passing uploads that
     *    group A may read as upload and reuse.
     * -# Check that neither file content nor scanner finding is shown.
     */
    public function testReusedPfileOutsideTheReuseUploadIsRefused()
    {
      $response = $this->requestDiff(3, 10, 21);

      $this->assertStringNotContainsString('B other file', $this->renderedText());
      $this->assertStringNotContainsString('GroupB-Scanned', $this->renderedText());
      $this->assertSame(404, $response->getStatusCode());
    }

    /**
     * @test
     * -# Request a diff of a file of upload 1 against a file of upload 3.
     * -# Check that the diff of both files is rendered.
     */
    public function testFilesOfAccessibleUploadsAreDiffed()
    {
      $response = $this->requestDiff(3, 10, 11);

      $this->assertSame(200, $response->getStatusCode());
      $this->assertStringContainsString('A current', $this->renderedText());
      $this->assertStringContainsString('A reused', $this->renderedText());
    }
  }

}
