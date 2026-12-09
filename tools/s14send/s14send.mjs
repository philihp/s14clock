#!/usr/bin/env node
// s14send - send a message, the quota bar, or "clear" to an S14Clock over MQTT.
// See lib.mjs for the commands. Only the I/O is in this file.

import mqtt from 'mqtt'
import { commandToMessage, settingsFromEnv, usage } from './lib.mjs'

const main = async (argv, env) => {
  const { url, options, base } = settingsFromEnv(env)
  const { topic, payload } = commandToMessage(base)(argv)
  const client = await mqtt.connectAsync(url, { ...options, connectTimeout: 5000 })
  await client.publishAsync(topic, payload, { qos: 1 })
  await client.endAsync()
}

main(process.argv.slice(2), process.env).catch((error) => {
  console.error(error.message)
  console.error(usage())
  process.exit(1)
})
