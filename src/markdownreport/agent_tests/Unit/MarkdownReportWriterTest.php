<?php
/*
 SPDX-FileCopyrightText: © 2026 Ananya Singh <ananya.singh@siemens-healthineers.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @dir
 * @brief Unit tests for Markdown report agent
 * @file
 * @brief Unit tests for MarkdownReportWriter
 */

namespace Fossology\MarkdownReport\Test;

use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Report\XpClearedGetter;
use Fossology\Lib\Test\Reflectory;
use Fossology\MarkdownReport\MarkdownReportWriter;

require_once __DIR__ . '/../../agent/MarkdownReportWriter.php';

/**
 * @class MarkdownReportWriterTest
 * @brief Tests for MarkdownReportWriter
 */
class MarkdownReportWriterTest extends \PHPUnit\Framework\TestCase
{
  /** @var MarkdownReportWriter $writer */
  private $writer;

  protected function setUp() : void
  {
    $this->writer = new MarkdownReportWriter();
  }

  /**
   * @brief Minimal report data with all sections enabled
   * @return array
   */
  private function reportData()
  {
    return array(
      'timestamp' => 1430740398,
      'unifiedColumns' => UploadDao::UNIFIED_REPORT_HEADINGS,
      'contents' => array()
    );
  }

  /**
   * @test
   * -# Render a report with all sections enabled
   * -# Check that sections follow the unified report order
   */
  public function testRenderFollowsUnifiedReportSectionOrder()
  {
    $markdown = $this->writer->render($this->reportData());

    preg_match_all('/^#{1,2} .*$/m', $markdown, $matches);
    $this->assertEquals(array(
      '# OSS Component Clearing report',
      '## Assessment Summary',
      '## Required license compliance tasks',
      '## Acknowledgements',
      '## Export Restrictions',
      '## Patent Relevant Statements',
      '## Notes',
      '## Results of License Scan',
      '## Main Licenses',
      '## Other OSS Licenses \(red\) \- Do not Use Licenses',
      '## Other OSS Licenses \(yellow\) \- additional obligations to common rules \(e\.g\. copyleft\)',
      '## Other OSS Licenses \(white\) \- only common rules',
      '## Overview of All Licenses with or without Obligations',
      '## Copyrights',
      '## Copyrights \(User Findings\)',
      '## Bulk Findings',
      '## Non\-Functional Licenses',
      '## Irrelevant Files',
      '## Do not use Files',
      '## Non functional Files',
      '## Clearing Protocol Change Log'
    ), $matches[0]);
  }

  /**
   * @test
   * -# Disable a section and rename another one in the report settings
   * -# Check that the disabled section is omitted and the custom heading used
   */
  public function testRenderRespectsReportSectionSettings()
  {
    $data = $this->reportData();
    $data['unifiedColumns']['acknowledgements'] = array('Acknowledgements' => false);
    $data['unifiedColumns']['notes'] = array('Remarks' => true);
    $data['unifiedColumns']['intellectualProperty'] = array('Patent notes for release' => true);

    $markdown = $this->writer->render($data);

    $this->assertStringNotContainsString('## Acknowledgements', $markdown);
    $this->assertStringNotContainsString("## Notes\n", $markdown);
    $this->assertStringContainsString("## Remarks\n", $markdown);
    $this->assertStringNotContainsString("## Patent Relevant Statements\n", $markdown);
    $this->assertStringContainsString("## Patent notes for release\n", $markdown);
  }

  /**
   * @test
   * -# Pass values containing Markdown syntax and line breaks
   * -# Check that they cannot break the table structure
   */
  public function testTableCellsEscapeMarkdownAndLineBreaks()
  {
    $data = $this->reportData();
    $data['reportInfo'] = array('ri_department' => "a|b\n*c*");

    $markdown = $this->writer->renderSummary($data);

    $this->assertStringContainsString('| Clearing Information | Department | a\|b<br>\*c\* |', $markdown);
  }

