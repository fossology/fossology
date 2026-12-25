<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Mockery as M;

/**
 * Shared container and Mockery handling for the report getter tests.
 */
trait ReportGetterTestTrait
{
  /** @var int */
  private $assertCountBefore;

  /** @var mixed */
  private $previousContainer;

  /** @var bool */
  private $hadContainer = false;

  /**
   * Replace the global container with a mock that serves the given services.
   * @param array $services Service name => object
   */
  private function installContainer(array $services)
  {
    $this->hadContainer = array_key_exists('container', $GLOBALS);
    $this->previousContainer = $this->hadContainer ? $GLOBALS['container'] : null;

    $container = M::mock('ContainerBuilder');
    foreach ($services as $name => $service) {
      $container->shouldReceive('get')->with($name)->andReturn($service);
    }
    $GLOBALS['container'] = $container;
    $this->assertCountBefore = \Hamcrest\MatcherAssert::getCount();
  }

  /**
   * Put the previous container back and count Hamcrest and Mockery checks.
   */
  private function restoreContainer()
  {
    if ($this->hadContainer) {
      $GLOBALS['container'] = $this->previousContainer;
    } else {
      unset($GLOBALS['container']);
    }
    $this->addToAssertionCount(\Hamcrest\MatcherAssert::getCount() - $this->assertCountBefore);
    if ($mockeryContainer = M::getContainer()) {
      $this->addToAssertionCount($mockeryContainer->mockery_getExpectationCount());
    }
    M::close();
  }
}
