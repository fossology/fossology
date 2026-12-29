<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\BusinessRules\ClearingDecisionProcessor;
use Fossology\Lib\Dao\ClearingDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\DecisionScopes;
use Fossology\Lib\Data\DecisionTypes;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Mockery as M;

require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/Plugin/FO_Plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-plugin.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-menu.php');
require_once(dirname(dirname(dirname(__DIR__))) . '/lib/php/common-parm.php');

/**
 * @class ClearingViewTest
 * @brief Test for the decision scope in ClearingView::updateLastItem()
 * @runTestsInSeparateProcesses
 * @preserveGlobalState disabled
 */
class ClearingViewTest extends \PHPUnit\Framework\TestCase
{
  const USER = 2;
  const GROUP = 3;
  const ITEM = 200;

  /** @var ClearingView */
  private $plugin;
  /** @var M\MockInterface */
  private $clearingDao;
  /** @var M\MockInterface */
  private $processor;
  /** @var ItemTreeBounds */
  private $bounds;

  protected function setUp(): void
  {
    if (!class_exists('ClearingView', false)) {
      $GLOBALS['SysConf'] = [];
      $GLOBALS['container'] = new class {
        public function get($name)
        {
          return M::mock();
        }
      };
      global $MenuList, $Plugins;
      $MenuList = array();
      $Plugins = array();
      require_once(__DIR__ . '/../../ui/ui-clearing-view.php');
    }
    $this->bounds = new ItemTreeBounds(self::ITEM, 'uploadtree', 1, 1, 2);
    $uploadDao = M::mock(UploadDao::class);
    $uploadDao->shouldReceive('getUploadtreeTableName')->andReturn('uploadtree');
    $uploadDao->shouldReceive('getItemTreeBounds')
      ->with(self::ITEM, 'uploadtree')->andReturn($this->bounds);
    $this->clearingDao = M::mock(ClearingDao::class);
    $this->processor = M::mock(ClearingDecisionProcessor::class);

    // Bypass the plugin constructor and set only what updateLastItem() needs.
    $reflection = new \ReflectionClass('ClearingView');
    $this->plugin = $reflection->newInstanceWithoutConstructor();
    foreach (['uploadDao' => $uploadDao, 'clearingDao' => $this->clearingDao,
      'clearingDecisionEventProcessor' => $this->processor] as $name => $value) {
      $property = $reflection->getProperty($name);
      $property->setAccessible(true);
      $property->setValue($this->plugin, $value);
    }
  }

  protected function tearDown(): void
  {
    $this->addToAssertionCount(M::getContainer()->mockery_getExpectationCount());
    M::close();
    $_GET = [];
  }

  /**
   * @param bool $isWip      Is the latest decision a WIP decision?
   * @param array|false $latest Latest decision of the item
   */
  private function setLatestDecision($isWip, $latest)
  {
    $this->clearingDao->shouldReceive('isDecisionCheck')
      ->with(self::ITEM, self::GROUP, DecisionTypes::WIP)->andReturn($isWip);
    $this->clearingDao->shouldReceive('isDecisionCheck')
      ->with(self::ITEM, self::GROUP, '')->andReturn($latest);
  }

  private function expectDecision($scope)
  {
    $this->processor->shouldReceive('makeDecisionFromLastEvents')->once()
      ->with($this->bounds, self::USER, self::GROUP, DecisionTypes::IDENTIFIED, $scope);
  }

  private function update($scope)
  {
    $this->plugin->updateLastItem(self::USER, self::GROUP, self::ITEM,
      self::ITEM, DecisionTypes::IDENTIFIED, $scope);
  }

  public function testGlobalScope()
  {
    $this->setLatestDecision(false, false);
    $this->expectDecision(DecisionScopes::REPO);
    $this->update(DecisionScopes::REPO);
  }

  public function testItemScope()
  {
    $this->expectDecision(DecisionScopes::ITEM);
    $this->update(DecisionScopes::ITEM);
  }

  public function testScopeIsNotReadFromTheRequest()
  {
    $_GET['globalDecision'] = 'on';
    $_GET['clearingTypes'] = DecisionTypes::IRRELEVANT;
    $this->expectDecision(DecisionScopes::ITEM);
    $this->update(DecisionScopes::ITEM);
  }

  public function testItemDecisionCanBecomeGlobal()
  {
    $this->setLatestDecision(false, ['decision_type' => DecisionTypes::IDENTIFIED,
      'scope' => DecisionScopes::ITEM]);
    $this->expectDecision(DecisionScopes::REPO);
    $this->update(DecisionScopes::REPO);
  }

  public function testUnchangedGlobalDecisionIsNotRepeated()
  {
    $this->setLatestDecision(false, ['decision_type' => DecisionTypes::IDENTIFIED,
      'scope' => DecisionScopes::REPO]);
    $this->processor->shouldNotReceive('makeDecisionFromLastEvents');
    $this->update(DecisionScopes::REPO);
  }
}
