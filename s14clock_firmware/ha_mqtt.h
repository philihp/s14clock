// ha_mqtt.h - MQTT control and Home Assistant discovery for the S14Clock
//
// This file is included by s14clock_firmware.ino after showMessage() and
// saveConfig() are declared. It adds:
//   - MQTT settings, kept in their own Preferences namespace ("S14Mqtt"),
//     so the original _settings blob does not change size
//   - a /mqtt settings page on the web server
//     (the /gauges page for the layout of the quota gauges is in gauges.h)
//   - one Home Assistant device (device-based discovery) with entities:
//       text          Message        show a message (clock tokens work)
//       number        Duration       seconds a message stays (0 = until clear)
//       button        Clear          go back to the normal clock
//       binary_sensor Override       ON while a message overrides the clock
//       number        Brightness     0..3
//       number        5-hour quota used   %, shows the quota gauges
//       number        Weekly quota used   %, shows the quota gauges
//   - JSON topics for scripts:
//       <base>/show   {"text":"MEETING IN 10","duration":600,"transition":"flash"}
//       <base>/quota  {"five_hour":16.67,"weekly":50,"five_hour_resets_at":1796900400,"duration":300}
//     "duration" is optional in both; without it the Duration entity is used.
//
// Topic base: s14clock/<chip id>

#pragma once

#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "transitions.h"

#define MQTT_MSG_MAX       48     // showMessage() buffers are 50 bytes
#define MQTT_RETRY_MS      5000
#define MQTT_DISCOVERY     "homeassistant"

static WiFiClient   _mqtt_net;
static PubSubClient _mqtt(_mqtt_net);
static Preferences  _mqtt_prefs;

static struct {
	char     host[64];
	uint16_t port;
	char     user[32];
	char     pass[64];
	char     name[32];
	uint32_t duration;          // default override seconds, 0 = until clear
} _mq;

static char     _mq_id[16];             // chip id, hex
static char     _mq_base[32];           // s14clock/<id>
static char     _mq_msg[MQTT_MSG_MAX + 1] = "";
static bool     _mq_override = false;
static uint32_t _mq_override_until = 0; // millis(), 0 = no expiry
static uint32_t _mq_last_try = 0;
static float    _mq_q5 = -1;            // 5-hour quota %, -1 = unknown
static float    _mq_qw = -1;            // weekly quota %, -1 = unknown
static double   _mq_q5_reset = 0;       // end of the 5-hour window, Unix s; 0 = unknown
static double   _mq_box_reset = 0;      // window end that the box on the display uses
static int      _mq_box_lit = -2;       // lit box segments last drawn; -2 = none yet
static uint32_t _mq_box_at = 0;         // millis() of the last box check

//________________________________________________________________________________
// settings

void mqttLoadSettings() {
	_mqtt_prefs.begin("S14Mqtt", true);
	strlcpy(_mq.host, _mqtt_prefs.getString("host", "").c_str(), sizeof(_mq.host));
	_mq.port = _mqtt_prefs.getUShort("port", 1883);
	strlcpy(_mq.user, _mqtt_prefs.getString("user", "").c_str(), sizeof(_mq.user));
	strlcpy(_mq.pass, _mqtt_prefs.getString("pass", "").c_str(), sizeof(_mq.pass));
	strlcpy(_mq.name, _mqtt_prefs.getString("name", "S14Clock").c_str(), sizeof(_mq.name));
	_mq.duration = _mqtt_prefs.getULong("duration", 0);
	_mqtt_prefs.end();
}

void mqttSaveSettings() {
	_mqtt_prefs.begin("S14Mqtt", false);
	_mqtt_prefs.putString("host", _mq.host);
	_mqtt_prefs.putUShort("port", _mq.port);
	_mqtt_prefs.putString("user", _mq.user);
	_mqtt_prefs.putString("pass", _mq.pass);
	_mqtt_prefs.putString("name", _mq.name);
	_mqtt_prefs.putULong("duration", _mq.duration);
	_mqtt_prefs.end();
}

//________________________________________________________________________________
// topics

static String mqTopic(const char *leaf) {
	return String(_mq_base) + "/" + leaf;
}

static void mqPublish(const char *leaf, const char *payload, bool retain = true) {
	if (_mqtt.connected()) _mqtt.publish(mqTopic(leaf).c_str(), payload, retain);
}

