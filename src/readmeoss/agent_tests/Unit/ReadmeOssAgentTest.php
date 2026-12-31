<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\ReadmeOss\Test;

use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\Upload\Upload;
use Fossology\Lib\Report\LicenseClearedGetter;
use Fossology\Lib\Report\LicenseMainGetter;
use Fossology\Lib\Report\ReportUtils;
use Fossology\Lib\Report\XpClearedGetter;
use Mockery as M;
use PHPUnit\Framework\TestCase;
use ReflectionClass;
use ReflectionMethod;

require_once __DIR__ . '/../../../vendor/autoload.php';
if (!class_exists(\ReadmeOssAgent::class, false)) {
  $agentSource = file_get_contents(__DIR__ . '/../../agent/readmeoss.php');
  $runnerPos = strpos($agentSource, '$agent = new ReadmeOssAgent();');
  if ($runnerPos === false) {
    // Loading the whole file would start the agent's scheduler loop.
    throw new \RuntimeException('Cannot find the agent runner in readmeoss.php');
  }
  $classSource = substr($agentSource, 0, $runnerPos);
  $classSource = str_replace('__DIR__', var_export(realpath(__DIR__ . '/../../agent'), true), $classSource);
  // tempnam() creates a new file only we can read, so no one can swap it.
  $tmpAgentFile = tempnam(sys_get_temp_dir(), 'readmeoss_agent_');
  if ($tmpAgentFile === false || file_put_contents($tmpAgentFile, $classSource) === false) {
    throw new \RuntimeException('Cannot write the ReadmeOssAgent class to a temporary file');
  }
  try {
    require_once $tmpAgentFile;
  } finally {
    unlink($tmpAgentFile);
  }
}

/**
 * @brief Unit tests for ReadmeOssAgent formatting and report generation
 */
class ReadmeOssAgentTest extends TestCase
{
  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var \ReadmeOssAgent */
  private $agent;

  /** @var string[] */
  private $tempDirs = [];

  /** @var bool */
  private $hadSysConf;

  /** @var mixed */
  private $savedSysConf;

  protected function setUp(): void
  {
    $this->hadSysConf = array_key_exists('SysConf', $GLOBALS);
    $this->savedSysConf = $this->hadSysConf ? $GLOBALS['SysConf'] : null;
    $this->uploadDao = M::mock(UploadDao::class);
    $ref = new ReflectionClass(\ReadmeOssAgent::class);
    $this->agent = $ref->newInstanceWithoutConstructor();
    $this->setPrivateProperty($this->agent, 'uploadDao', $this->uploadDao);
  }

  protected function tearDown(): void
  {
    // M::close() throws on unmet expectations, so clean up first.
    try {
      // Tests change $SysConf, so give the next test the original back.
      if ($this->hadSysConf) {
        $GLOBALS['SysConf'] = $this->savedSysConf;
      } else {
        unset($GLOBALS['SysConf']);
      }
      foreach ($this->tempDirs as $dir) {
        if (is_dir($dir)) {
          $files = glob($dir . '/*');
          if ($files !== false) {
            foreach ($files as $file) {
              if (is_dir($file)) {
                array_map('unlink', glob($file . '/*') ?: []);
                rmdir($file);
              } else {
                unlink($file);
              }
            }
          }
          rmdir($dir);
        }
      }
      $this->tempDirs = [];
    } finally {
      M::close();
    }
  }

  /**
   * Create a new directory only the current user can access.
   * @return string
   */
  private function createPrivateTempDir(): string
  {
    $dir = tempnam(sys_get_temp_dir(), 'fossology-readmeoss-');
    // mkdir() fails if someone created the path after unlink(), it never reuses it.
    if ($dir === false || !unlink($dir) || !mkdir($dir, 0700)) {
      throw new \RuntimeException('Cannot create a private temporary directory');
    }
    $this->tempDirs[] = $dir;
    return $dir;
  }

  private function setPrivateProperty($object, string $name, $value): void
  {
    $ref = new ReflectionClass(\ReadmeOssAgent::class);
    $prop = $ref->getProperty($name);
    $prop->setValue($object, $value);
  }

  private function invokePrivate($object, string $method, array $args)
  {
    $ref = new ReflectionMethod(\ReadmeOssAgent::class, $method);
    return $ref->invokeArgs($object, $args);
  }

