<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\UI\Page;

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Dao\AgentDao;
use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Dao\HighlightDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\AgentRef;
use Fossology\Lib\Data\Highlight;
use Fossology\Lib\Data\Tree\ItemTreeBounds;
use Fossology\Lib\Html\SimpleHtmlElement;
use Fossology\Lib\Plugin\DefaultPlugin;
use Fossology\Lib\Proxy\ScanJobProxy;
use Fossology\Lib\UI\Component\MicroMenu;
use Fossology\Lib\View\HighlightRenderer;
use Symfony\Component\HttpFoundation\RedirectResponse;
use Symfony\Component\HttpFoundation\Request;

/**
 * @class EvidenceView
 * @brief Show the findings of all scanners for a file in one view
 */
class EvidenceView extends DefaultPlugin
{
  const NAME = "view-evidence";

  /** @var UploadDao */
  private $uploadDao;
  /** @var AgentDao */
  private $agentDao;
  /** @var HighlightDao */
  private $highlightDao;
  /** @var CopyrightDao */
  private $copyrightDao;
  /** @var HighlightRenderer */
  private $highlightRenderer;

  /** @var array */
  private $categories;

  function __construct()
  {
    parent::__construct(self::NAME, array(
      self::TITLE => _("All Evidence"),
      self::DEPENDENCIES => array("browse", "view"),
      self::PERMISSION => Auth::PERM_READ
    ));

    $this->uploadDao = $this->getObject('dao.upload');
    $this->agentDao = $this->getObject('dao.agent');
    $this->highlightDao = $this->getObject('dao.highlight');
    $this->copyrightDao = $this->getObject('dao.copyright');
    $this->highlightRenderer = $this->getObject('view.highlight_renderer');

    $this->categories = array(
      'license' => array('label' => _("License"),
        'type' => Highlight::MATCH, 'module' => 'view-license'),
      'copyright' => array('label' => _("Copyright"),
        'type' => Highlight::COPYRIGHT, 'module' => 'copyright-view'),
      'email' => array('label' => _("E-mail"),
        'type' => Highlight::EMAIL, 'module' => 'copyright-view'),
      'url' => array('label' => _("URL"),
        'type' => Highlight::URL, 'module' => 'copyright-view'),
      'author' => array('label' => _("Author"),
        'type' => Highlight::AUTHOR, 'module' => 'copyright-view'),
      'ecc' => array('label' => _("Export restriction"),
        'type' => Highlight::ECC, 'module' => 'ecc-view'),
      'ipra' => array('label' => _("Patent relevant"),
        'type' => Highlight::IPRA, 'module' => 'ipra-view'),
      'keyword' => array('label' => _("Keyword"),
        'type' => Highlight::KEYWORDOTHERS, 'module' => 'keyword-view'),
    );
  }

  /**
   * @copydoc Fossology::Lib::Plugin::DefaultPlugin::RegisterMenus()
   * @see Fossology::Lib::Plugin::DefaultPlugin::RegisterMenus()
   */
  protected function RegisterMenus()
  {
    $tooltipText = _("View the findings of all scanners for this file");
    menu_insert("Browse-Pfile::All Evidence", 0, self::NAME, $tooltipText);

    $itemId = GetParm("item", PARM_INTEGER);
    $uploadId = GetParm("upload", PARM_INTEGER);
    if (!empty($itemId) && !empty($uploadId)) {
      $uri = self::NAME . Traceback_parm_keep(array("show", "format", "upload", "item"));
      $this->microMenu->insert(MicroMenu::TARGET_DEFAULT, _("All Evidence"),
        56, self::NAME, $uri, $tooltipText);
    }
  }

