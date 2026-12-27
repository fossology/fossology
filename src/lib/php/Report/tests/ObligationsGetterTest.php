<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Report;

use Fossology\Lib\Dao\LicenseDao;
use Fossology\Lib\Dao\UploadDao;
use Fossology\Lib\Data\License;
use Mockery as M;
use PHPUnit\Framework\TestCase;

require_once __DIR__ . '/ReportGetterTestTrait.php';

class ObligationsGetterTest extends TestCase
{
  use ReportGetterTestTrait;

  /** @var LicenseDao|M\MockInterface */
  private $licenseDao;

  /** @var UploadDao|M\MockInterface */
  private $uploadDao;

  /** @var ObligationsGetter */
  private $obligationsGetter;

  protected function setUp() : void
  {
    $this->licenseDao = M::mock(LicenseDao::class);
    $this->uploadDao = M::mock(UploadDao::class);

    $this->installContainer(array(
      'dao.license' => $this->licenseDao,
      'dao.upload' => $this->uploadDao
    ));

    $this->obligationsGetter = new ObligationsGetter();
  }

  protected function tearDown() : void
  {
    $this->restoreContainer();
  }

  public function testContentOnlyExtractsLicenseIds()
  {
    $statements = array(
      array('licenseId' => 10, 'content' => 'MIT'),
      array('licenseId' => 25, 'content' => 'Apache-2.0')
    );

    $this->assertSame(array(10, 25), $this->obligationsGetter->contentOnly($statements));
    $this->assertSame(array(), $this->obligationsGetter->contentOnly(array()));
  }

  public function testGroupObligationsGroupsByTextAndFiltersExcludedLicenses()
  {
    $uploadId = 5;
    $excluded = array(
      'Advertising' => array('ISC', 'MIT')
    );
    $this->uploadDao
      ->shouldReceive('getReportInfo')
      ->with($uploadId)
      ->once()
      ->andReturn(array('ri_excluded_obligations' => json_encode($excluded)));

    $obligations = array(
      array(
        'ob_topic' => 'Attribution',
        'ob_text' => 'Reproduce copyright notice.',
        'rf_shortname' => 'MIT',
        'rf_spdx_id' => 'MIT'
      ),
      array(
        'ob_topic' => 'Attribution',
        'ob_text' => 'Reproduce copyright notice.',
        'rf_shortname' => 'MIT',
        'rf_spdx_id' => 'MIT'
      ),
      array(
        'ob_topic' => 'Attribution',
        'ob_text' => 'Reproduce copyright notice.',
        'rf_shortname' => 'CustomLic',
        'rf_spdx_id' => ''
      ),
      array(
        'ob_topic' => 'Advertising',
        'ob_text' => 'Do not use author names for endorsement.',
        'rf_shortname' => 'MIT',
        'rf_spdx_id' => 'MIT'
      ),
      array(
        'ob_topic' => 'Advertising',
        'ob_text' => 'Do not use author names for endorsement.',
        'rf_shortname' => 'ISC',
        'rf_spdx_id' => 'ISC'
      )
    );

    list($grouped, $whiteList) = $this->obligationsGetter->groupObligations($obligations, $uploadId);

    $this->assertSame(array(
      'Reproduce copyright notice.' => array(
        'topic' => 'Attribution',
        'text' => 'Reproduce copyright notice.',
        'license' => array('MIT', 'LicenseRef-fossology-CustomLic')
      )
    ), $grouped);
    $this->assertSame(array('ISC'), array_values($whiteList));
  }

  public function testGetObligationsMergesRefAndCandidateAndBuildsWhitelist()
  {
    $uploadId = 12;
    $groupId = 3;
    $licenseStatements = array(
      array('licenseId' => 10),
      array('licenseId' => 20)
    );
    $mainLicenseStatements = array(
      array('licenseId' => 20),
      array('licenseId' => 30),
      array('licenseId' => 40),
      array('licenseId' => 50)
    );

    $idMatcher = M::on(function ($ids) {
      return array_values($ids) === array(10, 20, 30, 40, 50);
    });

    $this->licenseDao
      ->shouldReceive('getLicenseObligations')
      ->with($idMatcher)
      ->once()
      ->andReturn(array(
        array(
          'rf_fk' => 10,
          'ob_topic' => 'Attribution',
          'ob_text' => 'Keep copyright notices.',
          'rf_shortname' => 'MIT',
          'rf_spdx_id' => 'MIT'
        ),
        array(
          'rf_fk' => 30,
          'ob_topic' => 'Advertising',
          'ob_text' => 'No endorsement.',
          'rf_shortname' => 'ISC',
          'rf_spdx_id' => 'ISC'
        )
      ));

    $this->licenseDao
      ->shouldReceive('getLicenseObligations')
      ->with($idMatcher, true)
      ->once()
      ->andReturn(array(
        array(
          'rf_fk' => 20,
          'ob_topic' => 'Attribution',
          'ob_text' => 'Keep copyright notices.',
          'rf_shortname' => 'BSD-3-Clause',
          'rf_spdx_id' => 'BSD-3-Clause'
        )
      ));

    $zeroBsd = new License(40, '0BSD', 'BSD Zero Clause License', 0, 'text', '', 1, '0BSD');
    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(40)
      ->once()
      ->andReturn($zeroBsd);
    $this->licenseDao
      ->shouldReceive('getLicenseById')
      ->with(50)
      ->once()
      ->andReturn(null);

    $this->uploadDao
      ->shouldReceive('getReportInfo')
      ->with($uploadId)
      ->once()
      ->andReturn(array(
        'ri_excluded_obligations' => json_encode(array('Advertising' => array('ISC')))
      ));

    list($obligations, $whiteLists) = $this->obligationsGetter->getObligations(
      $licenseStatements,
      $mainLicenseStatements,
      $uploadId,
      $groupId
    );

    $this->assertSame(array(
      'Keep copyright notices.' => array(
        'topic' => 'Attribution',
        'text' => 'Keep copyright notices.',
        'license' => array('MIT', 'BSD-3-Clause')
      )
    ), $obligations);
    $this->assertSame(array('0BSD', 'ISC'), $whiteLists);
  }

  public function testGroupObligationsWithoutExcludedObligations()
  {
    $uploadId = 6;
    $this->uploadDao
      ->shouldReceive('getReportInfo')
      ->with($uploadId)
      ->once()
      ->andReturn(array('ri_excluded_obligations' => '{}'));

    $obligations = array(
      array(
        'ob_topic' => 'Attribution',
        'ob_text' => 'Keep notices.',
        'rf_shortname' => 'MIT',
        'rf_spdx_id' => 'MIT'
      ),
      array(
        'ob_topic' => 'Notice',
        'ob_text' => 'Keep notices.',
        'rf_shortname' => 'ISC',
        'rf_spdx_id' => 'ISC'
      )
    );

    list($grouped, $whiteList) = $this->obligationsGetter->groupObligations($obligations, $uploadId);

    // Obligations are grouped by text, so the first topic is kept.
    $this->assertSame(array(
      'Keep notices.' => array(
        'topic' => 'Attribution',
        'text' => 'Keep notices.',
        'license' => array('MIT', 'ISC')
      )
    ), $grouped);
    $this->assertSame(array(), $whiteList);
  }
}
