<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\CliXml\Test;

use Fossology\CliXml\CliXml;
use PHPUnit\Framework\TestCase;
use ReflectionClass;
use ReflectionMethod;

require_once __DIR__ . '/../../../vendor/autoload.php';
if (!class_exists(CliXml::class, false)) {
  $agentSource = file_get_contents(__DIR__ . '/../../agent/clixml.php');
  $runnerPos = strpos($agentSource, '$agent = new CliXml();');
  if ($runnerPos === false) {
    // Loading the whole file would start the agent's scheduler loop.
    throw new \RuntimeException('Cannot find the agent runner in clixml.php');
  }
  $classSource = substr($agentSource, 0, $runnerPos);
  $classSource = str_replace('include_once(__DIR__ . "/services.php");', '', $classSource);
  $classSource = str_replace('__DIR__', var_export(realpath(__DIR__ . '/../../agent'), true), $classSource);
  // tempnam() creates a new file only we can read, so no one can swap it.
  $tmpAgentFile = tempnam(sys_get_temp_dir(), 'clixml_agent_');
  if ($tmpAgentFile === false || file_put_contents($tmpAgentFile, $classSource) === false) {
    throw new \RuntimeException('Cannot write the CliXml class to a temporary file');
  }
  try {
    require_once $tmpAgentFile;
  } finally {
    unlink($tmpAgentFile);
  }
}

/**
 * @brief Unit tests for CliXml helper methods
 */
class CliXmlAgentTest extends TestCase
{
  /** @var CliXml */
  private $agent;

  protected function setUp(): void
  {
    $ref = new ReflectionClass(CliXml::class);
    $this->agent = $ref->newInstanceWithoutConstructor();
  }

  private function invokeProtected(string $method, array &$args)
  {
    $ref = new ReflectionMethod(CliXml::class, $method);
    return $ref->invokeArgs($this->agent, $args);
  }

  public function testPreWorkOnArgsFlpSplitsCombinedOption(): void
  {
    $args = [CliXml::UPLOAD_ADDS => '12,13 --' . CliXml::OUTPUT_FORMAT_KEY . '=xml'];
    $callArgs = [$args, CliXml::UPLOAD_ADDS, CliXml::OUTPUT_FORMAT_KEY];

    $result = $this->invokeProtected('preWorkOnArgsFlp', $callArgs);

    $this->assertSame([
      CliXml::UPLOAD_ADDS => '12,13',
      CliXml::OUTPUT_FORMAT_KEY => 'xml'
    ], $result);
  }

  public function testPreWorkOnArgsFlpLeavesUncombinedArgsUntouched(): void
  {
    $args = [CliXml::UPLOAD_ADDS => '12,13'];
    $callArgs = [$args, CliXml::UPLOAD_ADDS, CliXml::OUTPUT_FORMAT_KEY];

    $result = $this->invokeProtected('preWorkOnArgsFlp', $callArgs);

    $this->assertSame([CliXml::UPLOAD_ADDS => '12,13'], $result);
  }

  public function testPreWorkOnArgsSplitsWhenOutputFormatMissingOrEmpty(): void
  {
    $missingArgs = [[CliXml::UPLOAD_ADDS => '5 --' . CliXml::OUTPUT_FORMAT_KEY . '=xml']];
    $this->assertSame([
      CliXml::UPLOAD_ADDS => '5',
      CliXml::OUTPUT_FORMAT_KEY => 'xml'
    ], $this->invokeProtected('preWorkOnArgs', $missingArgs));

    $emptyArgs = [[
      CliXml::UPLOAD_ADDS => '7 --' . CliXml::OUTPUT_FORMAT_KEY . '=xml',
      CliXml::OUTPUT_FORMAT_KEY => ''
    ]];
    $this->assertSame([
      CliXml::UPLOAD_ADDS => '7',
      CliXml::OUTPUT_FORMAT_KEY => 'xml'
    ], $this->invokeProtected('preWorkOnArgs', $emptyArgs));
  }

