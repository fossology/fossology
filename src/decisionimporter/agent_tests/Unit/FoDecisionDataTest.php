<?php
/*
 SPDX-FileCopyrightText: © 2026 Ritik Ahirwar

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\DecisionImporter\Test;

use Fossology\DecisionImporter\FoDecisionData;
use Fossology\Lib\Data\DecisionTypes;
use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/../../agent/FoDecisionData.php';

class FoDecisionDataTest extends TestCase
{
  private function readDump(array $dump): FoDecisionData
  {
    $dump += array_fill_keys([
      'pfile', 'uploadtree', 'clearing_decision', 'clearing_event',
      'clearing_decision_event', 'license_ref_bulk', 'license_set_bulk',
      'highlight_bulk', 'copyright', 'copyright_decision', 'copyright_event', 'ecc',
      'ecc_decision', 'ecc_event', 'ipra', 'ipra_decision', 'ipra_event', 'report_info',
      'licenses', 'upload_clearing_license'
    ], []);
    $json = json_encode($dump, JSON_THROW_ON_ERROR);
    return FoDecisionData::createFromFile('data://application/json;base64,' . base64_encode($json));
  }

  public function testShuffledDecisionsKeepTheLatestDecisionLast(): void
  {
    $file = [
      'uploadtree_fk' => 7, 'pfile_fk' => 3, 'scope' => 0,
      'date_added' => '2026-01-01 12:00:00'
    ];
    $dump['clearing_decision'] = [
      $file + ['clearing_decision_pk' => '10', 'decision_type' => DecisionTypes::DO_NOT_USE],
      $file + ['clearing_decision_pk' => '9', 'decision_type' => DecisionTypes::IDENTIFIED]
    ];
    $dump['clearing_decision_event'] = [
      ['clearing_decision_fk' => 9, 'clearing_event_fk' => 21]
    ];

    $report = $this->readDump($dump);
    $decisions = $report->getClearingDecisionList();
    $this->assertSame([9, 10], array_keys($decisions));
    $this->assertSame(DecisionTypes::DO_NOT_USE, end($decisions)['decision_type']);
    $this->assertSame([9 => [21]], $report->getClearingDecisionEventList());
  }

  public function testShuffledEventsKeepRemovalLastWithoutASavedDecision(): void
  {
    $event = [
      'uploadtree_fk' => 7, 'rf_fk' => 3, 'lrb_pk' => null, 'type_fk' => 1,
      'comment' => '', 'reportinfo' => '', 'acknowledgement' => '',
      'date_added' => '2026-01-01 12:00:00'
    ];
    $report = $this->readDump(['clearing_event' => [
      $event + ['clearing_event_pk' => '100', 'removed' => 't'],
      $event + ['clearing_event_pk' => '99', 'removed' => 'f']
    ]]);

    $events = $report->getClearingEventList();
    $this->assertSame([99, 100], array_keys($events));
    $this->assertSame(['f', 't'], array_column($events, 'removed'));
  }
}
