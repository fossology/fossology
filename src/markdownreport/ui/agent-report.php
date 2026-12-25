<?php
/*
 SPDX-FileCopyrightText: © 2026 Ananya Singh <ananya.singh@siemens-healthineers.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\MarkdownReport\UI;

use Fossology\Lib\Plugin\AgentPlugin;

/**
 * @class MarkdownReportAgentPlugin
 * @brief Agent plugin for the Markdown report agent
 */
class MarkdownReportAgentPlugin extends AgentPlugin
{
  public function __construct()
  {
    $this->Name = "agent_markdownreport";
    $this->Title =  _("Markdown Report Generator");
    $this->AgentName = "markdownreport";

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

register_plugin(new MarkdownReportAgentPlugin());
