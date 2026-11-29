<?php
/*
 SPDX-FileCopyrightText: © 2026 Ananya Singh <ananya.singh@siemens-healthineers.com>

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @file
 * @brief Renders unified report data as Markdown
 */

namespace Fossology\UnifiedReportMarkdown;

use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\Package\ComponentType;
use InvalidArgumentException;

/**
 * @class MarkdownReportWriter
 * @brief Converts the data collected by the agent into GFM tables and sections
 */
class MarkdownReportWriter
{
  /**
   * @brief Render the complete report
   * @param array $data Report data collected by the agent
   * @return string Markdown document
   */
  public function render(array $data): string
  {
    return $this->renderSummary($data) . $this->renderAssessment($data) .
      $this->renderCommonObligations($data) . $this->renderAdditionalObligations($data) .
      $this->renderAcknowledgements($data) . $this->renderExportRestrictions($data) .
      $this->renderPatentStatements($data) . $this->renderNotes($data) .
      $this->renderScanResults($data) . $this->renderMainLicenses($data) .
      $this->renderOtherLicenses($data) . $this->renderLicenseOverview($data) .
      $this->renderCopyrights($data) . $this->renderBulkFindings($data) .
      $this->renderNonFunctionalLicenses($data) . $this->renderIrrelevantFiles($data) .
      $this->renderDoNotUseFiles($data) . $this->renderNonFunctionalFiles($data) .
      $this->renderChangeLog($data) . $this->renderFooter($data);
  }

  public function renderSummary(array $data): string
  {
    $info = $data['reportInfo'] ?? array();
    $contents = $data['contents'] ?? array();
    $date = isset($data['timestamp']) ? date('Y/m/d', $data['timestamp']) : '';
    $createdBy = trim($date . ' ' . ($data['userName'] ?? ''));
    if (($data['groupName'] ?? '') !== '') {
      $createdBy = trim($createdBy . ' (' . $data['groupName'] . ')');
    }
    $componentId = $info['ri_component_id'] ?? '';
    if (!empty($componentId) && $componentId !== 'NA') {
      $type = ComponentType::TYPE_MAP[$info['ri_component_type'] ?? ''] ?? '';
      if ($type !== '') {
        $componentId = $type . ': ' . $componentId;
      }
    }
    $mainLicenses = $this->licenseNames($contents['licensesMain']['statements'] ?? array());
    $otherLicenses = $this->licenseNames($contents['licenses']['statements'] ?? array());
    $scanLicenses = implode(', ', array_column($contents['licensesHist']['statements'] ?? array(), 'licenseShortname'));
    $rows = array(
      array('Clearing Information', 'Department', $info['ri_department'] ?? ''),
      array('Clearing Information', 'Report Created by', $createdBy),
      array('Clearing Information', 'Analyzed by', $data['assignedToUserName'] ?? ''),
      array('Clearing Information', 'Reviewed by (opt.)', $info['ri_reviewed'] ?? ''),
      array('Clearing Information', 'Report release date', $info['ri_report_rel'] ?? ''),
      array('Component Information', 'Community', $info['ri_community'] ?? ''),
      array('Component Information', 'Component', $info['ri_component'] ?? ''),
      array('Component Information', 'Version', $info['ri_version'] ?? ''),
      array('Component Information', 'Component hash (SHA-1)', $data['hashes']['sha1'] ?? ''),
      array('Component Information', 'Release date', $info['ri_release_date'] ?? ''),
      array('Component Information', 'Component Id', $componentId),
      array('Component Information', 'Main license(s)', $mainLicenses !== '' ? $mainLicenses : 'Main License(s) Not selected.'),
      array('Component Information', 'Other license(s)', $otherLicenses !== '' ? $otherLicenses : 'License(s) Not Identified.'),
      array('Component Information', 'Fossology Upload/Package Link', array(
        'label' => $data['packageName'] ?? '', 'url' => $data['packageUri'] ?? ''
      )),
      array('Component Information', 'SW360 Portal Link', $info['ri_sw360_link'] ?? ''),
      array('Component Information', 'Result of License Scan', $scanLicenses !== '' ? $scanLicenses : 'No License found by the Scanner')
    );
    $markdown = "# OSS Component Clearing report\n\n";
    $header = $data['configuration']['ReportHeaderText'] ?? '';
    if ($header !== '') {
      $markdown .= '**' . $this->escapeText($header) . "**\n\n";
    }
    return $markdown . $this->renderTable(array('Section', 'Field', 'Value'), $rows);
  }