  public function testGenerateReportWithEmptyFindingsUsesNoticesPlaceholder()
  {
    $this->uploadDao
      ->shouldReceive('getReportInfo')
      ->with(1)
      ->once()
      ->andReturn(['ri_spdx_selection' => '']);

    $contents = [
      'licensesMain' => [],
      'licenses' => [],
      'licenseAcknowledgements' => [],
      'copyrights' => []
    ];

    $output = $this->invokePrivate($this->agent, 'generateReport', [$contents, 'pkg.tar.gz', 1]);
    $sep1 = str_repeat('=', 120);
    $sep2 = str_repeat('-', 120);
    $brk = "\r\n\r\n";

    $expected = $sep1 . $brk . 'pkg.tar.gz' . $brk . $sep2 . $brk
      . '<Copyright notices>' . $brk . '<notices>';
    $this->assertSame($expected, $output);
  }

  public function testGenerateReportIncludesAllSectionsAndCopyrights()
  {
    $this->uploadDao
      ->shouldReceive('getReportInfo')
      ->with(2)
      ->andReturn(['ri_spdx_selection' => 'checked,checked,']);

    $contents = [
      'licensesMain' => [
        ['content' => 'MIT', 'text' => "Line 1\nLine 2"]
      ],
      'licenses' => [
        ['content' => 'LicenseRef-fossology-Custom', 'text' => 'A &amp; B']
      ],
      'licenseAcknowledgements' => [
        ['content' => 'Apache-2.0', 'text' => 'Thanks']
      ],
      'copyrights' => [
        ['content' => 'Copyright (c) 2026 Example']
      ]
    ];

    $output = $this->invokePrivate($this->agent, 'generateReport', [$contents, 'app.tar.gz', 2]);

    $this->assertStringContainsString('MAIN LICENSES', $output);
    $this->assertStringContainsString("MIT\r\n\r\nLine 1\r\nLine 2", $output);
    $this->assertStringContainsString('OTHER LICENSES', $output);
    $this->assertStringContainsString('LicenseRef-fossology-Custom', $output);
    $this->assertStringContainsString('A & B', $output);
    $this->assertStringContainsString('ACKNOWLEDGEMENTS', $output);
    $this->assertStringContainsString('Thanks', $output);
    $this->assertStringContainsString("Copyright notices\r\n\r\nCopyright (c) 2026 Example", $output);
    $this->assertStringNotContainsString('<notices>', $output);
  }

  public function testCreateReadMeOSSFormatKeepsLicenseRefPrefixesWhenOsselotDisabled()
  {
    $this->uploadDao
      ->shouldReceive('getReportInfo')
      ->with(3)
      ->once()
      ->andReturn(['ri_spdx_selection' => 'checked,checked,']);

    $data = [
      ['content' => 'LicenseRef-fossology-MyLic', 'text' => "Text &amp; 1\nLine 2"]
    ];

    $formatted = $this->invokePrivate($this->agent, 'createReadMeOSSFormat', ['---', $data, 'text', "\r\n", 3]);

    $this->assertSame("LicenseRef-fossology-MyLic\r\nText & 1\r\nLine 2\r\n---\r\n", $formatted);
  }

  public function testCreateReadMeOSSFormatStripsLicenseRefPrefixesWhenOsselotEnabled()
  {
    $this->uploadDao
      ->shouldReceive('getReportInfo')
      ->with(4)
      ->once()
      ->andReturn(['ri_spdx_selection' => 'checked,checked,checked']);

    $data = [
      ['content' => 'LicenseRef-fossology-MyLic', 'text' => 'Text 1'],
      ['content' => 'LicenseRef-OtherLic', 'text' => 'Text 2']
    ];

    $formatted = $this->invokePrivate($this->agent, 'createReadMeOSSFormat', ['---', $data, 'text', "\r\n", 4]);

    $this->assertSame("MyLic\r\nText 1\r\n---\r\nOtherLic\r\nText 2\r\n---\r\n", $formatted);
  }