static void mqPublishState() {
	char buf[12];
	mqPublish("message", _mq_override ? _mq_msg : "");
	mqPublish("override", _mq_override ? "ON" : "OFF");
	snprintf(buf, sizeof(buf), "%lu", (unsigned long) _mq.duration);
	mqPublish("duration", buf);
	snprintf(buf, sizeof(buf), "%d", _settings.brightness & 0x03);
	mqPublish("brightness", buf);
	if (_mq_q5 >= 0) { snprintf(buf, sizeof(buf), "%.2f", _mq_q5); mqPublish("quota/five_hour", buf); }
	if (_mq_qw >= 0) { snprintf(buf, sizeof(buf), "%.2f", _mq_qw); mqPublish("quota/weekly", buf); }
}

//________________________________________________________________________________
// override

static void mqArm(uint32_t seconds) {
	_mq_override = true;
	_mq_override_until = 0;
	if (seconds) {
		_mq_override_until = millis() + seconds * 1000UL;
		if (!_mq_override_until) _mq_override_until = 1;   // 0 means "no expiry"
	}
	mqPublishState();
}

// Leave bar mode without a frame of Aurebesh glyphs.
static void mqBarOff() {
	if (!_bar_active) return;
	clearAll();
	_bar_active = 0;
}

// Show a message for <seconds> (0 = until cleared). transition: 0..6, or
// -1 for the transition in the clock's settings.
void mqttShow(const char *text, uint32_t seconds, int8_t transition = -1) {
	mqBarOff();
	strlcpy(_mq_msg, text, sizeof(_mq_msg));
	showMessageWith(_mq_msg, transition);
	mqArm(seconds);
}

// Draw the box for the time now. Does nothing if the lit count did not change,
// unless force is set.
static void mqBoxUpdate(bool force) {
	const int lit = barBoxLit((double) time(nullptr), _mq_box_reset);
	if (!force && lit == _mq_box_lit) return;
	_mq_box_lit = lit;
	barSetBox(barBoxSet(_mq_box_reset, lit), lit >= 0);
}

static float _mq_bar_q5 = -1, _mq_bar_qw = -1;   // values of the bar on the display

static void mqBarDraw() {
	uint8_t codes[24];
	const int n = barDigits();
	barLayoutDraw(codes, n, &_bar_cfg, _mq_bar_q5, _mq_bar_qw);
	for (int i = 0; i < n; i++) writeAscii(i, codes[i]);
}

// Draw the bar that is on the display again, after a change of the layout.
void mqttRedrawBar() {
	if (_bar_active && (_input & 0x04)) mqBarDraw();
}

// Show the gauges for <seconds> (0 = until cleared) with the given values.
// An unknown value (negative) shows "--" and an empty bar.
static void mqShowBarWith(uint32_t seconds, float q5, float qw, double resetsAt) {
	// A bar that is already up is redrawn in place: desk-agent sends it again
	// each minute while you use Claude, and a clear would blink the display.
	if (!(_bar_active && (_input & 0x04))) {
		_excess = _excess_shift = _excess_release = 0;
		clearAll();
	}
	_mq_bar_q5 = q5;
	_mq_bar_qw = qw;
	_mq_box_reset = resetsAt;
	mqBoxUpdate(true);
	_bar_active = 1;
	mqBarDraw();
	_input = 0x04;                    // same "fixed message" mode as showMessage()
	_mq_msg[0] = 0;
	mqArm(seconds);
}

// Show the quota bar for <seconds> (0 = until cleared), with the last known
// 5-hour and weekly values.
void mqttShowBar(uint32_t seconds) {
	mqShowBarWith(seconds, _mq_q5, _mq_qw, _mq_q5_reset);
}

// Show the gauges for <seconds>, so that you can see the layout. If no quota
// value is known, sample values and a full box are shown.
void mqttShowBarSample(uint32_t seconds) {
	if (barKnown(_mq_q5) || barKnown(_mq_qw)) mqttShowBar(seconds);
	else mqShowBarWith(seconds, 42, 67, (double) time(nullptr) + BAR_WINDOW_S);
}

// Go back to the content that was shown before the override.
void mqttClear() {
	if (!(_input & 0x04)) {           // a button press already cleared it
		_bar_active = 0;
		_mq_override = false;
		mqPublishState();
		return;
	}
	mqBarOff();
	if (_mode >= 0) _mode = (_mode + 7) % 8;   // case 2 in loop() steps forward one slot
	_input = 2;
	_mq_override = false;
	_mq_override_until = 0;
	mqPublishState();
}

//________________________________________________________________________________
// discovery