  public function renderAssessment(array $data): string
  {
    $settings = $data['unifiedColumns']['assessment'] ?? UploadDao::UNIFIED_REPORT_HEADINGS['assessment'];
    $heading = array_key_first($settings);
    if ($heading === null || !$settings[$heading]) {
      return '';
    }
    $info = $data['reportInfo'] ?? array();
    $selections = explode(',', $info['ri_ga_checkbox_selection'] ?? '');
    $rows = array(
      array('General assessment', $info['ri_general_assesment'] ?? ''),
      array('Source / binary integration notes', array('selections' => $selections, 'checkboxes' => array(
        0 => 'no critical files found, source code and binaries can be used as is',
        1 => 'critical files found, source code needs to be adapted and binaries possibly re-built'
      ))),
      array('Dependency notes', array('selections' => $selections, 'checkboxes' => array(
        2 => 'no dependencies found, neither in source code nor in binaries',
        3 => 'dependencies found in source code (see obligations)',
        4 => 'dependencies found in binaries (see obligations)'
      ), 'notes' => $info['ri_depnotes'] ?? '')),
      array('Export restrictions by copyright owner', array('selections' => $selections, 'checkboxes' => array(
        5 => 'no export restrictions found',
        6 => 'export restrictions found (see obligations)'
      ), 'notes' => $info['ri_exportnotes'] ?? '')),
      array('Restrictions for use (e.g. not for Nuclear Power) by copyright owner',
        array('selections' => $selections, 'checkboxes' => array(
          7 => 'no restrictions for use found',
          8 => 'restrictions for use found (see obligations)'
        ), 'notes' => $info['ri_copyrightnotes'] ?? '')),
      array('Additional notes', $info['ri_ga_additional'] ?? ''),
      array('General Risks (optional)', $info['ri_ga_risk'] ?? '')
    );
    return '## ' . $this->escapeText($heading) . "\n\n" .
      "The following table only contains significant obligations, restrictions & risks\n" .
      "for a quick overview; all obligations, restrictions & risks in the Required\n" .
      "license compliance tasks section must be considered.\n\n" .
      $this->renderTable(array('Field', 'Assessment'), $rows);
  }

  public function renderCommonObligations(array $data): string
  {
    $settings = $data['unifiedColumns']['compliancetasks'] ?? UploadDao::UNIFIED_REPORT_HEADINGS['compliancetasks'];
    $heading = array_key_first($settings);
    if ($heading === null || !$settings[$heading]) {
      return '';
    }
    $configuration = $data['configuration'] ?? array();
    $groups = array(
      'CommonObligation' => array('bold' => 'Documentation of license conditions and copyright notices in ' .
        'product documentation (README_OSS) is provided by this component clearing report:'),
      'AdditionalObligation' => array('bold' => 'Modifications in Source Code:',
        'text' => 'If modifications are permitted:'),
      'ObligationAndRisk' => array('bold' => 'Obligations and risk assessment regarding distribution')
    );
    $rows = array();
    $number = 1;
    foreach ($groups as $key => $label) {
      $rows[] = array($number++, $label);
      $rows = array_merge($rows, $this->obligationRows($configuration[$key] ?? ''));
    }
    return '## ' . $this->escapeText($heading) . "\n\n" .
      "### Common obligations, restrictions and risks:\n\n" .
      "There is a list of common rules which was defined to simplify the To-Dos for\n" .
      "development and distribution. The following list contains rules for development,\n" .
      "and distribution which must always be followed!\n\n" .
      $this->renderTable(array('No.', 'Common obligations, restrictions and risks'), $rows);
  }

  public function renderAdditionalObligations(array $data): string
  {
    $settings = $data['unifiedColumns']['compliancetasks'] ?? UploadDao::UNIFIED_REPORT_HEADINGS['compliancetasks'];
    $heading = array_key_first($settings);
    if ($heading === null || !$settings[$heading]) {
      return '';
    }
    $rows = array();
    foreach ($data['obligations'] ?? array() as $obligation) {
      $rows[] = array($obligation['topic'] ?? '', implode(',', $obligation['license'] ?? array()),
        $obligation['text'] ?? '');
    }
    if (empty($rows)) {
      $rows[] = array('', '', '');
    }
    return "### Additional obligations, restrictions & risks beyond common rules\n\n" .
      "This chapter contains all obligations in addition to \"common obligations,\n" .
      "restrictions and risks\" (common rules) of included OSS licenses (need to get\n" .
      "added manually during component clearing process).\n\n" .
      $this->renderTable(array('Obligation', 'License', 'License section reference and short Description'), $rows);
  }

