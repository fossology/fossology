<?php
/*
 SPDX-FileCopyrightText: © 2014-2017 Siemens AG
 Author: Daniele Fognini

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\CopyrightDao;
use Fossology\Lib\Data\DecisionTypes;
use Fossology\Lib\Proxy\ScanJobProxy;

class XpClearedGetter extends ClearedGetterCommon
{
  /** @var CopyrightDao */
  private $copyrightDao;

  protected $tableName;
  protected $type;
  protected $getOnlyCleared;
  protected $extrawhere;

  public function __construct($tableName, $type=null, $getOnlyCleared=false, $extraWhere=null)
  {
    global $container;

    $this->copyrightDao = $container->get('dao.copyright');

    $this->getOnlyCleared = $getOnlyCleared;
    $this->type = $type;
    $this->tableName = $tableName;
    $this->extrawhere = $extraWhere;
    parent::__construct();
  }

  protected function getStatements($uploadId, $uploadTreeTableName, $groupId = null)
  {
    $agentName = $this->tableName;
    $baseExtraWhere = $this->extrawhere;
    $this->extrawhere = null;

    $scanJobProxy = new ScanJobProxy($GLOBALS['container']->get('dao.agent'), $uploadId);
    if ($agentName == "copyright") {
      $scanJobProxy->createAgentStatus(array($agentName, 'reso', 'scancode'));
    } else {
      $scanJobProxy->createAgentStatus(array($agentName));
    }
    $selectedScanners = $scanJobProxy->getLatestSuccessfulAgentIds();
    $hasPrimary = array_key_exists($agentName, $selectedScanners);
    $hasScancode = ($agentName == "copyright") && array_key_exists('scancode', $selectedScanners);
    if ($agentName != "copyright" && !$hasPrimary) {
      return array();
    }

    $result = array();
    if ($hasPrimary) {
      $latestXpAgentId = array($selectedScanners[$agentName]);
      if (array_key_exists('reso', $selectedScanners)) {
        $latestXpAgentId[] = $selectedScanners['reso'];
      }
      $ids = implode(',', $latestXpAgentId);
      $extraWhere = $baseExtraWhere;
      if (!empty($extraWhere)) {
        $extraWhere .= ' AND';
      }
      $extraWhere .= ' agent_fk IN ('.$ids.')';
      $result = $this->copyrightDao->getAllEntriesReport($this->tableName, $uploadId, $uploadTreeTableName, $this->type, $this->getOnlyCleared, DecisionTypes::IDENTIFIED, $extraWhere, $groupId);
    }

    if ($hasScancode) {
      $scancodeType = ($this->type === 'statement') ? 'scancode_statement' : $this->type;
      $scancodeExtraWhere = $baseExtraWhere;
      if (!empty($scancodeExtraWhere)) {
        $scancodeExtraWhere .= ' AND';
      }
      $scancodeExtraWhere .= ' agent_fk IN ('.$selectedScanners['scancode'].')';
      $scancodeEntries = $this->copyrightDao->getScannerEntries(
        'scancode_copyright',
        $uploadTreeTableName,
        $uploadId,
        $scancodeType,
        $scancodeExtraWhere
      );
      $result = array_merge($result, $scancodeEntries);
    }

    if ($agentName == "copyright" && !$hasPrimary) {
      $editedEntries = $this->copyrightDao->getEditedEntries(
        'copyright_decision',
        $uploadTreeTableName,
        $uploadId,
        DecisionTypes::IDENTIFIED
      );
      $result = array_merge($result, $editedEntries);
    }

    return $result;
  }
}
