import { test } from 'node:test'
import assert from 'node:assert/strict'
import { commandToMessage, parseFlags, settingsFromEnv } from './lib.mjs'

const send = commandToMessage('s14clock/ABC123')

test('parseFlags pairs flags with values', () => {
  assert.deepEqual(parseFlags(['--five-hour', '40', '--weekly', '70']), { 'five-hour': '40', weekly: '70' })
})

test('quota with both halves and a duration', () => {
  assert.deepEqual(send(['quota', '--five-hour', '16.67', '--weekly', '50', '--duration', '300']), {
    topic: 's14clock/ABC123/quota',
    payload: '{"five_hour":16.67,"weekly":50,"duration":300}',
  })
})

test('quota with one half leaves the other out', () => {
  assert.equal(send(['quota', '--weekly', '80']).payload, '{"weekly":80}')
  assert.equal(
    send(['quota', '--five-hour', '40', '--resets-at', '1796900400.4']).payload,
    '{"five_hour":40,"five_hour_resets_at":1796900400}',
  )
})

test('quota clamps percent and duration', () => {
  assert.equal(
    send(['quota', '--five-hour', '140', '--weekly', '-3', '--duration', '999999']).payload,
    '{"five_hour":100,"weekly":0,"duration":86400}',
  )
})

test('quota rejects no values and bad numbers', () => {
  assert.throws(() => send(['quota']), /needs/)
  assert.throws(() => send(['quota', '--weekly', 'lots']), /must be a number/)
})

test('show sends text and an optional duration', () => {
  assert.deepEqual(send(['show', 'MEETING IN 10', '--duration', '600']), {
    topic: 's14clock/ABC123/show',
    payload: '{"text":"MEETING IN 10","duration":600}',
  })
  assert.equal(send(['show', 'HELLO']).payload, '{"text":"HELLO"}')
})

test('show cuts text to 48 characters', () => {
  assert.equal(JSON.parse(send(['show', 'x'.repeat(60)]).payload).text.length, 48)
})

test('clear and unknown commands', () => {
  assert.deepEqual(send(['clear']), { topic: 's14clock/ABC123/clear', payload: '' })
  assert.throws(() => send(['dance']), /unknown command/)
  assert.throws(() => send([]), /unknown command/)
})

test('settingsFromEnv uses defaults and needs a topic', () => {
  assert.deepEqual(settingsFromEnv({ S14_TOPIC: 's14clock/X', S14_MQTT_USER: 'u', S14_MQTT_PASS: 'p' }), {
    url: 'mqtt://homeassistant.local:1883',
    options: { username: 'u', password: 'p' },
    base: 's14clock/X',
  })
  assert.throws(() => settingsFromEnv({}), /S14_TOPIC/)
})

test('show passes a known transition and rejects others', () => {
  assert.equal(send(['show', 'HI', '--transition', 'flash']).payload, '{"text":"HI","transition":"flash"}')
  assert.throws(() => send(['show', 'HI', '--transition', 'sparkle']), /must be one of/)
})