  public function renderAcknowledgements(array $data): string
  {
    $settings = $data['unifiedColumns']['acknowledgements'] ?? UploadDao::UNIFIED_REPORT_HEADINGS['acknowledgements'];
    $heading = array_key_first($settings);
    if ($heading === null || !$settings[$heading]) {
      return '';
    }
    $rows = array();
    foreach ($data['contents']['licenseAcknowledgements']['statements'] ?? array() as $statement) {
      $files = $statement['files'] ?? array();
      asort($files);
      $rows[] = array(htmlspecialchars_decode($statement['content'] ?? '', ENT_NOQUOTES),
        htmlspecialchars_decode($statement['text'] ?? '', ENT_NOQUOTES), implode("\n", $files));
    }
    if (empty($rows)) {
      $rows[] = array('', '', '');
    }
    return '## ' . $this->escapeText($heading) . "\n\n" .
      $this->renderTable(array('Reference to the license', 'Text of acknowledgements', 'File path'), $rows);
  }

  public function renderExportRestrictions(array $data): string
  {
    $settings = $data['unifiedColumns']['exportrestrictions'] ?? UploadDao::UNIFIED_REPORT_HEADINGS['exportrestrictions'];
    $heading = array_key_first($settings);
    if ($heading === null || !$settings[$heading]) {
      return '';
    }
    $findings = $data['contents']['ecc'] ?? array();
    if (array_key_exists('statements', $findings)) {
      throw new InvalidArgumentException('Export restrictions require separate scannerFindings and userFindings');
    }
    $rows = array();
    foreach (array('userFindings', 'scannerFindings') as $source) {
      foreach ($findings[$source] ?? array() as $finding) {
        if (empty($finding['content'])) {
          continue;
        }
        $content = $source === 'scannerFindings' ?
          htmlspecialchars_decode($finding['content'], ENT_NOQUOTES) : $finding['content'];
        $files = $finding['files'] ?? array();
        asort($files);
        $rows[] = array($content, $finding['comments'] ?? '', implode("\n", $files));
      }
    }
    if (empty($rows)) {
      $rows[] = array('', '', '');
    }
    return '## ' . $this->escapeText($heading) . "\n\n" .
      "The content of this paragraph is not the result of the evaluation of the export\n" .
      "control experts (the ECCN). It contains information found by the scanner which\n" .
      "shall be taken in consideration by the export control experts during the\n" .
      "evaluation process. If the scanner identifies an ECCN it will be listed here.\n" .
      "(NOTE: The ECCN is seen as an attribute of the component release and thus it\n" .
      "shall be present in the component catalogue.)\n\n" .
      $this->renderTable(array('Statements', 'Comments', 'File path'), $rows);
  }

  public function renderPatentStatements(array $data): string
  {
    if ($this->sectionHeading($data, 'intellectualProperty') === null) {
      return '';
    }
    $findings = $data['contents']['ipra'] ?? array();
    if (array_key_exists('statements', $findings)) {
      throw new InvalidArgumentException('Patent statements require separate scannerFindings and userFindings');
    }
    return "## Patent Relevant Statements\n\n" .
      "The content of this paragraph is not the result of the evaluation of the IP\n" .
      "professionals. It contains information found by the scanner which shall be taken\n" .
      "in consideration by the IP professionals during the evaluation process.\n\n" .
      $this->findingsTable($findings, array('userFindings', 'scannerFindings'));
  }

  public function renderNotes(array $data): string
  {
    $heading = $this->sectionHeading($data, 'notes');
    if ($heading === null) {
      return '';
    }
    $rows = array();
    foreach ($data['contents']['licenseComments']['statements'] ?? array() as $statement) {
      $rows[] = $this->licenseRow($statement, true, true);
    }
    return '## ' . $this->escapeText($heading) . "\n\n" .
      "Only such source code of this component may be used-\n\n" .
      "- which has been checked by and obtained via the Clearing Center or\n" .
      "- which has been submitted to Clearing Support to be checked\n\n" .
      "Other source code or binaries from the Internet **must not be used.**\n\n" .
      "The following chapters are generated by the source code scanner.\n\n" .
      "### Notes on individual files\n\n" .
      $this->renderTable(array('License name', 'Comment Entered', 'File path'), $rows ?: array(array('', '', '')));
  }

