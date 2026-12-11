<?php
/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Db\DbManager;
use Fossology\UI\Page\BrowseLicense;
use PHPUnit\Framework\TestCase;
use Symfony\Component\DependencyInjection\ContainerBuilder;
use Symfony\Component\HttpFoundation\RedirectResponse;

class BrowseLicenseTest extends TestCase
{
  /**
   * @runInSeparateProcess
   * @preserveGlobalState disabled
   */
  public function testSingleFileHistogramUsesUploadTreeTableFromBounds(): void
  {
    $source = dirname(__DIR__, 3);
    require_once $source . '/lib/php/common-dir.php';
    require_once $source . '/lib/php/common-parm.php';
    require_once $source . '/lib/php/common-plugin.php';

    $GLOBALS['SysConf'] = [];
    $GLOBALS['Plugins'] = [];
    $_GET = [];
    $_SERVER['REQUEST_URI'] = '/repo/api/v2/uploads/3/summary';

    $itemTreeBounds = new ItemTreeBounds(42, 'uploadtree_a', 3, 1, 2);
    $uploadDao = $this->createMock(UploadDao::class);
    $uploadDao->method('countNonArtifactDescendants')->willReturn(0);
    $uploadDao->expects($this->once())->method('getUploadEntry')
      ->with(42, 'uploadtree_a')->willReturn(['ufile_mode' => 0100644]);

    $container = new ContainerBuilder();
    $container->set('dao.upload', $uploadDao);
    $container->set('dao.agent', $this->createStub(AgentDao::class));
    $container->set('db.manager', $this->createStub(DbManager::class));
    foreach (['session', 'twig.environment', 'logger', 'ui.component.menu',
      'ui.component.micromenu', 'dao.license', 'dao.clearing',
      'businessrules.clearing_decision_filter'] as $service) {
      $container->set($service, new stdClass());
    }
    $GLOBALS['container'] = $container;

    // The API calls getUploadHist directly, without running the page handler.
    $histogram = (new BrowseLicense())->getUploadHist($itemTreeBounds);

    $this->assertInstanceOf(RedirectResponse::class, $histogram);
    $this->assertSame('?mod=view-license', $histogram->getTargetUrl());
  }
}