  /**
   * @copydoc Fossology::Lib::Plugin::DefaultPlugin::handle()
   * @see Fossology::Lib::Plugin::DefaultPlugin::handle()
   */
  protected function handle(Request $request)
  {
    $uploadId = intval($request->get('upload'));
    $uploadTreeId = intval($request->get('item'));
    if (empty($uploadId) || empty($uploadTreeId)) {
      return $this->flushContent(_("Missing upload or item"));
    }
    if (!$this->uploadDao->isAccessible($uploadId, Auth::getGroupId())) {
      return $this->flushContent(_("Permission Denied"));
    }

    $uploadTreeTableName = $this->uploadDao->getUploadtreeTableName($uploadId);
    $uploadEntry = $this->uploadDao->getUploadEntry($uploadTreeId, $uploadTreeTableName);
    if (empty($uploadEntry)) {
      return $this->flushContent(_("Item not found"));
    }
    if (Isdir($uploadEntry['ufile_mode']) || Iscontainer($uploadEntry['ufile_mode'])) {
      $parent = $this->uploadDao->getUploadParent($uploadId);
      $item = isset($parent) ? $this->uploadDao->getNextItem($uploadId, $parent) : UploadDao::NOT_FOUND;
      if ($item === UploadDao::NOT_FOUND) {
        return $this->flushContent(_("This upload contains no files"));
      }
      return new RedirectResponse(Traceback_uri() . '?mod=' . self::NAME .
        Traceback_parm_keep(array('show', 'upload')) . '&item=' . $item->getId());
    }

    $itemTreeBounds = $this->uploadDao->getItemTreeBounds($uploadTreeId, $uploadTreeTableName);
    $evidence = $this->collectEvidence($uploadId, $uploadTreeId, $itemTreeBounds);

    $format = $this->microMenu->getFormatParameter($uploadTreeId);
    $blockSize = $this->getBlockSize($format);
    $highlights = array();
    foreach ($evidence as $index => &$entry) {
      $entry['id'] = $index;
      $entry['page'] = intval(floor($entry['start'] / $blockSize));
      $highlights[] = $this->createHighlight($entry);
    }
    unset($entry);

    /** @var \ui_view $view */
    $view = plugin_find("view");
    list($pageMenu, $textView) = $view->getView(null, null, 0, "", $highlights,
      false, true);

    $counts = array();
    foreach ($this->categories as $key => $category) {
      $counts[$key] = 0;
    }
    foreach ($evidence as $entry) {
      $counts[$entry['category']]++;
    }
    $categoryRows = array();
    foreach ($this->categories as $key => $category) {
      $categoryRows[] = array(
        'key' => $key,
        'label' => $category['label'],
        'count' => $counts[$key],
        'cssClass' => $this->highlightRenderer->classMapping[$category['type']]
      );
    }

    $vars = array(
      'micromenu' => Dir2Browse('browse', $uploadTreeId, null, 0, "View", -1,
        '', '', $uploadTreeTableName),
      'uploadId' => $uploadId,
      'itemId' => $uploadTreeId,
      'pageMenu' => $pageMenu,
      'textView' => $textView,
      'currentPage' => intval($request->get('page')),
      'categories' => $categoryRows,
      'evidenceCount' => count($evidence),
      'evidenceJson' => json_encode(array_values($evidence),
        JSON_HEX_TAG | JSON_HEX_AMP | JSON_HEX_APOS | JSON_HEX_QUOT |
        JSON_INVALID_UTF8_SUBSTITUTE),
      'pageUri' => Traceback_uri() . '?mod=' . self::NAME .
        Traceback_parm_keep(array('show', 'format', 'upload', 'item'))
    );
    return $this->render('ui-evidence-view.html.twig', $this->mergeWithDefault($vars));
  }