  public function renderScanResults(array $data): string
  {
    $heading = $this->sectionHeading($data, 'scanresults');
    if ($heading === null) {
      return '';
    }
    $rows = array();
    foreach ($data['contents']['licensesHist']['statements'] ?? array() as $statement) {
      $counts = array($statement['scannerCount'] ?? '', $statement['editedCount'] ?? '');
      foreach ($counts as $count) {
        if ($count !== '' && !(is_int($count) && $count >= 0) &&
          !(is_string($count) && preg_match('/^(0|[1-9][0-9]*)$/D', $count))) {
          throw new InvalidArgumentException('License counts must be nonnegative integers or empty');
        }
      }
      $rows[] = array($counts[0], $counts[1], $statement['licenseShortname'] ?? '');
    }
    return $this->sectionTable($heading, array('Scanner count', 'Concluded license count', 'License name'), $rows);
  }

  public function renderMainLicenses(array $data): string
  {
    $heading = $this->sectionHeading($data, 'mainlicenses');
    if ($heading === null) {
      return '';
    }
    $rows = array();
    foreach ($data['contents']['licensesMain']['statements'] ?? array() as $statement) {
      $rows[] = $this->licenseRow($statement, array_key_exists('files', $statement), false);
    }
    return $this->sectionTable($heading, array('License name', 'License text', 'File path'), $rows);
  }

  public function renderOtherLicenses(array $data): string
  {
    $markdown = '';
    foreach (array('redlicense' => array('5', '4'), 'yellowlicense' => array('3', '2'),
      'whitelicense' => array('', '0', '1')) as $key => $risks) {
      $heading = $this->sectionHeading($data, $key);
      if ($heading === null) {
        continue;
      }
      $rows = array();
      foreach ($data['contents']['licenses']['statements'] ?? array() as $statement) {
        if (in_array($statement['risk'] ?? '', $risks)) {
          $rows[] = $this->licenseRow($statement, true, false);
        }
      }
      $markdown .= $this->sectionTable($heading, array('License name', 'License text', 'File path'), $rows);
    }
    return $markdown;
  }

  public function renderLicenseOverview(array $data): string
  {
    $heading = $this->sectionHeading($data, 'overviewwithwithoutobligations');
    if ($heading === null) {
      return '';
    }
    $rows = array();
    foreach ($data['obligations'] ?? array() as $obligation) {
      $rows[] = array(implode(',', $obligation['license'] ?? array()), $obligation['topic'] ?? '');
    }
    foreach ($data['whiteLists'] ?? array() as $license) {
      $rows[] = array($license, '');
    }
    return $this->sectionTable($heading, array('License ShortName', 'Obligation'), $rows);
  }

  public function renderCopyrights(array $data): string
  {
    $markdown = '';
    foreach (array('copyrights' => 'scannerFindings', 'copyrightsuf' => 'userFindings') as $key => $source) {
      $heading = $this->sectionHeading($data, $key);
      if ($heading !== null) {
        $findings = $data['contents']['copyrights'] ?? array();
        if (array_key_exists('statements', $findings)) {
          throw new InvalidArgumentException('Copyrights require separate scannerFindings and userFindings');
        }
        $markdown .= '## ' . $this->escapeText($heading) . "\n\n" . $this->findingsTable($findings, array($source));
      }
    }
    return $markdown;
  }

  public function renderBulkFindings(array $data): string
  {
    $heading = $this->sectionHeading($data, 'bulkfindings');
    if ($heading === null) {
      return '';
    }
    $rows = array();
    foreach ($data['contents']['bulkLicenses']['statements'] ?? array() as $statement) {
      $rows[] = $this->licenseRow($statement, false, false);
    }
    return $this->sectionTable($heading, array('License name', 'License text', 'File path'), $rows);
  }

  public function renderNonFunctionalLicenses(array $data): string
  {
    $heading = $this->sectionHeading($data, 'licensenf');
    if ($heading === null) {
      return '';
    }
    return '## ' . $this->escapeText($heading) . "\n\n" .
      "In this section the files and their licenses can be listed which do not \"go\"\n" .
      "into the delivered \"binary\", e.g. /test or /example.\n\n";
  }