  /**
   * @test
   * -# Pass concluded licenses with different risk levels
   * -# Check that each license is listed in its risk section only
   */
  public function testLicensesAreGroupedByRisk()
  {
    $data = $this->reportData();
    $data['contents']['licenses']['statements'] = array(
      array('content' => 'RedLicense', 'text' => 'red text', 'files' => array('b', 'a'), 'risk' => '5'),
      array('content' => 'YellowLicense', 'text' => 'yellow text', 'files' => array('c'), 'risk' => '2'),
      array('content' => 'WhiteLicense', 'text' => 'white text', 'files' => array('d'), 'risk' => '')
    );

    $sections = preg_split('/^## /m', $this->writer->renderOtherLicenses($data), -1, PREG_SPLIT_NO_EMPTY);

    $this->assertCount(3, $sections);
    $this->assertStringContainsString('| RedLicense | red text | a<br>b |', $sections[0]);
    $this->assertStringNotContainsString('YellowLicense', $sections[0]);
    $this->assertStringContainsString('| YellowLicense | yellow text | c |', $sections[1]);
    $this->assertStringNotContainsString('WhiteLicense', $sections[1]);
    $this->assertStringContainsString('| WhiteLicense | white text | d |', $sections[2]);
    $this->assertStringNotContainsString('RedLicense', $sections[2]);
  }

  /**
   * @test
   * -# Pass grouped obligations and licenses without obligations
   * -# Check the additional obligations and overview tables
   */
  public function testObligationsAreListed()
  {
    $data = $this->reportData();
    $data['obligations'] = array(
      array('topic' => 'Topic', 'text' => 'Obligation text', 'license' => array('LicA', 'LicB'))
    );
    $data['whiteLists'] = array('LicC');

    $this->assertStringContainsString('| Topic | LicA,LicB | Obligation text |',
      $this->writer->renderAdditionalObligations($data));
    $overview = $this->writer->renderLicenseOverview($data);
    $this->assertStringContainsString('| LicA,LicB | Topic |', $overview);
    $this->assertStringContainsString('| LicC |  |', $overview);
  }

  /**
   * @test
   * -# Pass a non HTTP(S) upload link
    * -# Check that the writer renders escaped text without a hyperlink
   */
    public function testUnsafeUploadLinkIsPlainText()
  {
    $data = $this->reportData();
    $data['packageName'] = 'upload.tar';
    $data['packageUri'] = 'javascript:alert(1)';

    $markdown = $this->writer->render($data);

    $this->assertStringContainsString('javascript\:alert\(1\)', $markdown);
    $this->assertStringNotContainsString('](<javascript', $markdown);
  }

  public function testRelativeUploadLinkIsPlainText()
  {
    $data = $this->reportData();
    $data['packageUri'] = '/repo/?mod=showjobs&upload=1';

    $markdown = $this->writer->render($data);

    $this->assertStringContainsString('/repo/?mod=showjobs&amp;upload=1', $markdown);
    $this->assertStringNotContainsString('](</repo/', $markdown);
  }

  public function testAbsoluteUploadLinkEscapesMarkdownCharacters()
  {
    $data = $this->reportData();
    $data['packageName'] = 'upload[1].tar';
    $data['packageUri'] = 'https://example.org/a (b)|c?x=1&y=2';

    $this->assertStringContainsString(
      '[upload\[1\]\.tar](<https://example.org/a%20%28b%29%7Cc?x=1&amp;y=2>)',
      $this->writer->render($data));
  }

  public function testUploadLinkWithNewlineIsPlainText()
  {
    $data = $this->reportData();
    $data['packageUri'] = "https://example.org/\n<script>alert(1)</script>";

    $markdown = $this->writer->render($data);

    $this->assertStringContainsString('&lt;script&gt;alert\(1\)&lt;/script&gt;', $markdown);
    $this->assertStringNotContainsString('](<https', $markdown);
    $this->assertStringNotContainsString('<script>', $markdown);
  }

  /** @dataProvider assessmentWarningsProvider */
  public function testAssessmentWarnings($hasDnu, $hasNonFunctional)
  {
    $data = $this->reportData();
    $data['contents']['licensesDNU']['statements'] = $hasDnu ? array(array()) : array();
    $data['contents']['licensesNonFunctional']['statements'] = $hasNonFunctional ? array(array()) : array();

    $markdown = $this->writer->renderAssessment($data);

    $this->assertSame($hasDnu, strpos($markdown, 'NOTE\: DO NOT USE files found\!') !== false);
    $this->assertSame($hasNonFunctional, strpos($markdown, 'NOTE\: Non functional files found\!') !== false);
    $data['unifiedColumns']['assessment'] = array('Assessment Summary' => false);
    $this->assertSame('', $this->writer->renderAssessment($data));
  }

  public static function assessmentWarningsProvider()
  {
    return array(array(false, false), array(true, false), array(false, true), array(true, true));
  }