  public function testRemoveDuplicateAcknowledgementsHandlesEmptyDisabledAndDuplicates(): void
  {
    $count = 0;
    $emptyArgs = [[], &$count, true];
    $this->assertSame([], $this->invokeProtected('removeDuplicateAcknowledgements', $emptyArgs));
    $this->assertSame(0, $count);

    $licenses = [
      ['licenseId' => '1', 'acknowledgement' => ['Ack A', '', 'Ack A', 'Ack B']],
      ['licenseId' => '2']
    ];

    $disabledCount = 0;
    $disabledArgs = [$licenses, &$disabledCount, false];
    $disabled = $this->invokeProtected('removeDuplicateAcknowledgements', $disabledArgs);
    $this->assertNull($disabled[0]['acknowledgement']);
    $this->assertNull($disabled[1]['acknowledgement']);
    $this->assertSame(0, $disabledCount);

    $enabledCount = 0;
    $enabledArgs = [$licenses, &$enabledCount, true];
    $enabled = $this->invokeProtected('removeDuplicateAcknowledgements', $enabledArgs);
    $this->assertSame([0 => 'Ack A', 3 => 'Ack B'], $enabled[0]['acknowledgement']);
    $this->assertArrayNotHasKey('acknowledgement', $enabled[1]);
    $this->assertSame(2, $enabledCount);
  }

  public function testRiskMappingMapsAllLevelsAndMissingRisk(): void
  {
    $input = [
      ['licenseId' => '1'],
      ['licenseId' => '2', 'risk' => '0'],
      ['licenseId' => '3', 'risk' => '1'],
      ['licenseId' => '4', 'risk' => '2'],
      ['licenseId' => '5', 'risk' => '3'],
      ['licenseId' => '6', 'risk' => '4'],
      ['licenseId' => '7', 'risk' => '5']
    ];
    $args = [$input];

    $result = $this->invokeProtected('riskMapping', $args);
    $mapped = array_column($result, 'risk');

    $this->assertSame([
      'otherwhite',
      'otherwhite',
      'otherwhite',
      'otheryellow',
      'otheryellow',
      'otherred',
      'otherred'
    ], $mapped);
  }

  public function testReArrangeMainLicMovesMatchingLicensesAndHandlesAcknowledgements(): void
  {
    $contents = [
      'licenses' => [
        [
          'licenseId' => '10',
          'content' => 'MIT',
          'name' => 'MIT License',
          'text' => 'MIT full text',
          'risk' => 'otherwhite',
          'acknowledgement' => ['MIT ack']
        ],
        [
          'licenseId' => '20',
          'content' => 'ISC',
          'name' => 'ISC License',
          'text' => 'ISC text',
          'risk' => 'otherwhite'
        ]
      ],
      'licensesMain' => [
        [
          'licenseId' => '10',
          'content' => 'MIT',
          'name' => 'MIT License',
          'text' => 'MIT stub',
          'risk' => 'otherwhite'
        ],
        [
          'licenseId' => '30',
          'content' => 'Apache-2.0',
          'name' => 'Apache License 2.0',
          'text' => 'Apache text',
          'risk' => 'otheryellow',
          'acknowledgement' => ['Apache ack']
        ]
      ]
    ];

    $withAckArgs = [$contents, true];
    $withAck = $this->invokeProtected('reArrangeMainLic', $withAckArgs);

    $this->assertCount(1, $withAck['licenses']);
    $this->assertSame('ISC', array_values($withAck['licenses'])[0]['content']);
    $this->assertCount(2, $withAck['licensesMain']);
    $this->assertSame('MIT full text', $withAck['licensesMain'][0]['textMain']);
    $this->assertSame(['MIT ack'], $withAck['licensesMain'][0]['acknowledgementMain']);
    $this->assertSame('Apache-2.0', $withAck['licensesMain'][1]['contentMain']);
    $this->assertSame(['Apache ack'], $withAck['licensesMain'][1]['acknowledgementMain']);
    $this->assertArrayNotHasKey('content', $withAck['licensesMain'][0]);
    $this->assertArrayNotHasKey('acknowledgement', $withAck['licensesMain'][0]);

    $withoutAckArgs = [$contents, false];
    $withoutAck = $this->invokeProtected('reArrangeMainLic', $withoutAckArgs);
    foreach ($withoutAck['licensesMain'] as $mainLicense) {
      $this->assertArrayNotHasKey('acknowledgementMain', $mainLicense);
      $this->assertArrayNotHasKey('acknowledgement', $mainLicense);
    }
  }

