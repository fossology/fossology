<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\BusinessRules\ClearingDecisionProcessor;
use Fossology\Lib\BusinessRules\LicenseMap;
use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\HighlightDao;
use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Data\AgentRef;
use Fossology\Lib\Data\Clearing\AgentClearingEvent;
use Fossology\Lib\Data\Clearing\ClearingEvent;
use Fossology\Lib\Data\Clearing\ClearingEventTypes;
use Fossology\Lib\Data\Clearing\ClearingLicense;
use Fossology\Lib\Data\Clearing\ClearingResult;
use Fossology\Lib\Data\License;
use Fossology\Lib\Data\LicenseMatch;
use Fossology\Lib\Data\LicenseRef;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Test\Reflectory;
use Fossology\Lib\View\UrlBuilder;
use Mockery as M;

require_once __DIR__ . '/../../../lib/php/Plugin/FO_Plugin.php';
require_once __DIR__ . '/../../../lib/php/common-plugin.php';
require_once __DIR__ . '/../../../lib/php/common-parm.php';
require_once __DIR__ . '/../../../lib/php/common-string.php';

/**
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class AjaxClearingViewTest extends \PHPUnit\Framework\TestCase
{
  private $plugin;
  private $licenseDao;
  private $clearingDao;
  private $highlightDao;
  private $urlBuilder;
  private $clearingDecisionProcessor;
  private $itemTreeBounds;

  protected function setUp(): void
  {
    $GLOBALS['SysConf'] = array();
    $GLOBALS['Plugins'] = array();
    $GLOBALS['container'] = new class {
      public function get($name)
      {
        return new \stdClass();
      }
    };
    require_once __DIR__ . '/../../ui/ajax-clearing-view.php';

    $this->plugin = (new \ReflectionClass(AjaxClearingView::class))->newInstanceWithoutConstructor();
    $this->licenseDao = M::mock(LicenseDao::class);
    $this->clearingDao = M::mock(ClearingDao::class);
    $this->highlightDao = M::mock(HighlightDao::class);
    $this->urlBuilder = M::mock(UrlBuilder::class);
    $this->clearingDecisionProcessor = M::mock(ClearingDecisionProcessor::class);
    $this->itemTreeBounds = new ItemTreeBounds(2, 'uploadtree', 2, 1, 2);

    Reflectory::setObjectsProperty($this->plugin, 'licenseDao', $this->licenseDao);
    Reflectory::setObjectsProperty($this->plugin, 'clearingDao', $this->clearingDao);
    Reflectory::setObjectsProperty($this->plugin, 'highlightDao', $this->highlightDao);
    Reflectory::setObjectsProperty($this->plugin, 'urlBuilder', $this->urlBuilder);
    Reflectory::setObjectsProperty($this->plugin, 'clearingDecisionEventProcessor', $this->clearingDecisionProcessor);

    $this->clearingDao->shouldReceive('getMainLicenseIds')->andReturn(array());
    $this->highlightDao->shouldReceive('getHighlightRegion')->andReturn(array('', ''));
    $this->urlBuilder->shouldReceive('getLicenseTextUrl')->andReturnUsing(function (LicenseRef $ref) {
      return '<a rf="' . $ref->getId() . '">' . $ref->getShortName() . '</a>';
    });
  }

  protected function tearDown(): void
  {
    M::close();
  }

  private function mockLicenseDetectorType($licenseId, $detectorType = 1)
  {
    $license = M::mock(License::class);
    $license->shouldReceive('getDetectorType')->andReturn($detectorType);
    $this->licenseDao->shouldReceive('getLicenseById')->with($licenseId, 1)->andReturn($license);
  }

  public function testVariantMappedToConclusionIsShown()
  {
    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $variantRef = new LicenseRef(20, 'MIT-variant-test', 'MIT Variant Test', 'MIT-variant-test');
    $agentRef = new AgentRef(5, 'monk', '1');
    $agentEvent = new AgentClearingEvent($mitRef, $agentRef, 101, 100);
    $clearingResult = new ClearingResult(null, array($agentEvent));

    $this->clearingDecisionProcessor->shouldReceive('getCurrentClearings')
      ->with($this->itemTreeBounds, 1, LicenseMap::CONCLUSION)
      ->once()
      ->andReturn(array(array(10 => $clearingResult), array()));
    $this->licenseDao->shouldReceive('getAgentFileLicenseMatches')
      ->with($this->itemTreeBounds, LicenseMap::TRIVIAL)
      ->once()
      ->andReturn(array(new LicenseMatch(2, $variantRef, $agentRef, 101, 100)));
    $this->mockLicenseDetectorType(10);

    $rows = $this->plugin->getCurrentSelectedLicensesTableData($this->itemTreeBounds, 1, true);

    $this->assertCount(1, $rows);
    $this->assertSame('<a rf="10">MIT</a> (<a rf="20">MIT-variant-test</a>)', $rows[0]['1']);
  }

  public function testDirectAndMultipleVariantsAreDeduplicatedAndSorted()
  {
    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $variantB = new LicenseRef(21, 'MIT-variant-b', 'MIT Variant B', 'MIT-variant-b');
    $variantA = new LicenseRef(22, 'MIT-variant-a', 'MIT Variant A', 'MIT-variant-a');
    $monkRef = new AgentRef(5, 'monk', '1');
    $nomosRef = new AgentRef(6, 'nomos', '1');

    $events = array(
      new AgentClearingEvent($mitRef, $monkRef, 101, 100),
      new AgentClearingEvent($mitRef, $monkRef, 102, 100),
      new AgentClearingEvent($mitRef, $nomosRef, 103, null),
      new AgentClearingEvent($mitRef, $monkRef, 104, 100)
    );
    $clearingResult = new ClearingResult(null, $events);

    $this->clearingDecisionProcessor->shouldReceive('getCurrentClearings')
      ->once()
      ->andReturn(array(array(10 => $clearingResult), array()));
    $this->licenseDao->shouldReceive('getAgentFileLicenseMatches')
      ->with($this->itemTreeBounds, LicenseMap::TRIVIAL)
      ->once()
      ->andReturn(array(
        new LicenseMatch(2, $mitRef, $monkRef, 101, 100),
        new LicenseMatch(2, $variantB, $monkRef, 102, 100),
        new LicenseMatch(2, $variantA, $nomosRef, 103, null),
        new LicenseMatch(2, $variantB, $monkRef, 104, 100)
      ));
    $this->mockLicenseDetectorType(10);

    $rows = $this->plugin->getCurrentSelectedLicensesTableData($this->itemTreeBounds, 1, true);

    $this->assertSame(
      '<a rf="10">MIT</a> (<a rf="22">MIT-variant-a</a>, <a rf="21">MIT-variant-b</a>)',
      $rows[0]['1']
    );
  }

  public function testUnmappedMatchIsUnchanged()
  {
    $mitStyleRef = new LicenseRef(15, 'MIT-style', 'MIT Style', 'MIT-style');
    $nomosRef = new AgentRef(6, 'nomos', '1');
    $clearingResult = new ClearingResult(null, array(new AgentClearingEvent($mitStyleRef, $nomosRef, 201, null)));

    $this->clearingDecisionProcessor->shouldReceive('getCurrentClearings')
      ->once()
      ->andReturn(array(array(15 => $clearingResult), array()));
    $this->licenseDao->shouldReceive('getAgentFileLicenseMatches')
      ->with($this->itemTreeBounds, LicenseMap::TRIVIAL)
      ->once()
      ->andReturn(array(new LicenseMatch(2, $mitStyleRef, $nomosRef, 201, null)));
    $this->mockLicenseDetectorType(15);

    $rows = $this->plugin->getCurrentSelectedLicensesTableData($this->itemTreeBounds, 1, true);

    $this->assertSame('<a rf="15">MIT-style</a>', $rows[0]['1']);
  }

  public function testManualDecisionWithoutAgentEventsSkipsOriginLookup()
  {
    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $clearingLicense = new ClearingLicense($mitRef, false, ClearingEventTypes::USER);
    $clearingEvent = new ClearingEvent(300, 2, 1000, 1, 1, ClearingEventTypes::USER, $clearingLicense);
    $clearingResult = new ClearingResult($clearingEvent, array());

    $this->clearingDecisionProcessor->shouldReceive('getCurrentClearings')
      ->once()
      ->andReturn(array(array(10 => $clearingResult), array()));
    $this->licenseDao->shouldNotReceive('getAgentFileLicenseMatches');
    $this->mockLicenseDetectorType(10);

    $rows = $this->plugin->getCurrentSelectedLicensesTableData($this->itemTreeBounds, 1, true);

    $this->assertSame('<a rf="10">MIT</a>', $rows[0]['1']);
  }

  public function testRemovedRowWithVariantShowsVariant()
  {
    $mitRef = new LicenseRef(10, 'MIT', 'MIT License', 'MIT');
    $variantRef = new LicenseRef(20, 'MIT-variant-test', 'MIT Variant Test', 'MIT-variant-test');
    $agentRef = new AgentRef(5, 'monk', '1');
    $clearingLicense = new ClearingLicense($mitRef, true, ClearingEventTypes::USER);
    $clearingEvent = new ClearingEvent(301, 2, 1000, 1, 1, ClearingEventTypes::USER, $clearingLicense);
    $agentEvent = new AgentClearingEvent($mitRef, $agentRef, 101, 100);
    $clearingResult = new ClearingResult($clearingEvent, array($agentEvent));

    $this->clearingDecisionProcessor->shouldReceive('getCurrentClearings')
      ->once()
      ->andReturn(array(array(), array(10 => $clearingResult)));
    $this->licenseDao->shouldReceive('getAgentFileLicenseMatches')
      ->with($this->itemTreeBounds, LicenseMap::TRIVIAL)
      ->once()
      ->andReturn(array(new LicenseMatch(2, $variantRef, $agentRef, 101, 100)));

    $rows = $this->plugin->getCurrentSelectedLicensesTableData($this->itemTreeBounds, 1, true);

    $this->assertCount(1, $rows);
    $this->assertSame('removed', $rows[0]['DT_RowClass']);
    $this->assertSame('<a rf="10">MIT</a> (<a rf="20">MIT-variant-test</a>)', $rows[0]['1']);
  }
}