  public function renderIrrelevantFiles(array $data): string
  {
    return $this->decisionFiles($data, $this->sectionHeading($data, 'irrelevantfiles'),
      'licensesIrre', 'Comment for Irrelevant files');
  }

  public function renderDoNotUseFiles(array $data): string
  {
    return $this->decisionFiles($data, $this->sectionHeading($data, 'dnufiles'),
      'licensesDNU', 'Comment for Do not use files');
  }

  public function renderNonFunctionalFiles(array $data): string
  {
    return $this->decisionFiles($data, 'Non functional Files',
      'licensesNonFunctional', 'Comment for Non functional files');
  }

  public function renderChangeLog(array $data): string
  {
    return $this->sectionTable($this->sectionHeading($data, 'changelog'),
      array('Last Update', 'Responsible', 'Comments'), array());
  }

  public function renderFooter(array $data): string
  {
    $date = isset($data['timestamp']) ? date('Y/m/d H:i:s T', $data['timestamp']) : '';
    $version = '#' . ($data['build']['COMMIT_HASH'] ?? '') . '-' . ($data['build']['COMMIT_DATE'] ?? '');
    $organization = $data['reportInfo']['ri_footer'] ?? '';
    $organization = trim($organization) === '' ? '&#32;' :
      str_replace('<br>', '&#10;', $this->escapeText($organization));
    return "---\n\n" . $organization . "<br>\n" .
      'Gen Date: ' . $this->escapeText($date) . "<br>\n" .
      'FOSSology Ver:' . str_replace('<br>', '&#10;', $this->escapeText($version)) . "\n";
  }

  private function sectionHeading(array $data, string $key): ?string
  {
    $settings = $data['unifiedColumns'][$key] ?? UploadDao::UNIFIED_REPORT_HEADINGS[$key];
    $heading = array_key_first($settings);
    return $heading !== null && $settings[$heading] ? (string) $heading : null;
  }

  private function sectionTable(?string $heading, array $columns, array $rows): string
  {
    if ($heading === null) {
      return '';
    }
    return '## ' . $this->escapeText($heading) . "\n\n" .
      $this->renderTable($columns, $rows ?: array(array_fill(0, count($columns), '')));
  }

  private function sortedLines(array $values): string
  {
    asort($values);
    return implode("\n", $values);
  }

  private function licenseRow(array $statement, bool $decodeName, bool $decodeText): array
  {
    $name = $statement['content'] ?? '';
    $text = $statement['text'] ?? '';
    return array($decodeName ? htmlspecialchars_decode($name, ENT_NOQUOTES) : $name,
      $decodeText ? htmlspecialchars_decode($text, ENT_NOQUOTES) : $text,
      $this->sortedLines($statement['files'] ?? array()));
  }

  private function findingsTable(array $findings, array $sources): string
  {
    $rows = array();
    foreach ($sources as $source) {
      foreach ($findings[$source] ?? array() as $finding) {
        if (!empty($finding['content'])) {
          $rows[] = array($source === 'scannerFindings' ?
            htmlspecialchars_decode($finding['content'], ENT_NOQUOTES) : $finding['content'],
            $finding['comments'] ?? '', $this->sortedLines($finding['files'] ?? array()));
        }
      }
    }
    return $this->renderTable(array('Statements', 'Comments', 'File path'), $rows ?: array(array('', '', '')));
  }

  private function decisionFiles(array $data, ?string $heading, string $key, string $commentHeading): string
  {
    if ($heading === null) {
      return '';
    }
    $rows = array();
    foreach ($data['contents'][$key]['statements'] ?? array() as $statement) {
      $rows[] = array($statement['content'] ?? '', $statement['fileName'] ?? '',
        $this->sortedLines($statement['licenses'] ?? array()));
    }
    $markdown = $this->sectionTable($heading, array('Path', 'Files', 'Licenses'), $rows);
    $rows = array();
    foreach ($data['contents'][$key . 'Comment']['statements'] ?? array() as $statement) {
      $rows[] = $this->licenseRow($statement, false, false);
    }
    return $markdown . '### ' . $commentHeading . "\n\n" .
      $this->renderTable(array('License name', 'Comment Entered', 'File path'), $rows ?: array(array('', '', '')));
  }