static void mqPublishDiscovery() {
	DynamicJsonDocument doc(4096);
	String avail = mqTopic("status");

	JsonObject dev = doc.createNestedObject("dev");
	dev["ids"] = String("s14clock_") + _mq_id;
	dev["name"] = _mq.name;
	dev["mf"] = "simpleavr";
	dev["mdl"] = "S14Clock";
	dev["sw"] = _version;
	dev["cu"] = String("http://") + WiFi.localIP().toString() + "/";

	JsonObject o = doc.createNestedObject("o");
	o["name"] = "s14clock-mqtt";

	doc["avty_t"] = avail;

	JsonObject cmps = doc.createNestedObject("cmps");
	String uid = String("s14clock_") + _mq_id + "_";

	JsonObject m = cmps.createNestedObject("message");
	m["p"] = "text";
	m["name"] = "Message";
	m["uniq_id"] = uid + "message";
	m["cmd_t"] = mqTopic("message/set");
	m["stat_t"] = mqTopic("message");
	m["max"] = MQTT_MSG_MAX;
	m["ic"] = "mdi:message-text";

	JsonObject d = cmps.createNestedObject("duration");
	d["p"] = "number";
	d["name"] = "Duration";
	d["uniq_id"] = uid + "duration";
	d["cmd_t"] = mqTopic("duration/set");
	d["stat_t"] = mqTopic("duration");
	d["min"] = 0;
	d["max"] = 86400;
	d["step"] = 1;
	d["mode"] = "box";
	d["unit_of_meas"] = "s";
	d["ent_cat"] = "config";
	d["ic"] = "mdi:timer-outline";

	JsonObject c = cmps.createNestedObject("clear");
	c["p"] = "button";
	c["name"] = "Clear";
	c["uniq_id"] = uid + "clear";
	c["cmd_t"] = mqTopic("clear");
	c["ic"] = "mdi:clock-outline";

	JsonObject v = cmps.createNestedObject("override");
	v["p"] = "binary_sensor";
	v["name"] = "Override";
	v["uniq_id"] = uid + "override";
	v["stat_t"] = mqTopic("override");
	v["ic"] = "mdi:message-alert";

	JsonObject b = cmps.createNestedObject("brightness");
	b["p"] = "number";
	b["name"] = "Brightness";
	b["uniq_id"] = uid + "brightness";
	b["cmd_t"] = mqTopic("brightness/set");
	b["stat_t"] = mqTopic("brightness");
	b["min"] = 0;
	b["max"] = 3;
	b["step"] = 1;
	b["mode"] = "slider";
	b["ent_cat"] = "config";
	b["ic"] = "mdi:brightness-6";

	JsonObject q5 = cmps.createNestedObject("quota_five_hour");
	q5["p"] = "number";
	q5["name"] = "5-hour quota used";
	q5["uniq_id"] = uid + "quota_five_hour";
	q5["cmd_t"] = mqTopic("quota/five_hour/set");
	q5["stat_t"] = mqTopic("quota/five_hour");
	q5["min"] = 0;
	q5["max"] = 100;
	q5["step"] = 0.01;
	q5["mode"] = "box";
	q5["unit_of_meas"] = "%";
	q5["ic"] = "mdi:gauge";

	JsonObject qw = cmps.createNestedObject("quota_weekly");
	qw["p"] = "number";
	qw["name"] = "Weekly quota used";
	qw["uniq_id"] = uid + "quota_weekly";
	qw["cmd_t"] = mqTopic("quota/weekly/set");
	qw["stat_t"] = mqTopic("quota/weekly");
	qw["min"] = 0;
	qw["max"] = 100;
	qw["step"] = 0.01;
	qw["mode"] = "box";
	qw["unit_of_meas"] = "%";
	qw["ic"] = "mdi:gauge";

	String payload;
	serializeJson(doc, payload);
	String topic = String(MQTT_DISCOVERY "/device/s14clock_") + _mq_id + "/config";
	_mqtt.publish(topic.c_str(), payload.c_str(), true);
}

//________________________________________________________________________________
// incoming

static uint32_t mqParseSeconds(const char *s, uint32_t fallback) {
	if (!s || !*s) return fallback;
	char *end;
	long n = strtol(s, &end, 10);
	if (end == s || n < 0) return fallback;
	return (uint32_t) min(n, 86400L);
}