  public function testReArrangeMainLicWithoutMainLicensesKeepsLicenses(): void
  {
    $licenses = [
      ['licenseId' => '20', 'content' => 'ISC', 'name' => 'ISC License',
        'text' => 'ISC text', 'risk' => 'otherwhite']
    ];
    $args = [['licenses' => $licenses, 'licensesMain' => []], true];

    $result = $this->invokeProtected('reArrangeMainLic', $args);

    $this->assertSame([], $result['licensesMain']);
    $this->assertSame($licenses, $result['licenses']);
  }

  public function testReArrangeMainLicWithoutLicensesKeepsMainLicenses(): void
  {
    $args = [[
      'licenses' => [],
      'licensesMain' => [
        ['licenseId' => '30', 'content' => 'Apache-2.0', 'name' => 'Apache License 2.0',
          'text' => 'Apache text', 'risk' => 'otheryellow']
      ]
    ], true];

    $result = $this->invokeProtected('reArrangeMainLic', $args);

    $this->assertSame([], $result['licenses']);
    $this->assertSame([[
      'licenseId' => '30',
      'name' => 'Apache License 2.0',
      'contentMain' => 'Apache-2.0',
      'nameMain' => 'Apache License 2.0',
      'textMain' => 'Apache text',
      'riskMain' => 'otheryellow'
    ]], $result['licensesMain']);
  }

  public function testReArrangeContentMapsRisksObligationsAndEscapesCdata(): void
  {
    $contents = [
      'licensesMain' => [['licenseId' => '1', 'risk' => '4']],
      'licenses' => [['licenseId' => '2', 'risk' => '2']],
      'obligations' => [['text' => 'Include notice', 'topic' => 'Notice', 'license' => 'MIT']],
      'copyrights' => [[
        'content' => 'Copyright &amp; Co ]]> end',
        'comments' => 'Note &lt;1&gt; ]]>',
        'files' => ['a.c'],
        'hash' => 'h1'
      ]],
      'ecc' => [[
        'content' => 'ECC ]]>',
        'comments' => 'ECC &amp; note',
        'files' => ['b.c'],
        'hash' => 'h2'
      ]],
      'ipra' => [[
        'content' => 'IPRA &amp; Co',
        'comments' => 'IPRA ]]>',
        'files' => ['c.c'],
        'hash' => 'h3'
      ]],
      'irreComments' => [['content' => 'MIT', 'text' => 'irre note']],
      'licensesIrre' => [['fullPath' => 'src/irre.c']],
      'licensesDNUComment' => [['content' => 'GPL', 'text' => 'dnu note']],
      'licensesDNU' => [['fullPath' => 'src/dnu.c']]
    ];

    $args = [$contents];
    $result = $this->invokeProtected('reArrangeContent', $args);

    $this->assertSame('otherred', $result['licensesMain'][0]['risk']);
    $this->assertSame('otheryellow', $result['licenses'][0]['risk']);
    $this->assertSame([['obliText' => 'Include notice', 'topic' => 'Notice', 'license' => 'MIT']], $result['obligations']);
    $this->assertSame('Copyright & Co ]]&gt; end', $result['copyrights'][0]['contentCopy']);
    $this->assertSame('Note <1> ]]&gt;', $result['copyrights'][0]['comments']);
    $this->assertSame('ECC ]]&gt;', $result['ecc'][0]['contentEcc']);
    $this->assertSame('ECC & note', $result['ecc'][0]['commentsEcc']);
    $this->assertSame('IPRA & Co', $result['ipra'][0]['contentIpra']);
    $this->assertSame('IPRA ]]&gt;', $result['ipra'][0]['commentsIpra']);
    $this->assertSame([['contentIrre' => 'MIT', 'textIrre' => 'irre note']], $result['irreComments']);
    $this->assertSame([['filesIrre' => 'src/irre.c']], $result['licensesIrre']);
    $this->assertSame([['contentDNU' => 'GPL', 'textDNU' => 'dnu note']], $result['licensesDNUComment']);
    $this->assertSame([['filesDNU' => 'src/dnu.c']], $result['licensesDNU']);
  }
}
