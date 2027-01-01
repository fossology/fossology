/*
 SPDX-FileCopyrightText: © 2026 Ritik Ahirwar
 SPDX-License-Identifier: GPL-2.0-only
*/

// Run with node --test src/www/ui_tests/Unit/bulkScan.test.js
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const { test } = require('node:test');
const vm = require('node:vm');

// Skip the unrelated document-ready handler and suppress validation alerts.
const context = { document: {}, $: () => ({ ready() {} }), alert() {} };
const script = join(__dirname, '../../ui/scripts/change-license-common.js');
vm.runInNewContext(readFileSync(script, 'utf8'), context);

for (const separator of [' ', '\t', '\n', '\r\n', '\r', ' \t\n ']) {
  test('accepts two words separated by ' + JSON.stringify(separator), () => {
    assert.equal(context.isUserError([{}], 'MIT' + separator + 'License'), false);
  });
}

test('rejects fewer than two words even with surrounding whitespace', () => {
  for (const text of ['', ' \t\n', 'MIT', '\tMIT\n', 'MIT\fLicense']) {
    assert.equal(context.isUserError([{}], text), true);
  }
});

test('still requires a license action', () => {
  assert.equal(context.isUserError([], 'MIT\nLicense'), true);
});

test('preserves space-based validation for custom delimiters', () => {
  assert.equal(context.isUserError([{}], 'MIT\nLicense', ','), true);
  assert.equal(context.isUserError([{}], 'MIT License', ','), false);
});