static void mqCallback(char *topic, byte *payload, unsigned int len) {
	char msg[256];
	unsigned int n = min(len, (unsigned int) sizeof(msg) - 1);
	memcpy(msg, payload, n);
	msg[n] = 0;
	String t(topic);

	if (t == MQTT_DISCOVERY "/status") {
		if (!strcmp(msg, "online")) { mqPublishDiscovery(); mqPublishState(); }
		return;
	}
	if (!t.startsWith(_mq_base)) return;
	String leaf = t.substring(strlen(_mq_base) + 1);

	if (leaf == "message/set") {
		if (*msg) mqttShow(msg, _mq.duration);
		else mqttClear();
	}
	else if (leaf == "clear") {
		mqttClear();
	}
	else if (leaf == "duration/set") {
		_mq.duration = mqParseSeconds(msg, _mq.duration);
		mqttSaveSettings();
		mqPublishState();
	}
	else if (leaf == "brightness/set") {
		int v = constrain(atoi(msg), 0, 3);
		_settings.brightness = (_settings.brightness & ~0x03) | v;
		saveConfig();                  // also sets _brightness
		mqPublishState();
	}
	else if (leaf == "quota/five_hour/set") {
		_mq_q5 = constrain((float) atof(msg), 0.0f, 100.0f);
		mqttShowBar(_mq.duration);
	}
	else if (leaf == "quota/weekly/set") {
		_mq_qw = constrain((float) atof(msg), 0.0f, 100.0f);
		mqttShowBar(_mq.duration);
	}
	else if (leaf == "quota") {
		// {"five_hour":16.67,"weekly":50,"five_hour_resets_at":1796900400,"duration":300}
		// every key is optional; five_hour_resets_at is in Unix seconds
		StaticJsonDocument<256> j;
		if (deserializeJson(j, msg)) return;
		if (j.containsKey("five_hour")) _mq_q5 = constrain(j["five_hour"].as<float>(), 0.0f, 100.0f);
		if (j.containsKey("weekly")) _mq_qw = constrain(j["weekly"].as<float>(), 0.0f, 100.0f);
		if (j.containsKey("five_hour_resets_at")) _mq_q5_reset = j["five_hour_resets_at"].as<double>();
		uint32_t secs = j.containsKey("duration") ? (uint32_t) constrain(j["duration"].as<long>(), 0L, 86400L) : _mq.duration;
		mqttShowBar(secs);
	}
	else if (leaf == "show") {
		// {"text":"MEETING IN 10","duration":600}  duration is optional
		StaticJsonDocument<384> j;
		if (deserializeJson(j, msg)) return;
		const char *text = j["text"] | "";
		uint32_t secs = j.containsKey("duration") ? (uint32_t) constrain(j["duration"].as<long>(), 0L, 86400L) : _mq.duration;
		// "transition": a name ("flash") or a number 0..6; absent or unknown = the clock's setting
		int8_t transition = -1;
		if (j["transition"].is<const char*>()) transition = (int8_t) transitionFromName(j["transition"].as<const char*>());
		else if (j["transition"].is<int>()) transition = (int8_t) constrain(j["transition"].as<int>(), -1, TRANSITION_COUNT - 1);
		if (*text) mqttShow(text, secs, transition);
		else mqttClear();
	}
}

//________________________________________________________________________________
// connection

static void mqConnect() {
	String cid = String("s14clock-") + _mq_id;
	String will = mqTopic("status");
	bool ok = *_mq.user
		? _mqtt.connect(cid.c_str(), _mq.user, _mq.pass, will.c_str(), 1, true, "offline")
		: _mqtt.connect(cid.c_str(), will.c_str(), 1, true, "offline");
	if (!ok) return;
	_mqtt.publish(will.c_str(), "online", true);
	_mqtt.subscribe(mqTopic("message/set").c_str());
	_mqtt.subscribe(mqTopic("clear").c_str());
	_mqtt.subscribe(mqTopic("duration/set").c_str());
	_mqtt.subscribe(mqTopic("brightness/set").c_str());
	_mqtt.subscribe(mqTopic("show").c_str());
	_mqtt.subscribe(mqTopic("quota").c_str());
	_mqtt.subscribe(mqTopic("quota/five_hour/set").c_str());
	_mqtt.subscribe(mqTopic("quota/weekly/set").c_str());
	_mqtt.subscribe(MQTT_DISCOVERY "/status");
	mqPublishDiscovery();
	mqPublishState();
}

//________________________________________________________________________________
// web page

