<?php
/*
 SPDX-FileCopyrightText: © 2026 Ananya Singh <ananya.singh@siemens-healthineers.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @dir
 * @brief Unit tests for unified report Markdown agent
 * @file
 * @brief Unit tests for MarkdownReportWriter
 */

namespace Fossology\UnifiedReportMarkdown\Test;

use Fossology\Lib\Dao\UploadDao;
use Fossology\UnifiedReportMarkdown\MarkdownReportWriter;
use InvalidArgumentException;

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

    $markdown = $this->writer->render($data);

    $this->assertStringNotContainsString('## Acknowledgements', $markdown);
    $this->assertStringNotContainsString("## Notes\n", $markdown);
    $this->assertStringContainsString("## Remarks\n", $markdown);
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
   * -# Check that the writer rejects it
   */
  public function testUnsafeUploadLinkIsRejected()
  {
    $data = $this->reportData();
    $data['packageName'] = 'upload.tar';
    $data['packageUri'] = 'javascript:alert(1)';

    $this->expectException(InvalidArgumentException::class);
    $this->writer->renderSummary($data);
  }
}
