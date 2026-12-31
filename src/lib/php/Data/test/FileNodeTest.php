<?php
/*
 SPDX-FileCopyrightText: © 2026 Kritika Giri <kritikaateteen@gmail.com>

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Data;

use Fossology\Lib\Data\Report\FileNode;
use PHPUnit\Framework\TestCase;

class FileNodeTest extends TestCase
{
  public function testDefaults()
  {
    $node = new FileNode();

    $this->assertFalse($node->isCleared());
    $this->assertSame(array(), $node->getComments());
    $this->assertSame(array(), $node->getAcknowledgements());
    $this->assertSame(array(), $node->getConcludedLicenses());
    $this->assertSame(array(), $node->getScanners());
    $this->assertSame(array(), $node->getCopyrights());
  }

  public function testAddersIgnoreNullAndEmptyStringsAndChainFluently()
  {
    $node = new FileNode();

    $returned = $node
      ->addComment(null)
      ->addComment('')
      ->addComment('Reviewed by legal')
      ->addAcknowledgement(null)
      ->addAcknowledgement('')
      ->addAcknowledgement('Portions Copyright Acme')
      ->addConcludedLicense(null)
      ->addConcludedLicense('')
      ->addConcludedLicense('10-abc')
      ->addScanner(null)
      ->addScanner('')
      ->addScanner('12-def')
      ->addCopyright(null)
      ->addCopyright('')
      ->addCopyright('Copyright 2026 Acme')
      ->setIsCleared(true);

    $this->assertSame($node, $returned);
    $this->assertTrue($node->isCleared());
    $this->assertSame(array('Reviewed by legal'), $node->getComments());
    $this->assertSame(array('Portions Copyright Acme'), $node->getAcknowledgements());
    $this->assertSame(array('10-abc'), $node->getConcludedLicenses());
    $this->assertSame(array('12-def'), $node->getScanners());
    $this->assertSame(array('Copyright 2026 Acme'), $node->getCopyrights());
  }

  public function testSetCommentsAndSetAcknowledgementsReplaceExistingValues()
  {
    $node = (new FileNode())
      ->addComment('Old comment')
      ->addAcknowledgement('Old acknowledgement');

    $node->setComments(array('New comment 1', 'New comment 2'));
    $node->setAcknowledgements(array('New acknowledgement'));

    $this->assertSame(array('New comment 1', 'New comment 2'), $node->getComments());
    $this->assertSame(array('New acknowledgement'), $node->getAcknowledgements());
  }
}
