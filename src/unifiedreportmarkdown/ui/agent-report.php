<?php
/*
 SPDX-FileCopyrightText: © 2026 Ananya Singh <ananya.singh@siemens-healthineers.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\UnifiedReportMarkdown\UI;

use Fossology\Lib\Plugin\AgentPlugin;

/**
 * @class UnifiedReportMarkdownAgentPlugin
 * @brief Agent plugin for the unified report Markdown agent
 */
class UnifiedReportMarkdownAgentPlugin extends AgentPlugin
{
  public function __construct()
  {
    $this->Name = "agent_unifiedreportmarkdown";
    $this->Title =  _("Unified Report Markdown Generator");
    $this->AgentName = "unifiedreportmarkdown";

    parent::__construct();
  }

  /**
   * @copydoc Fossology::Lib::Plugin::AgentPlugin::preInstall()
   * @see Fossology::Lib::Plugin::AgentPlugin::preInstall()
   */
  function preInstall()
  {
    // no AgentCheckBox
  }
}

register_plugin(new UnifiedReportMarkdownAgentPlugin());
