<?php
/*
 SPDX-FileCopyrightText: © 2026 FOSSology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/
/**
 * @file
 * @brief Tests for UploadObligation model
 */

namespace Fossology\UI\Api\Test\Models;

use Fossology\UI\Api\Models\ApiVersion;
use Fossology\UI\Api\Models\UploadObligation;
use PHPUnit\Framework\TestCase;

/**
 * @class UploadObligationTest
 * @brief Tests for UploadObligation model
 */
class UploadObligationTest extends TestCase
{
  /**
   * @test
   * -# Create an UploadObligation with associated licenses
   * -# Check deduplication, source ordering and license ordering
   */
  public function testGetArrayWithAssociatedLicenses()
  {
    $obligation = new UploadObligation(5, 'Notice', 'Obligation',
      'Keep the notice.', 'green', 'Comment');
    $obligation->addTriggeringLicense(10, 'Zlib', 'Zlib', 'scanned');
    $obligation->addTriggeringLicense(2, 'Apache-2.0', 'Apache-2.0', 'scanned');
    $obligation->addTriggeringLicense(10, 'Zlib', 'Zlib', 'main');
    $obligation->addTriggeringLicense(10, 'Zlib', 'Zlib', 'main');
    $obligation->addTriggeringLicense(2, 'Apache-2.0', 'Apache-2.0', 'concluded');
    $obligation->addTriggeringLicense(0, 'No_license_found', '', 'main');

    $expected = [
      'id' => 5,
      'topic' => 'Notice',
      'type' => 'Obligation',
      'text' => 'Keep the notice.',
      'classification' => 'green',
      'comment' => 'Comment',
      'licenses' => [
        [
          'id' => 2,
          'shortName' => 'Apache-2.0',
          'spdxId' => 'Apache-2.0',
          'sources' => ['concluded', 'scanned']
        ],
        [
          'id' => 10,
          'shortName' => 'Zlib',
          'spdxId' => 'Zlib',
          'sources' => ['main', 'scanned']
        ]
      ]
    ];

    $this->assertEquals($expected, $obligation->getArray());
    $this->assertEquals($expected, $obligation->getArray(ApiVersion::V2));
  }

  /**
   * @test
   * -# Create an UploadObligation without associated licenses
   * -# Check the licenses list is empty
   */
  public function testGetArrayWithoutAssociatedLicenses()
  {
    $obligation = new UploadObligation(7, 'Topic', 'Type', 'Text');
    $actual = $obligation->getArray();
    $this->assertSame([], $actual['licenses']);
  }
}