  public function testProcessUploadIdSkipsInaccessibleAndMergesAccessibleUploads()
  {
    global $SysConf;
    $tmpBase = $this->createPrivateTempDir();
    $SysConf['FOSSOLOGY']['path'] = $tmpBase;

    $agent = M::mock(\ReadmeOssAgent::class)->makePartial();
    $agent->shouldReceive('heartbeat')->andReturnNull();

    $licenseGetter = M::mock(LicenseClearedGetter::class);
    $cpGetter = M::mock(XpClearedGetter::class);
    $mainGetter = M::mock(LicenseMainGetter::class);
    $reportUtils = M::mock(ReportUtils::class);

    $this->setPrivateProperty($agent, 'uploadDao', $this->uploadDao);
    $this->setPrivateProperty($agent, 'licenseClearedGetter', $licenseGetter);
    $this->setPrivateProperty($agent, 'cpClearedGetter', $cpGetter);
    $this->setPrivateProperty($agent, 'licenseMainGetter', $mainGetter);
    $this->setPrivateProperty($agent, 'reportutils', $reportUtils);
    $this->setPrivateProperty($agent, 'groupId', 5);
    $this->setPrivateProperty($agent, 'jobId', 9);
    $this->setPrivateProperty($agent, 'args', [\ReadmeOssAgent::UPLOAD_ADDS => '20,30']);

    $this->uploadDao->shouldReceive('isAccessible')->with(10, 5)->once()->andReturn(true);
    $this->uploadDao->shouldReceive('isAccessible')->with(20, 5)->once()->andReturn(false);
    $this->uploadDao->shouldReceive('isAccessible')->with(30, 5)->once()->andReturn(true);

    $upload1 = M::mock(Upload::class);
    $upload1->shouldReceive('getFilename')->andReturn('main.tar.gz');
    $upload2 = M::mock(Upload::class);
    $upload2->shouldReceive('getFilename')->andReturn('skipped.tar.gz');
    $upload3 = M::mock(Upload::class);
    $upload3->shouldReceive('getFilename')->andReturn('extra.tar.gz');
    $this->uploadDao->shouldReceive('getUpload')->with(10)->andReturn($upload1);
    $this->uploadDao->shouldReceive('getUpload')->with(20)->andReturn($upload2);
    $this->uploadDao->shouldReceive('getUpload')->with(30)->andReturn($upload3);
    $this->uploadDao->shouldReceive('getReportInfo')->with(10)->andReturn(['ri_spdx_selection' => '']);

    $onlyAcknowledgements = false;
    $licenseGetter->shouldReceive('setOnlyAcknowledgements')
      ->andReturnUsing(function ($value) use (&$onlyAcknowledgements) {
        $onlyAcknowledgements = (bool) $value;
      });
    $licenseGetter->shouldReceive('getCleared')
      ->with(10, $agent, 5, true, 'license', false)
      ->twice()
      ->andReturnUsing(function () use (&$onlyAcknowledgements) {
        return ['statements' => $onlyAcknowledgements
          ? [['content' => 'MIT', 'text' => 'MIT ack']]
          : [['content' => 'MIT', 'text' => 'MIT text']]];
      });
    $licenseGetter->shouldReceive('getCleared')
      ->with(30, $agent, 5, true, 'license', false)
      ->twice()
      ->andReturnUsing(function () use (&$onlyAcknowledgements) {
        return ['statements' => $onlyAcknowledgements
          ? [['content' => 'ISC', 'text' => 'ISC ack']]
          : [['content' => 'ISC', 'text' => 'ISC text']]];
      });
    $cpGetter->shouldReceive('getCleared')->with(10, $agent, 5, true, 'copyright', false)->once()
      ->andReturn(['statements' => [['content' => 'Copyright 2026 A']]]);
    $cpGetter->shouldReceive('getCleared')->with(30, $agent, 5, true, 'copyright', false)->once()
      ->andReturn(['statements' => [['content' => 'Copyright 2026 B']]]);
    $mainGetter->shouldReceive('getCleared')->with(10, $agent, 5, true, null, false)->once()
      ->andReturn(['statements' => []]);
    $mainGetter->shouldReceive('getCleared')->with(30, $agent, 5, true, null, false)->once()
      ->andReturn(['statements' => []]);
    $licenseGetter->shouldReceive('updateIdentifiedGlobalLicenses')
      ->once()
      ->andReturnUsing(function ($main, $licenses) {
        return [$main, $licenses];
      });
    $reportUtils->shouldReceive('updateOrInsertReportgenEntry')
      ->with(10, 9, $tmpBase . '/report/ReadMe_OSS_main.tar.gz.txt')
      ->once();

    $this->assertTrue($agent->processUploadId(10));

    $reportPath = $tmpBase . '/report/ReadMe_OSS_main.tar.gz.txt';
    $this->assertFileExists($reportPath);
    $content = file_get_contents($reportPath);
    $this->assertStringContainsString('MIT text', $content);
    $this->assertStringContainsString('MIT ack', $content);
    $this->assertStringContainsString('ISC text', $content);
    $this->assertStringContainsString('ISC ack', $content);
    $this->assertStringContainsString('Copyright 2026 A', $content);
    $this->assertStringContainsString('Copyright 2026 B', $content);
    $this->assertFalse($onlyAcknowledgements);
  }
}
