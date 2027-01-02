<?php
/*
 SPDX-FileCopyrightText: © FOSSology contributors
 SPDX-FileCopyrightText: © 2026 Ritik Ahirwar

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Agent\Copyright\UI;

use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\DecisionTypes;
use Fossology\Lib\Test\TestPgDb;
use Symfony\Component\HttpFoundation\Request;

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class XpviewTest extends \PHPUnit\Framework\TestCase
{
  public function testPlusSignsKeepManualFindingsDistinct()
  {
    require_once __DIR__ . '/../../../lib/php/common-dir.php';
    require_once __DIR__ . '/../../../lib/php/common-parm.php';
    require_once __DIR__ . '/../../../lib/php/common-plugin.php';

    // Skip the breadcrumb and file viewer in this isolated request.
    function Dir2Browse()
    {
      return '';
    }

    $GLOBALS['Plugins']['view'] = new class {
      public function getView()
      {
        return ['', ''];
      }
    };
    $GLOBALS['SysConf'] = ['auth' => ['UserId' => 1, 'GroupId' => 1]];
    $_SERVER['REQUEST_URI'] = '/repo/?mod=copyright-view&item=2';
    $upload = $this->createStub(UploadDao::class);
    $upload->method('isAccessible')->willReturn(true);
    $upload->method('getUploadtreeTableName')->willReturn('uploadtree_a');
    $upload->method('getUploadEntry')->willReturn([
      'ufile_mode' => 0, 'pfile_fk' => 4
    ]);
    $agent = $this->createStub(AgentDao::class);
    $agent->method('arsTableExists')->willReturn(false);

    $db = new TestPgDb('xpview');
    try {
      $db->createPlainTables(['copyright_decision']);
      $db->createSequences(['copyright_decision_pk_seq']);
      $db->alterTables(['copyright_decision']);
      $dao = new CopyrightDao($db->getDbManager(), $upload);
      $view = new class($upload, $agent, $dao) extends Xpview {
        public function __construct($upload, $agent, $dao)
        {
          $this->uploadDao = $upload;
          $this->agentDao = $agent;
          $this->copyrightDao = $dao;
          $this->decisionTypes = new DecisionTypes();
          $this->decisionTableName = 'copyright_decision';
          $this->agentName = $this->tableName = 'copyright';
          $this->highlightTypeToStringMap = [];
        }

        public function submit($text, $comment)
        {
          $_POST = ['upload' => '1', 'lastItem' => '2', 'changedSomething' => 'true',
            'clearingTypes' => DecisionTypes::IDENTIFIED, 'decision_pk' => '-1',
            'description' => 'A+B', 'textFinding' => $text, 'comment' => $comment];
          $this->handle(Request::create($_SERVER['REQUEST_URI'], 'POST', $_POST));
        }

        protected function mergeWithDefault($vars)
        {
          return $vars;
        }

        protected function render($templateName, $vars = null, $headers = null)
        {
        }
      };

      $view->submit('Copyright 2026 C', 'First');
      $view->submit('Copyright 2026 C++', 'X%20Y');
      $rows = $dao->getDecisions('copyright_decision', 4);
      $this->assertCount(2, $rows);
      $byText = array_column($rows, null, 'textfinding');
      $this->assertSame('First', $byText['Copyright 2026 C']['comment']);
      $this->assertSame('A+B', $byText['Copyright 2026 C++']['description']);
      $this->assertSame('X%20Y', $byText['Copyright 2026 C++']['comment']);
    } finally {
      $db->fullDestruct();
    }
  }
}