  /** @dataProvider sectionSettingsProvider */
  public function testSharedSectionHeadingSettings($key, $method, $hasHeading)
  {
    $data = $this->reportData();
    $data['unifiedColumns'][$key] = array('Custom heading' => true);
    if ($hasHeading) {
      $this->assertStringContainsString("## Custom heading\n", $this->writer->$method($data));
    } else {
      $this->assertNotSame('', $this->writer->$method($data));
    }
    $data['unifiedColumns'][$key] = array('Custom heading' => false);
    $this->assertSame('', $this->writer->$method($data));
  }

  public static function sectionSettingsProvider()
  {
    return array(
      array('assessment', 'renderAssessment', true),
      array('compliancetasks', 'renderCommonObligations', true),
      array('compliancetasks', 'renderAdditionalObligations', false),
      array('acknowledgements', 'renderAcknowledgements', true),
      array('exportrestrictions', 'renderExportRestrictions', true)
    );
  }

  /** @dataProvider mergedFindingsProvider */
  public function testMergedFindingsMatchDocReport($key, $method)
  {
    $data = $this->reportData();
    $data['contents'][$key]['statements'] = array(
      array('content' => 'Statement &amp; &quot;restriction&quot;',
        'comments' => "reviewed|comment\nsecond line", 'files' => array('b', 'a')),
      array('content' => '', 'comments' => 'empty finding', 'files' => array('c'))
    );

    $markdown = $this->writer->$method($data);

    $this->assertStringContainsString(
      '| Statement &amp; "restriction" | reviewed\|comment<br>second line | a<br>b |', $markdown);
    $this->assertSame(1, substr_count($markdown, 'Statement &amp;'));
    $this->assertStringNotContainsString('empty finding', $markdown);
  }

  public static function mergedFindingsProvider()
  {
    return array(array('ecc', 'renderExportRestrictions'), array('ipra', 'renderPatentStatements'));
  }

  /** @dataProvider mergedFindingsProvider */
  public function testCommentedFindingsAreGroupedLikeDoc($key, $method)
  {
    $getter = (new \ReflectionClass(XpClearedGetter::class))->newInstanceWithoutConstructor();
    $agent = new class {
      public function heartbeat($count)
      {
      }
    };
    $statements = array();
    foreach (array('b', 'a') as $fileName) {
      $statements[] = array('content' => 'Scanner finding', 'text' => '',
        'textfinding' => 'User finding', 'comments' => 'Reviewed',
        'fileName' => $fileName, 'fileHash' => $fileName);
    }
    $data = $this->reportData();
    $data['contents'][$key] = Reflectory::invokeObjectsMethodnameWith($getter,
      'groupStatements', array($statements, true, $key, false, $agent));

    $markdown = $this->writer->$method($data);

    $this->assertCount(2, $data['contents'][$key]['statements']);
    $this->assertSame(1, substr_count($markdown, '| Scanner finding | Reviewed | a<br>b |'));
    $this->assertSame(1, substr_count($markdown, '| User finding | Reviewed | a<br>b |'));
  }

  public function testObligationJsonAcceptsScalarValues()
  {
    $data = $this->reportData();
    $data['configuration']['CommonObligation'] = '{"1":"a","2":3,"3":null,"4":true}';

    $markdown = $this->writer->render($data);

    $this->assertStringContainsString('| 1 | a |', $markdown);
    $this->assertStringContainsString('| 2 | 3 |', $markdown);
    $this->assertStringContainsString('| 3 |  |', $markdown);
    $this->assertStringContainsString('| 4 | 1 |', $markdown);
  }

  public function testNestedObligationJsonFallsBackToText()
  {
    $data = $this->reportData();
    $data['configuration']['CommonObligation'] = '{"1":{"nested":"a|b"}}';

    $this->assertStringContainsString('{"1"\:{"nested"\:"a\|b"}}', $this->writer->render($data));
  }

  public function testLicenseCountsAreEscapedDisplayValues()
  {
    $data = $this->reportData();
    $data['contents']['licensesHist']['statements'] = array(
      array('scannerCount' => -1, 'editedCount' => '-2', 'licenseShortname' => 'MIT'),
      array('scannerCount' => 'unknown|count', 'editedCount' => '', 'licenseShortname' => 'BSD')
    );

    $markdown = $this->writer->render($data);

    $this->assertStringContainsString('| \-1 | \-2 | MIT |', $markdown);
    $this->assertStringContainsString('| unknown\|count |  | BSD |', $markdown);
  }
}
