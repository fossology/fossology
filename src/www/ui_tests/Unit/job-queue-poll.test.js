/*
 SPDX-FileCopyrightText: © Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const vm = require('node:vm');

const source = fs.readFileSync(
  path.join(__dirname, '../../ui/scripts/job-queue-poll.js'), 'utf8');

function createPoller() {
  const timers = new Map();
  const requests = [];
  let timerId = 0;
  const context = vm.createContext({
    $: {
      map: (items, callback) => Array.from(items, callback).filter(item => item != null),
      ajax: request => requests.push(request)
    },
    setTimeout: callback => {
      const id = ++timerId;
      timers.set(id, callback);
      return id;
    },
    clearTimeout: id => timers.delete(id)
  });
  vm.runInContext(source, context);
  function tick() {
    assert.equal(timers.size, 1);
    const [id, callback] = timers.entries().next().value;
    timers.delete(id);
    callback();
  }
  return { context, requests, timers, tick };
}

for (const status of [0, 502, 503, 504]) {
  test('polls the same job after transient HTTP status ' + status, () => {
    const { context, requests, timers, tick } = createPoller();
    const completed = [];
    context.queueUpdateCheck(42, id => completed.push(id));
    tick();
    requests[0].error({ status });

    assert.equal(completed.length, 0);
    tick();
    assert.deepEqual(requests[1].data.jqIds, [42]);
    requests[1].success({ 42: { end_bits: 1 } });
    assert.deepEqual(completed, [42]);
    assert.equal(timers.size, 0);
  });
}

for (const status of [403, 500]) {
  test('does not retry HTTP status ' + status, () => {
    const { context, requests, timers, tick } = createPoller();
    context.queueUpdateCheck(42, () => assert.fail('Unexpected completion'));
    tick();
    requests[0].error({ status });
    assert.equal(context.jobPollQueue.length, 0);
    assert.equal(timers.size, 0);
  });
}

test('caps the retry delay and still reports a failed job', () => {
  const { context, requests, timers, tick } = createPoller();
  const failed = [];
  context.queueUpdateCheck(42, () => assert.fail('Unexpected completion'),
    id => failed.push(id));

  for (let attempt = 0; attempt < 15; attempt++) {
    tick();
    requests[attempt].error({ status: 503 });
  }
  assert.equal(context.currentTimeout, 10000);
  tick();
  requests[15].success({ 42: { end_bits: 2 } });
  assert.deepEqual(failed, [42]);
  assert.equal(timers.size, 0);
});
