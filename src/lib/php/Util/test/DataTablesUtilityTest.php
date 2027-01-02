<?php
/*
 SPDX-FileCopyrightText: © 2027 Ayush Kumar <ayush.shft.ctrl@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Util;

use Monolog\Handler\TestHandler;
use Monolog\Logger;
use PHPUnit\Framework\TestCase;

class DataTablesUtilityTest extends TestCase
{
  /** @var DataTablesUtility */
  private $dataTablesUtility;

  /** @var TestHandler */
  private $logHandler;

  protected function setUp() : void
  {
    $this->dataTablesUtility = new DataTablesUtility();
    $this->logHandler = new TestHandler();

    $loggerProperty = new \ReflectionProperty(DataTablesUtility::class, 'logger');
    if (PHP_VERSION_ID < 80100) {
      $loggerProperty->setAccessible(true);
    }
    /** @var Logger $logger */
    $logger = $loggerProperty->getValue($this->dataTablesUtility);
    $logger->setHandlers(array($this->logHandler));
  }

  public function testGetSortingParametersReturnsNullWhenISortingColsMissing() : void
  {
    $input = array('bSortable_0' => 'true');
    $columns = array('upload_filename');
    $defaultSearch = array(array(0, 'asc'));

    $this->assertNull($this->dataTablesUtility->getSortingParametersFromArray($input, $columns, $defaultSearch));
    $this->assertSame('', $this->dataTablesUtility->getSortingString($input, $columns, $defaultSearch));
    $this->assertCount(2, $this->logHandler->getRecords());
    $this->assertTrue($this->logHandler->hasWarningThatContains('did not find iSortingCols in inputArray'));
  }

  /**
   * @return array<string, array{0: int|string, 1: string[]}>
   */
  public static function exceedingSortingColsProvider() : array
  {
    return array(
      'more sort cols than columns' => array(3, array('col_a', 'col_b')),
      'one sort col with empty columns' => array(1, array()),
      'numeric string exceeding column count' => array('2', array('col_a')),
    );
  }

  /**
   * @dataProvider exceedingSortingColsProvider
   * @param int|string $sortingCols
   * @param string[] $columns
   */
  public function testGetSortingParametersReturnsNullWhenSortingColsExceedColumnCount($sortingCols, array $columns) : void
  {
    $input = array('iSortingCols' => $sortingCols, 'bSortable_0' => 'true');
    $defaultSearch = array(array(0, 'asc'));

    $this->assertNull($this->dataTablesUtility->getSortingParametersFromArray($input, $columns, $defaultSearch));
    $this->assertSame('', $this->dataTablesUtility->getSortingString($input, $columns, $defaultSearch));
    $this->assertCount(2, $this->logHandler->getRecords());
    $this->assertTrue(
      $this->logHandler->hasWarningThatContains('did have enough columNames for ' . $sortingCols . ' sort columns.')
    );
  }

  /**
   * @return array<string, array{0: array<string, mixed>, 1: string[], 2: string[], 3: string}>
   */
  public static function validSortProvider() : array
  {
    return array(
      'single column asc lowercase' => array(
        array('iSortingCols' => 1, 'iSortCol_0' => 0, 'bSortable_0' => 'true', 'sSortDir_0' => 'asc'),
        array('upload_filename', 'upload_ts'),
        array('upload_filename ASC'),
        'ORDER BY upload_filename ASC',
      ),
      'single column desc lowercase' => array(
        array('iSortingCols' => 1, 'iSortCol_0' => 0, 'bSortable_0' => 'true', 'sSortDir_0' => 'desc'),
        array('upload_filename', 'upload_ts'),
        array('upload_filename DESC'),
        'ORDER BY upload_filename DESC',
      ),
      'single column mixed case Desc' => array(
        array('iSortingCols' => '1', 'iSortCol_0' => '1', 'bSortable_1' => 'true', 'sSortDir_0' => 'dEsC'),
        array('upload_filename', 'upload_ts'),
        array('upload_ts DESC'),
        'ORDER BY upload_ts DESC',
      ),
      'multi column exact column count' => array(
        array(
          'iSortingCols' => 3,
          'iSortCol_0' => 2,
          'sSortDir_0' => 'DESC',
          'iSortCol_1' => 0,
          'sSortDir_1' => 'ASC',
          'iSortCol_2' => 1,
          'sSortDir_2' => 'desc',
          'bSortable_0' => 'true',
          'bSortable_1' => 'true',
          'bSortable_2' => 'true',
        ),
        array('upload_filename', 'upload_clearing.status_fk', 'upload_ts'),
        array('upload_ts DESC', 'upload_filename ASC', 'upload_clearing.status_fk DESC'),
        'ORDER BY upload_ts DESC, upload_filename ASC, upload_clearing.status_fk DESC',
      ),
      'duplicate explicit sort columns' => array(
        array(
          'iSortingCols' => 2,
          'iSortCol_0' => 0,
          'sSortDir_0' => 'asc',
          'iSortCol_1' => 0,
          'sSortDir_1' => 'desc',
          'bSortable_0' => 'true',
        ),
        array('copyright_count', 'content'),
        array('copyright_count ASC', 'copyright_count DESC'),
        'ORDER BY copyright_count ASC, copyright_count DESC',
      ),
    );
  }

  /**
   * @dataProvider validSortProvider
   * @param array<string, mixed> $input
   * @param string[] $columns
   * @param string[] $expectedArray
   * @param string $expectedString
   */
  public function testGetSortingParametersAndStringForValidInput(
    array $input,
    array $columns,
    array $expectedArray,
    string $expectedString
  ) : void
  {
    $this->assertSame($expectedArray, $this->dataTablesUtility->getSortingParametersFromArray($input, $columns));
    $this->assertSame($expectedString, $this->dataTablesUtility->getSortingString($input, $columns));
    $this->assertEmpty($this->logHandler->getRecords());
  }

  public function testZeroSortingColsWithEmptyColumnsReturnsEmptyArrayAndString() : void
  {
    $input = array('iSortingCols' => 0);

    $this->assertSame(array(), $this->dataTablesUtility->getSortingParametersFromArray($input, array()));
    $this->assertSame('', $this->dataTablesUtility->getSortingString($input, array()));
    $this->assertEmpty($this->logHandler->getRecords());
  }

  /**
   * @return array<string, array{0: mixed}>
   */
  public static function nonSortableFlagProvider() : array
  {
    return array(
      'string false' => array('false'),
      'boolean true strict mismatch' => array(true),
      'boolean false' => array(false),
      'integer one' => array(1),
      'integer zero' => array(0),
      'empty string' => array(''),
      'null' => array(null),
      'uppercase TRUE' => array('TRUE'),
    );
  }

  /**
   * @dataProvider nonSortableFlagProvider
   * @param mixed $sortableFlag
   */
  public function testGetSortingParametersSkipsNonSortableColumns($sortableFlag) : void
  {
    $input = array(
      'iSortingCols' => 1,
      'iSortCol_0' => 0,
      'bSortable_0' => $sortableFlag,
      'sSortDir_0' => 'desc',
    );
    $columns = array('upload_filename');

    $this->assertSame(array(), $this->dataTablesUtility->getSortingParametersFromArray($input, $columns));
    $this->assertSame('', $this->dataTablesUtility->getSortingString($input, $columns));
  }

  /**
   * @return array<string, array{0: int|string}>
   */
  public static function zeroOrNegativeSortingColsProvider() : array
  {
    return array(
      'integer zero' => array(0),
      'string zero' => array('0'),
      'negative one' => array(-1),
    );
  }

  /**
   * @dataProvider zeroOrNegativeSortingColsProvider
   * @param int|string $sortingCols
   */
  public function testZeroOrNegativeSortingColsWithAndWithoutDefaultSearch($sortingCols) : void
  {
    $input = array(
      'iSortingCols' => $sortingCols,
      'bSortable_0' => 'true',
      'bSortable_1' => 'true',
    );
    $columns = array('lft', 'ufile_name');

    $this->assertSame(array(), $this->dataTablesUtility->getSortingParametersFromArray($input, $columns));
    $this->assertSame('', $this->dataTablesUtility->getSortingString($input, $columns));

    $defaultSearch = array(array(0, 'asc'), array(1, 'desc'));
    $this->assertSame(
      array('lft ASC', 'ufile_name DESC'),
      $this->dataTablesUtility->getSortingParametersFromArray($input, $columns, $defaultSearch)
    );
    $this->assertSame(
      'ORDER BY lft ASC, ufile_name DESC',
      $this->dataTablesUtility->getSortingString($input, $columns, $defaultSearch)
    );
  }

  public function testDefaultSearchAppendsUnsortedAndSkipsSortedOrNonSortableColumns() : void
  {
    $input = array(
      'iSortingCols' => 2,
      'iSortCol_0' => '1',
      'sSortDir_0' => 'desc',
      'iSortCol_1' => 2,
      'sSortDir_1' => 'asc',
      'bSortable_0' => 'true',
      'bSortable_1' => 'true',
      'bSortable_2' => 'false',
      'bSortable_3' => 'false',
      'bSortable_4' => 'true',
    );
    $columns = array('copyright_count', 'content', 'type', 'notes', 'upload_ts');
    $defaultSearch = array(
      array(1, 'asc'),
      array(2, 'desc'),
      array(3, 'asc'),
      array(0, 'desc'),
      array(4, 'asc; DROP TABLE upload;'),
    );

    $expected = array(
      'content DESC',
      'copyright_count DESC',
      'upload_ts ASC',
    );
    $this->assertSame($expected, $this->dataTablesUtility->getSortingParametersFromArray($input, $columns, $defaultSearch));
    $this->assertSame(
      'ORDER BY content DESC, copyright_count DESC, upload_ts ASC',
      $this->dataTablesUtility->getSortingString($input, $columns, $defaultSearch)
    );
  }

  public function testDefaultSearchHandlesStringColumnIndexMatchingSortedInt() : void
  {
    $input = array(
      'iSortingCols' => 1,
      'iSortCol_0' => 0,
      'sSortDir_0' => 'desc',
      'bSortable_0' => 'true',
      'bSortable_1' => 'true',
    );
    $columns = array('copyright_count', 'content');
    $defaultSearch = array(array('0', 'asc'), array('1', 'invalid'));

    $this->assertSame(
      array('copyright_count DESC', 'content ASC'),
      $this->dataTablesUtility->getSortingParametersFromArray($input, $columns, $defaultSearch)
    );
  }

  /**
   * @return array<string, array{0: mixed}>
   */
  public static function invalidSortDirectionProvider() : array
  {
    return array(
      'sql injection after desc' => array('desc; DROP TABLE users; --'),
      'sql injection after asc' => array('asc, (SELECT 1)'),
      'desc with trailing comment' => array('DESC --'),
      'desc with surrounding spaces' => array(' desc '),
      'desc with newline' => array("desc\n"),
      'arbitrary word' => array('descending'),
      'empty string' => array(''),
      'null' => array(null),
      'integer' => array(123),
      'boolean true' => array(true),
      'boolean false' => array(false),
      'array' => array(array('desc')),
      'object' => array(new \stdClass()),
    );
  }

  /**
   * @dataProvider invalidSortDirectionProvider
   * @param mixed $maliciousDirection
   */
  public function testSanitizeSortDirectionDefaultsInvalidAndInjectionInputsToAsc($maliciousDirection) : void
  {
    $input = array(
      'iSortingCols' => 1,
      'iSortCol_0' => 0,
      'bSortable_0' => 'true',
      'sSortDir_0' => $maliciousDirection,
    );
    $columns = array('upload_filename');

    $this->assertSame(
      array('upload_filename ASC'),
      $this->dataTablesUtility->getSortingParametersFromArray($input, $columns)
    );
    $this->assertSame(
      'ORDER BY upload_filename ASC',
      $this->dataTablesUtility->getSortingString($input, $columns)
    );
  }
}