  private function obligationRows(string $text): array
  {
    $decoded = json_decode($text, true);
    if (json_last_error() !== JSON_ERROR_NONE || !is_array($decoded)) {
      return array(array('', $text));
    }
    $rows = array();
    foreach ($decoded as $key => $value) {
      if (!is_string($value)) {
        throw new InvalidArgumentException('Obligation JSON must contain string row values');
      }
      $rows[] = array($key, $value);
    }
    return $rows;
  }

  private function renderCheckboxes(array $choices, array $selections, $notes): string
  {
    $lines = array();
    foreach ($choices as $position => $label) {
      $checkbox = ($selections[$position] ?? '') === 'checked' ? '&#9745;' : '&#9744;';
      $lines[] = $checkbox . ' ' . $this->escapeText($label);
    }
    $markdown = implode('<br>', $lines);
    if (!empty($notes) && $notes !== 'NA') {
      $markdown .= '<br><br>' . $this->escapeText($notes);
    }
    return $markdown;
  }

  private function escapeText($value): string
  {
    $text = str_replace(array("\r\n", "\r"), "\n", (string) $value);
    $text = htmlspecialchars($text, ENT_NOQUOTES | ENT_SUBSTITUTE, 'UTF-8');
    $text = strtr($text, array(
      '\\' => '\\\\', '`' => '\\`', '*' => '\\*', '_' => '\\_',
      '[' => '\\[', ']' => '\\]', '(' => '\\(', ')' => '\\)',
      '#' => '\\#', '+' => '\\+', '-' => '\\-', '.' => '\\.',
      '!' => '\\!', '|' => '\\|', '~' => '\\~', ':' => '\\:', '@' => '\\@'
    ));
    return str_replace("\n", '<br>', $text);
  }

  private function renderTable(array $headers, array $rows): string
  {
    $lines = array('| ' . implode(' | ', array_map(array($this, 'escapeText'), $headers)) . ' |',
      '| ' . implode(' | ', array_fill(0, count($headers), '---')) . ' |');
    foreach ($rows as $row) {
      if (count($row) !== count($headers)) {
        throw new InvalidArgumentException('Table rows must match the column count');
      }
      $cells = array();
      foreach ($row as $value) {
        if (is_array($value) && isset($value['checkboxes'])) {
          $cells[] = $this->renderCheckboxes($value['checkboxes'], $value['selections'], $value['notes'] ?? '');
        } elseif (is_array($value) && isset($value['bold'])) {
          $cell = '**' . $this->escapeText($value['bold']) . '**';
          if (($value['text'] ?? '') !== '') {
            $cell .= '<br>' . $this->escapeText($value['text']);
          }
          $cells[] = $cell;
        } else {
          $cells[] = is_array($value) ? $this->renderLink($value['label'], $value['url']) : $this->escapeText($value);
        }
      }
      $lines[] = '| ' . implode(' | ', $cells) . ' |';
    }
    return implode("\n", $lines) . "\n\n";
  }

  private function renderLink($label, $url): string
  {
    if ($url === '') {
      return '';
    }
    $parts = parse_url($url);
    if ($parts === false || empty($parts['host']) ||
      !in_array(strtolower($parts['scheme'] ?? ''), array('http', 'https'), true) ||
      preg_match('/[\x00-\x1f\x7f]/', $url)) {
      throw new InvalidArgumentException('Report links must be absolute HTTP(S) URLs without control characters');
    }
    $destination = strtr($url, array(' ' => '%20', '\\' => '%5C', '<' => '%3C', '>' => '%3E',
      '(' => '%28', ')' => '%29', '"' => '%22', '`' => '%60', '|' => '%7C'));
    return '[' . $this->escapeText($label !== '' ? $label : $url) . '](<' .
      htmlspecialchars($destination, ENT_NOQUOTES | ENT_SUBSTITUTE, 'UTF-8') . '>)';
  }

  private function licenseNames(array $statements): string
  {
    $names = array();
    foreach ($statements as $statement) {
      $name = (string) ($statement['content'] ?? '');
      if (array_key_exists('files', $statement)) {
        $name = htmlspecialchars_decode($name, ENT_NOQUOTES);
      }
      if ($name !== '' && !in_array($name, $names, true)) {
        $names[] = $name;
      }
    }
    return implode(', ', $names);
  }
}