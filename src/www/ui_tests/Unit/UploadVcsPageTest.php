<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace {
  use Fossology\Lib\Auth\Auth;
  use Fossology\UI\Page\UploadVcsPage;
  use Symfony\Component\HttpFoundation\Request;
  use Symfony\Component\HttpFoundation\Session\Session;
  use Symfony\Component\HttpFoundation\Session\Storage\MockArraySessionStorage;

  require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
  require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');
  require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-menu.php');

  /**
   * @runTestsInSeparateProcesses
   * @preserveGlobalState disabled
   */
  class UploadVcsPageTest extends \PHPUnit\Framework\TestCase
  {
    protected function setUp(): void
    {
      // Load scheduling stubs only in this test's isolated process.
      require_once(__DIR__ . '/testdata/UploadVcsPageFunctions.php');
      $GLOBALS['SysConf'] = [];
      $GLOBALS['container'] = new class {
        public function get($name)
        {
          return new \stdClass();
        }
      };
      $GLOBALS['MenuList'] = [];
      $GLOBALS['Plugins'] = [];
      require_once(__DIR__ . '/../../ui/page/UploadVcsPage.php');
      $GLOBALS['vcsUploadCalls'] = 0;
      $GLOBALS['vcsJobArgs'] = null;
      $_SESSION[Auth::USER_ID] = 1;
      $_SESSION[Auth::GROUP_ID] = 1;
      foreach (['agent_unpack', 'agent_adj2nest'] as $name) {
        $GLOBALS['Plugins'][$name] = new class {
          public function AgentAdd($jobId, $uploadId, &$error, $dependencies, $args = '')
          {
            return 78;
          }
        };
      }
    }

    private function upload(array $values)
    {
      $request = new Request([], $values + [
        'folder' => '2', 'descriptionInputName' => '',
        'geturl' => 'https://github.com/octocat/Hello-World.git',
        'vcstype' => 'Git', 'uploadformbuild' => 'test',
        'name' => '', 'branch' => '', 'username' => '', 'passwd' => ''
      ]);
      $session = new Session(new MockArraySessionStorage());
      $session->set('uploadformbuild', 'test');
      $request->setSession($session);
      // postUploadAddJobs() schedules optional scanners, outside this test.
      $page = \Mockery::mock(UploadVcsPage::class)->makePartial()->shouldAllowMockingProtectedMethods();
      $page->shouldReceive('postUploadAddJobs')->andReturn('uploaded');
      $method = new \ReflectionMethod(UploadVcsPage::class, 'handleUpload');
      $method->setAccessible(true);
      return $method->invoke($page, $request);
    }

    protected function tearDown(): void
    {
      \Mockery::close();
    }

    public static function validCommits()
    {
      return [
        'old form without commit' => [null, '', ''],
        'branch unchanged' => ['', 'main', "--single-branch --branch 'main'"],
        'SHA-1' => [str_repeat('a', 40), '', '--commit ' . str_repeat('a', 40) . ' '],
        'SHA-256 and branch' => [str_repeat('A', 64), 'main', '--commit ' . str_repeat('A', 64) . " --single-branch --branch 'main'"],
        'surrounding whitespace' => [' ' . str_repeat('b', 40) . ' ', '', '--commit ' . str_repeat('b', 40) . ' '],
      ];
    }

    /** @dataProvider validCommits */
    public function testSchedulesRevision($commit, $branch, $expectedOptions)
    {
      $values = ['branch' => $branch];
      if ($commit !== null) {
        $values['commit'] = $commit;
      }
      $result = $this->upload($values);
      $this->assertTrue($result[0]);
      $this->assertSame(1, $GLOBALS['vcsUploadCalls']);
      $this->assertSame('12 - https://github.com/octocat/Hello-World.git Git ' . $expectedOptions, $GLOBALS['vcsJobArgs']);
    }

    public static function invalidCommits()
    {
      return [
        ['main', 'Git'], [str_repeat('a', 39), 'Git'],
        [str_repeat('a', 41), 'Git'], [str_repeat('a', 65), 'Git'],
        [str_repeat('g', 40), 'Git'], [str_repeat('a', 40) . '; id', 'Git'],
        [str_repeat('a', 40) . "\n--branch main", 'Git'],
        [str_repeat('a', 40), 'SVN']
      ];
    }

    /** @dataProvider invalidCommits */
    public function testRejectsInvalidCommitBeforeCreatingUpload($commit, $type)
    {
      $result = $this->upload(['commit' => $commit, 'vcstype' => $type]);
      $this->assertFalse($result[0]);
      $this->assertSame(0, $GLOBALS['vcsUploadCalls']);
      $this->assertNull($GLOBALS['vcsJobArgs']);
    }

    public function testCredentialsPrecedeCommitOption()
    {
      $commit = str_repeat('a', 40);
      $result = $this->upload(['username' => 'user', 'passwd' => 'secret', 'commit' => $commit]);
      $this->assertTrue($result[0]);
      $this->assertStringContainsString('--username user --password secret --commit ' . $commit, $GLOBALS['vcsJobArgs']);
    }

    public function testCommitFieldIsRendered()
    {
      $page = \Mockery::mock(UploadVcsPage::class)->makePartial()->shouldAllowMockingProtectedMethods();
      $page->shouldReceive('mergeWithDefault')->andReturnUsing(function ($vars) {
        return $vars;
      });
      $page->shouldReceive('render')->once()->andReturnUsing(function ($name, $vars) {
        $loader = new \Twig\Loader\ChainLoader([
          new \Twig\Loader\ArrayLoader(['include/upload.html.twig' => '{% block fileselect %}{% endblock %}']),
          new \Twig\Loader\FilesystemLoader(__DIR__ . '/../../ui/template')
        ]);
        $twig = new \Twig\Environment($loader);
        $twig->addFilter(new \Twig\TwigFilter('trans', function ($value) {
          return $value;
        }));
        return $twig->render($name, $vars);
      });
      $method = new \ReflectionMethod(UploadVcsPage::class, 'handleView');
      $method->setAccessible(true);
      $html = $method->invoke($page, new Request(), []);
      $this->assertStringContainsString('name="commit"', $html);
      $this->assertStringContainsString('(Optional for Git) Commit ID', $html);
      $this->assertStringContainsString('maxlength="64"', $html);
    }

    public function testSvnWithoutCommitIsUnchanged()
    {
      $result = $this->upload(['vcstype' => 'SVN', 'branch' => 'ignored']);
      $this->assertTrue($result[0]);
      $this->assertSame('12 - https://github.com/octocat/Hello-World.git SVN ', $GLOBALS['vcsJobArgs']);
    }
  }
}
