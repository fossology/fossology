<?php
/*
 SPDX-FileCopyrightText: © 2013 Hewlett-Packard Development Company, L.P.
 SPDX-FileCopyrightText: © 2019 Siemens AG
 SPDX-FileCopyrightText: © 2022 Samuel Dushimimana <dushsam100@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

define("TITLE_MAINTAGENT", _("FOSSology Maintenance"));

use Fossology\Lib\Auth\Auth;
use Fossology\Lib\Db\DbManager;

/**
 * \class maintagent
 * \brief Queue the maintenance agent with the requested parameters
 */
class maintagent extends FO_Plugin {

  /** @var dbManager */
  private $dbManager;

   const OPTIONS = [
    "a"=>"Run all non slow maintenance operations.",
    "A"=>"Run all maintenance operations.",
    "F"=>"Validate folder contents.",
    "g"=>"Remove orphaned gold files.",
    "E"=>"Remove orphaned rows from database.",
    "L"=>"Remove orphaned log files from file system.",
    "N"=>"Normalize priority ",
    // "p"=>_("Verify file permissions (report only)."),
    // "P"=>_("Verify and fix file permissions."),
    "R"=>"Remove uploads with no pfiles.",
    "t"=>"Remove expired personal access tokens.",
    "T"=>"Remove orphaned temp tables.",
    "D"=>"Vacuum Analyze the database.",
    // "U"=>_("Process expired uploads (slow)."),
    "Z"=>"Remove orphaned files from the repository (slow).",
    "I"=>"Reindexing of database (This activity may take 5-10 mins. Execute only when system is not in use).",
    "v"=>"verbose (turns on debugging output)",
    "o"=>"Remove older gold files from repository.",
    "l"=>"Remove older log files from repository."
    ];

  public function __construct()
  {
    $this->Name = "maintagent";
    $this->Title = TITLE_MAINTAGENT;
    $this->MenuList = "Admin::Maintenance";
    $this->DBaccess = PLUGIN_DB_ADMIN;

    global $container;
    $this->dbManager = $container->get('db.manager');

    parent::__construct();
  }

  /**
   * \brief Build the command line arguments for the agent
   *
   * Every option is passed as its own argument. If they were grouped, getopt
   * would take everything after "t", "o" or "l" as the value of that option.
   * \param array $request Request with options, logsDate and goldDate
   * \return string Arguments separated by space
   */
  private function getAgentArguments($request)
  {
    global $SysConf;

    /* Find all the maintagent options specified by the user.
     * They look like _REQUEST["a"] = "a", _REQUEST["b"]="b", ...
     */
    $arguments = [];
    foreach ($request['options'] as $key => $value) {
      if ($key == $value) {
        $argument = "-" . $value;
        if ($key === "t") {
          $argument .= $SysConf['SYSCONFIG']['PATMaxPostExpiryRetention'];
        } elseif ($key === "l") {
          $argument .= $request['logsDate'];
        } elseif ($key === "o") {
          $argument .= $request['goldDate'];
        }
        $arguments[] = $argument;
      }
    }
    return implode(" ", $arguments);
  }

  /**
   * \brief Queue the job
   * \returns string Status string
   */
  public function handle($request)
  {
    $options = $this->getAgentArguments($request);

    /* Create the maintenance job */
    $user_pk = Auth::getUserId();
    $groupId = Auth::getGroupId();

    $job_pk = JobAddJob($user_pk, $groupId, "Maintenance");
    if (empty($job_pk) || ($job_pk < 0)) { return _("Failed to insert job record");
    }

    $jq_pk = JobQueueAdd($job_pk, "maintagent", NULL, NULL, NULL, NULL, $options);
    if (empty($jq_pk)) { return _("Failed to insert task 'Maintenance' into job queue");
    }

    /* Tell the scheduler to check the queue. */
    $success  = fo_communicate_with_scheduler("database", $output, $error_msg);
    if (!$success) { return($error_msg . "\n" . $output);
    }

    return _("The maintenance job has been queued");
  }


  /**
   * \brief Get the timestamp of the last successfully completed maintenance job
   * \return string|null The 'jq_endtime' value of the latest successful run, or null if none has completed yet
   */
  public function getLastMaintenanceRunTime()
  {
    $statementName = __METHOD__;
    $row = $this->dbManager->getSingleRow(
      "SELECT jq_endtime FROM jobqueue WHERE jq_type = $1 AND jq_end_bits = $2 ORDER BY jq_endtime DESC LIMIT 1",
      array("maintagent", 1), $statementName);
    return (is_array($row) && !empty($row['jq_endtime'])) ? $row['jq_endtime'] : null;
  }

  /**
   * \brief Display the input form
   * \returns string HTML in string
   */
  function DisplayForm()
  {
    $V = "";
    $lastRunTime = $this->getLastMaintenanceRunTime();
    if ($lastRunTime !== null) {
      $dateLastExecuted = Convert2BrowserTime($lastRunTime);
      $text = _("Last maintenance job was executed on '$dateLastExecuted'");
      $V.= DisplayMessage($text);
    }
    $V .= "<form method='post'>\n"; // no url = this url
    foreach (self::OPTIONS as $option => $description) {
      $V .= "<div class='form-group'><div class='form-check'>";
      $V .= " <input class='form-check-input' type='checkbox' name='$option' value='$option' id='men$option'>
        <label class='form-check-label' for='men$option'>$description</label>";
      if ($option === "o") {
        $V .= "<input type='date' class='form-control' name='goldDate' value='" . gmdate('Y-m-d', strtotime("-1 year")) . "' style='width:auto'>";
      }
      if ($option === "l") {
        $V .= "<input type='date' class='form-control' name='logsDate' value='" . gmdate('Y-m-d', strtotime("-1 year")) . "' style='width:auto'>";
      }
      $V .= "</div></div>\n";
    }

    $text = _("Queue the maintenance agent");
    $V.= "<br /><button type='submit' class='btn btn-primary'>$text</button>\n";

    $V.= "<p>";
    $V.= _("More information about these operations can be found ");
    $text = _("here.");
    $V.= "<a href=https://github.com/fossology/fossology/wiki/Maintenance-Agent> $text </a></p>";

    $V.= "<input type=hidden name=queue value=true>";

    $V.= "</form>\n";
    return $V;
  }


  /**
   * @copydoc FO_Plugin::Output()
   * @see FO_Plugin::Output()
   */
  public function Output()
  {
    $V = "";
    /* If this is a POST, then process the request. */
    $queue = GetParm('queue', PARM_STRING);
    if (!empty($queue))
    {
      $request = ['options' => $_REQUEST , 'logsDate' => GetParm('logsDate', PARM_TEXT), 'goldDate' => GetParm('goldDate', PARM_TEXT)];
      $Msg = $this->handle($request);
      $V .= "<font style='background-color:#111110'>" . $Msg . "</font>";
    }
    $V .= $this->DisplayForm();
    return $V;
  }

  public function getOptions() {
    return $this::OPTIONS;
  }
}

$NewPlugin = new maintagent;
