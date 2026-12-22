import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {BrowserDevice} from '../tools/ui_emulator/model/bridge.mjs';

const seed=JSON.parse(await readFile(
  new URL('../docs/ui-emulator/neon-district.seed.json',import.meta.url),'utf8'));
const drain=(bridge,tab)=>{
  const lines=[];
  for(let line;(line=bridge.detectorRead(tab))!==null;)lines.push(line);
  return lines;
};

test('Pages bridge delivers synthetic Defense observations to the native UART path',()=>{
  const bridge=new BrowserDevice(seed);
  assert.equal(bridge.detectorWrite(0,'defense start'),true);
  assert.deepEqual(drain(bridge,0),['[DEFENSE] ARMED TARGETS=0 ONLY=0 ACTIVE=0']);
  assert.match(bridge.detectorObservationLine(0,0),
    /^\[DEFENSE\] ALERT SOURCE=deauth TYPE=deauth_flood /);
  assert.match(bridge.detectorObservationLine(0,1),
    /EVENT SOURCE=csa TYPE=csa_target_seen .* LISTEN_MS=310 RX_DROPS=0$/);
  assert.doesNotMatch(bridge.detectorObservationLine(0,5),/evil_twin_suspect/);
  bridge.detectorWrite(0,'defense status');
  const status=drain(bridge,0).at(-1);
  assert.match(status,/RUNNING=1/);
  assert.match(status,/RX=24/);
  assert.match(status,/DEAUTH=1\/0/);
  assert.match(status,/CSA=0\/1/);
  assert.match(status,/TWIN=0\/0/);
  assert.ok(status.length<512);
  bridge.detectorWrite(0,'defense stop');
  assert.deepEqual(drain(bridge,0),['[DEFENSE] STOPPED OUTCOME=stopped']);
  assert.equal(bridge.detectorObservationLine(0,6),'');
  bridge.detectorWrite(0,'defense start');
  assert.deepEqual(drain(bridge,0),['[DEFENSE] ARMED TARGETS=0 ONLY=0 ACTIVE=0']);
  bridge.detectorWrite(0,'defense status');
  assert.match(drain(bridge,0).at(-1),/RX=0 .*DEAUTH=0\/0/);
});

test('selected baseline gates evil twin and active decoy fixtures',()=>{
  const bridge=new BrowserDevice(seed);
  bridge.detectorWrite(0,'defense start --only 1 --active');
  assert.deepEqual(drain(bridge,0),['[DEFENSE] REJECTED OUTCOME=invalid']);
  bridge.detectorWrite(0,'scan_networks');
  bridge.advance(seed.settings.scan_time_ms);
  drain(bridge,0);
  bridge.detectorWrite(0,'defense start --only 1 1 --active');
  assert.deepEqual(drain(bridge,0),['[DEFENSE] REJECTED OUTCOME=invalid']);
  bridge.detectorWrite(0,'defense start --only 1 --active');
  assert.deepEqual(drain(bridge,0),['[DEFENSE] ARMED TARGETS=1 ONLY=1 ACTIVE=1']);
  const first=[0,1,2].map(i=>bridge.detectorObservationLine(0,i));
  assert.ok(first.every(line=>line.includes('SOURCE=deauth TYPE=deauth_flood')));
  assert.match(bridge.detectorObservationLine(0,3),/SOURCE=pmkid/);
  assert.match(bridge.detectorObservationLine(0,4),
    /^\[DEFENSE\] ACTION TYPE=decoy_pmkid_m1 .* OUTCOME=tx_accepted$/);
  assert.match(bridge.detectorObservationLine(0,5),/evil_twin_suspect/);
  bridge.detectorWrite(0,'defense status');
  const status=drain(bridge,0).at(-1);
  assert.match(status,/TWIN=1\/0/);
  assert.match(status,/TX_ATTEMPTS=1 TX_ACCEPTED=1 TX_FAILED=0/);
  bridge.detectorWrite(0,'defense stop');drain(bridge,0);
  bridge.detectorWrite(0,'defense start --only 2 --active');drain(bridge,0);
  assert.doesNotMatch(bridge.detectorObservationLine(0,4),/ACTION/);
  bridge.detectorWrite(0,'defense status');
  assert.match(drain(bridge,0).at(-1),/TX_ATTEMPTS=0/);
});

test('legacy deauth remains separate and scan is busy during Defense',()=>{
  const bridge=new BrowserDevice(seed);
  bridge.detectorWrite(0,'defense start');drain(bridge,0);
  bridge.detectorWrite(0,'scan_networks');
  assert.match(drain(bridge,0).at(-1),/Radio monitor already active/);
  bridge.detectorWrite(0,'stop');
  assert.equal(bridge.device.detectorStatus('grove').defenseRunning,false);
  bridge.detectorWrite(0,'deauth_detector');
  assert.match(bridge.deauthDetectorLine(0,0),/^\[DEAUTH\]/);
  assert.equal(bridge.device.detectorStatus('grove').running,true);
});