  /**
   * @param int $uploadId
   * @param int $uploadTreeId
   * @param ItemTreeBounds $itemTreeBounds
   * @return array[]
   */
  private function collectEvidence($uploadId, $uploadTreeId, ItemTreeBounds $itemTreeBounds)
  {
    $scanJobProxy = new ScanJobProxy($this->agentDao, $uploadId);
    $scanJobProxy->createAgentStatus(array_merge(array_keys(AgentRef::AGENT_LIST),
      array('copyright', 'ecc', 'ipra', 'keyword')));
    $latestAgentIds = $scanJobProxy->getLatestSuccessfulAgentIds();

    $evidence = array();
    $licenseAgentIds = array_intersect_key($latestAgentIds, AgentRef::AGENT_LIST);
    $regions = $this->highlightDao->getLicenseMatchRegions($itemTreeBounds,
      array_values($licenseAgentIds));
    foreach ($regions as $region) {
      $evidence[] = array(
        'category' => 'license',
        'start' => $region['start'],
        'end' => $region['end'],
        'text' => $region['rf_shortname'],
        'detail' => $region['agent_name'],
        'link' => $this->getLink('view-license', $uploadId, $uploadTreeId,
          '&highlightId=' . $region['fl_pk'])
      );
    }

    $copyrightAgentIds = array();
    foreach (array('copyright', 'reso') as $agentName) {
      if (array_key_exists($agentName, $latestAgentIds)) {
        $copyrightAgentIds[] = $latestAgentIds[$agentName];
      }
    }
    if (array_key_exists('copyright', $latestAgentIds)) {
      $this->addTableEvidence($evidence, $uploadId, $uploadTreeId, 'copyright',
        $copyrightAgentIds, array('statement' => 'copyright', 'email' => 'email',
          'url' => 'url', 'author' => 'author'));
    }
    foreach (array('ecc', 'ipra', 'keyword') as $agentName) {
      if (array_key_exists($agentName, $latestAgentIds)) {
        $this->addTableEvidence($evidence, $uploadId, $uploadTreeId, $agentName,
          array($latestAgentIds[$agentName]), array($agentName => $agentName));
      }
    }

    usort($evidence, function ($a, $b) {
      if ($a['start'] != $b['start']) {
        return $a['start'] - $b['start'];
      }
      return $b['end'] - $a['end'];
    });
    return $evidence;
  }

  /**
   * @param array $evidence
   * @param int $uploadId
   * @param int $uploadTreeId
   * @param string $tableName
   * @param int[] $agentIds
   * @param array $typeToCategory
   */
  private function addTableEvidence(&$evidence, $uploadId, $uploadTreeId,
    $tableName, $agentIds, $typeToCategory)
  {
    $highlights = $this->copyrightDao->getHighlights($uploadTreeId, $tableName,
      $agentIds, $typeToCategory);
    foreach ($highlights as $highlight) {
      $category = $highlight->getType();
      if (!array_key_exists($category, $this->categories)) {
        continue;
      }
      $evidence[] = array(
        'category' => $category,
        'start' => intval($highlight->getStart()),
        'end' => intval($highlight->getEnd()),
        'text' => $highlight->getInfoText(),
        'detail' => $tableName,
        'link' => $this->getLink($this->categories[$category]['module'],
          $uploadId, $uploadTreeId)
      );
    }
  }

  /**
   * @param array $entry
   * @return Highlight
   */
  private function createHighlight($entry)
  {
    $title = htmlspecialchars($this->categories[$entry['category']]['label'] .
      ': ' . $entry['text'], ENT_QUOTES);
    $marker = new SimpleHtmlElement('span', array(
      'class' => 'evidence-item',
      'data-evidence' => $entry['id']
    ));
    return new Highlight($entry['start'], $entry['end'],
      $this->categories[$entry['category']]['type'], -1, -1, $title, $marker);
  }

  /**
   * @param string $module
   * @param int $uploadId
   * @param int $uploadTreeId
   * @param string $extraParams
   * @return string
   */
  private function getLink($module, $uploadId, $uploadTreeId, $extraParams = '')
  {
    return Traceback_uri() . "?mod=$module&upload=$uploadId&item=$uploadTreeId" .
      $extraParams;
  }

  /**
   * @param string $format
   * @return int
   */
  private function getBlockSize($format)
  {
    $sysConfig = $GLOBALS['SysConf']['SYSCONFIG'];
    if ($format == MicroMenu::FORMAT_HEX) {
      return array_key_exists('BlockSizeHex', $sysConfig) ?
        max(64, $sysConfig['BlockSizeHex']) : 8192;
    }
    return array_key_exists('BlockSizeText', $sysConfig) ?
      max(64, $sysConfig['BlockSizeText']) : 81920;
  }

  /**
   * @copydoc Fossology::Lib::Plugin::DefaultPlugin::mergeWithDefault()
   * @see Fossology::Lib::Plugin::DefaultPlugin::mergeWithDefault()
   */
  protected function mergeWithDefault($vars)
  {
    $allVars = array_merge($this->getDefaultVars(), $vars);
    $allVars['styles'] .= "<link rel='stylesheet' href='css/highlights.css'>\n";
    return $allVars;
  }
}

register_plugin(new EvidenceView());