static String htmlEscape(const char *s) {
	String o;
	for (; *s; s++) {
		switch (*s) {
			case '&': o += "&amp;"; break;
			case '<': o += "&lt;"; break;
			case '>': o += "&gt;"; break;
			case '\'': o += "&#39;"; break;
			case '"': o += "&quot;"; break;
			default: o += *s;
		}
	}
	return o;
}

void handleMqttForm() {
	String h =
		"<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width'>"
		"<title>S14Clock MQTT</title></head><body style='font-family:sans-serif'>"
		"<h3>MQTT / Home Assistant</h3>"
		"<form method='POST' action='/mqtt'><table>"
		"<tr><td>Broker host</td><td><input name='host' size='30' value='" + htmlEscape(_mq.host) + "'> (empty = MQTT off)</td></tr>"
		"<tr><td>Port</td><td><input name='port' size='6' value='" + String(_mq.port) + "'></td></tr>"
		"<tr><td>User</td><td><input name='user' size='20' value='" + htmlEscape(_mq.user) + "'></td></tr>"
		"<tr><td>Password</td><td><input name='pass' type='password' size='20' placeholder='" +
			String(*_mq.pass ? "(unchanged)" : "") + "'></td></tr>"
		"<tr><td>Device name</td><td><input name='name' size='20' value='" + htmlEscape(_mq.name) + "'></td></tr>"
		"<tr><td>Default duration (s)</td><td><input name='duration' size='6' value='" + String(_mq.duration) + "'> (0 = until clear)</td></tr>"
		"</table><input type='submit' value='Save'></form>"
		"<p>Status: " + String(!*_mq.host ? "off" : _mqtt.connected() ? "connected" : "not connected") + "</p>"
		"<p>Topic base: <code>" + String(_mq_base) + "</code></p>"
		"<p><a href='/'>Back</a></p></body></html>";
	server.send(200, "text/html", h);
}

void handleMqttSave() {
	strlcpy(_mq.host, server.arg("host").c_str(), sizeof(_mq.host));
	_mq.port = server.arg("port").length() ? (uint16_t) server.arg("port").toInt() : 1883;
	strlcpy(_mq.user, server.arg("user").c_str(), sizeof(_mq.user));
	if (server.arg("pass").length()) strlcpy(_mq.pass, server.arg("pass").c_str(), sizeof(_mq.pass));
	if (server.arg("name").length()) strlcpy(_mq.name, server.arg("name").c_str(), sizeof(_mq.name));
	_mq.duration = mqParseSeconds(server.arg("duration").c_str(), _mq.duration);
	mqttSaveSettings();
	if (_mqtt.connected()) _mqtt.disconnect();
	_mqtt.setServer(_mq.host, _mq.port);
	_mq_last_try = 0;
	server.sendHeader("Location", "/mqtt");
	server.send(302, "text/plain", "Saved");
}

//________________________________________________________________________________
// entry points, called from setup() and loop()

void mqttSetup() {
	snprintf(_mq_id, sizeof(_mq_id), "%06lX", (unsigned long) (_chip_id & 0xFFFFFF));
	snprintf(_mq_base, sizeof(_mq_base), "s14clock/%s", _mq_id);
	mqttLoadSettings();
	_mqtt.setBufferSize(3072);	// discovery payload is about 2 KB
	_mqtt.setSocketTimeout(2);
	_mqtt.setKeepAlive(30);
	_mqtt.setCallback(mqCallback);
	_mqtt.setServer(_mq.host, _mq.port);
	server.on("/mqtt", HTTP_GET, handleMqttForm);
	server.on("/mqtt", HTTP_POST, handleMqttSave);
}

void mqttLoop() {
	// The override ended without MQTT: a button press or a web message.
	if (_mq_override && !(_input & 0x04)) {
		_bar_active = 0;
		_mq_override = false;
		_mq_override_until = 0;
		mqPublishState();
	}
	// The box shows the time left, so check it while the gauges show.
	if (_bar_active && millis() - _mq_box_at >= 1000) {
		_mq_box_at = millis();
		mqBoxUpdate(false);
	}
	// Timed override expired.
	if (_mq_override && _mq_override_until && (int32_t) (millis() - _mq_override_until) >= 0) {
		mqttClear();
	}

	if (!*_mq.host || WiFi.status() != WL_CONNECTED) return;
	if (!_mqtt.connected()) {
		if (_mq_last_try && millis() - _mq_last_try < MQTT_RETRY_MS) return;
		_mq_last_try = millis();
		_mqtt_net.setTimeout(2);
		mqConnect();
		return;
	}
	_mqtt.loop();
}
