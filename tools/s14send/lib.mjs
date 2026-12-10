// Pure functions for s14send: argument parsing and MQTT messages.
// No I/O here, so node:test can cover all of it.

import {
  pipe, splitEvery, fromPairs, map, over, lensIndex, replace, mergeRight,
  pick, reject, isNil, clamp, when, has, propOr, cond, propEq, T, always,
} from 'ramda'

// ["--five-hour", "40", "--weekly", "70"] -> { 'five-hour': '40', weekly: '70' }
export const parseFlags = pipe(
  splitEvery(2),
  map(over(lensIndex(0), replace(/^--/, ''))),
  fromPairs,
)

const toNumber = (v) => (v === undefined ? undefined : Number(v))

const percent = when((v) => v !== undefined, clamp(0, 100))

const seconds = when((v) => v !== undefined, pipe(Math.round, clamp(0, 86400)))

const unixSeconds = when((v) => v !== undefined, Math.round)

const fail = (message) => { throw new Error(message) }

const assertFinite = (name) => (v) =>
  v === undefined || Number.isFinite(v) ? v : fail(`--${name} must be a number`)

const numberFlag = (name, bound) => pipe(propOr(undefined, name), toNumber, assertFinite(name), bound)

// Topic and payload for a "quota" command.
export const quotaMessage = (base) => (flags) => {
  const body = reject(isNil, {
    five_hour: numberFlag('five-hour', percent)(flags),
    weekly: numberFlag('weekly', percent)(flags),
    five_hour_resets_at: numberFlag('resets-at', unixSeconds)(flags),
    duration: numberFlag('duration', seconds)(flags),
  })
  return has('five_hour', body) || has('weekly', body)
    ? { topic: `${base}/quota`, payload: JSON.stringify(body) }
    : fail('quota needs --five-hour and/or --weekly')
}

export const TRANSITIONS = ['none', 'shutter', 'shift', 'drip', 'flip', 'flash', 'spin']

const transitionFlag = (flags) => {
  const name = flags.transition
  return name === undefined || TRANSITIONS.includes(name)
    ? name
    : fail(`--transition must be one of ${TRANSITIONS.join(', ')}`)
}

// Topic and payload for a "show" command.
export const showMessage = (base) => (text, flags) =>
  text
    ? {
        topic: `${base}/show`,
        payload: JSON.stringify(reject(isNil, {
          text: text.slice(0, 48),
          duration: numberFlag('duration', seconds)(flags),
          transition: transitionFlag(flags),
        })),
      }
    : fail('show needs a message')

export const clearMessage = (base) => () => ({ topic: `${base}/clear`, payload: '' })

// argv (after the script name) -> { topic, payload }
export const commandToMessage = (base) => ([command, ...rest]) =>
  cond([
    [propEq('quota', 'command'), () => quotaMessage(base)(parseFlags(rest))],
    [propEq('show', 'command'), () => showMessage(base)(rest[0], parseFlags(rest.slice(1)))],
    [propEq('clear', 'command'), () => clearMessage(base)()],
    [T, () => fail(`unknown command: ${command ?? '(none)'}`)],
  ])({ command })

// Environment -> connection settings.
export const settingsFromEnv = pipe(
  pick(['S14_MQTT_URL', 'S14_MQTT_USER', 'S14_MQTT_PASS', 'S14_TOPIC']),
  mergeRight({ S14_MQTT_URL: 'mqtt://homeassistant.local:1883' }),
  (env) => ({
    url: env.S14_MQTT_URL,
    options: reject(isNil, { username: env.S14_MQTT_USER, password: env.S14_MQTT_PASS }),
    base: env.S14_TOPIC ?? fail('set S14_TOPIC, e.g. s14clock/A1B2C3 (shown on the clock\'s /mqtt page)'),
  }),
)

export const usage = always(`usage:
  s14send quota [--five-hour PCT] [--weekly PCT] [--resets-at UNIX_SECONDS] [--duration SECONDS]
                 --resets-at is the end of the 5-hour window, for the box in the middle,
                 for example --resets-at $(( $(date +%s) + 3600 ))
  s14send show "MESSAGE" [--duration SECONDS] [--transition none|shutter|shift|drip|flip|flash|spin]
  s14send clear

environment:
  S14_TOPIC       topic base, e.g. s14clock/A1B2C3   (required)
  S14_MQTT_URL    default mqtt://homeassistant.local:1883
  S14_MQTT_USER   S14_MQTT_PASS`)
