// gauges.h - the /gauges page: layout of the quota gauges
//
// This file is included by s14clock_firmware.ino after ha_mqtt.h. It adds:
//   - the layout (BarLayoutCfg, see bar_math.h), kept as one blob in its own
//     Preferences namespace ("S14Gauge"). One key makes a save atomic.
//     Without a saved layout, or with one that barLayoutCheck() does not
//     accept, the default of barLayoutDefault() is used.
//   - a /gauges settings page on the web server, in the style of /mqtt.
//
// Form fields, by zone (n5, b5, hg, bw, nw):
//   <zone>a, <zone>b   first and last digit, counted from 1; empty = not shown
//   b5d, bwd           bar direction: 0 = left to right, 1 = right to left
//   n5l, nwl           number alignment: 0 = left, 1 = right
//   n5z, nwz           number with a leading zero (checkbox)
//   show               save, then show the gauges for GAUGE_SHOW_S
//   defaults           erase the saved layout

#pragma once

#define GAUGE_NAMESPACE  "S14Gauge"
#define GAUGE_KEY        "layout"
#define GAUGE_SHOW_S     10

static Preferences _gauge_prefs;

static const char *const GAUGE_NAME[BAR_ZONES] = {
	"5-hour number", "5-hour bar", "Hourglass", "Weekly bar", "Weekly number",
};
static const char *const GAUGE_FIELD[BAR_ZONES] = { "n5", "b5", "hg", "bw", "nw" };
// Flags of each zone: [0] the select (direction or alignment), [1] the checkbox.
static const uint8_t GAUGE_FLAG[BAR_ZONES][2] = {
	{ BAR_F_NUM5_RIGHT, BAR_F_NUM5_ZERO }, { BAR_F_BAR5_RTL, 0 }, { 0, 0 },
	{ BAR_F_BARW_RTL, 0 }, { BAR_F_NUMW_RIGHT, BAR_F_NUMW_ZERO },
};

//________________________________________________________________________________
// settings

void gaugesLoad() {
	const int n = barDigits();
	BarLayoutCfg c;
	_gauge_prefs.begin(GAUGE_NAMESPACE, true);
	const bool ok = _gauge_prefs.isKey(GAUGE_KEY) &&
		_gauge_prefs.getBytes(GAUGE_KEY, &c, sizeof(c)) == sizeof(c) &&
		barLayoutCheck(&c, n, nullptr, nullptr) == BAR_OK;
	_gauge_prefs.end();
	_bar_cfg = ok ? c : barLayoutDefault(n);
}

static void gaugesSave(const BarLayoutCfg *c) {
	_gauge_prefs.begin(GAUGE_NAMESPACE, false);
	_gauge_prefs.putBytes(GAUGE_KEY, c, sizeof(*c));
	_gauge_prefs.end();
}

static void gaugesErase() {
	_gauge_prefs.begin(GAUGE_NAMESPACE, false);
	_gauge_prefs.remove(GAUGE_KEY);
	_gauge_prefs.end();
}

//________________________________________________________________________________
// web page

// A digit field of the form: 0 for empty or not a number, 255 for a number
// that is too large (barLayoutCheck() then gives a range error).
static uint8_t gaugesDigit(const String &v) {
	const long d = v.toInt();
	return d <= 0 ? 0 : d > 255 ? 255 : (uint8_t) d;
}

static BarLayoutCfg gaugesFromForm() {
	BarLayoutCfg c = { BAR_CFG_VERSION, {}, 0 };
	for (int z = 0; z < BAR_ZONES; z++) {
		const String f = GAUGE_FIELD[z];
		c.zone[z].first = gaugesDigit(server.arg(f + "a"));
		c.zone[z].last = gaugesDigit(server.arg(f + "b"));
		const String sel = f + (barZoneIsBar(z) ? "d" : "l");
		if (server.arg(sel) == "1") c.flags |= GAUGE_FLAG[z][0];
		if (server.hasArg(f + "z")) c.flags |= GAUGE_FLAG[z][1];
	}
	return c;
}

static String gaugesError(const BarLayoutCfg *c, int n) {
	int a = 0, b = 0;
	switch (barLayoutCheck(c, n, &a, &b)) {
		case BAR_OK: return "";
		case BAR_ERR_RANGE:
			return String(GAUGE_NAME[a]) + ": the digits must be 1 to " + n + ", and the first must not be after the last.";
		case BAR_ERR_WIDTH:
			return String(GAUGE_NAME[a]) + " must be 2 digits.";
		case BAR_ERR_OVERLAP:
			return String(GAUGE_NAME[a]) + " and " + GAUGE_NAME[b] + " use the same digit.";
		default:
			return "The layout is not valid.";
	}
}

static String gaugesInput(const char *field, char end, uint8_t value, int n) {
	return String("<td><input type='number' name='") + field + end + "' min='1' max='" + n +
		"' style='width:4em' value='" + (value ? String(value) : String("")) + "'></td>";
}

static String gaugesSelect(const char *field, char end, bool second, const char *opt0, const char *opt1) {
	return String("<select name='") + field + end + "'>"
		"<option value='0'" + (second ? "" : " selected") + ">" + opt0 + "</option>"
		"<option value='1'" + (second ? " selected" : "") + ">" + opt1 + "</option></select>";
}

static String gaugesRow(const BarLayoutCfg *c, int z, int n) {
	const char *f = GAUGE_FIELD[z];
	const bool sel = c->flags & GAUGE_FLAG[z][0];
	String h = String("<tr><td>") + GAUGE_NAME[z] + "</td>" +
		gaugesInput(f, 'a', c->zone[z].first, n) + gaugesInput(f, 'b', c->zone[z].last, n) + "<td>";
	if (barZoneIsBar(z)) h += gaugesSelect(f, 'd', sel, "left to right", "right to left");
	else if (GAUGE_FLAG[z][0]) {
		h += gaugesSelect(f, 'l', sel, "align left", "align right");
		h += String(" <input type='checkbox' name='") + f + "z'" +
			((c->flags & GAUGE_FLAG[z][1]) ? " checked" : "") + "> leading zero";
	}
	else h += "(2 digits)";
	return h + "</td></tr>";
}

// The form with the values of <c>. <error> is empty for the saved layout.
static void gaugesSendForm(const BarLayoutCfg *c, const String &error) {
	const int n = barDigits();
	char picture[25];
	barLayoutText(picture, n, &_bar_cfg);
	String h =
		"<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width'>"
		"<title>S14Clock Gauges</title></head><body style='font-family:sans-serif'>"
		"<h3>Quota gauges</h3>";
	if (error.length()) h += "<p style='color:red'>Not saved: " + error + "</p>";
	h += "<form method='POST' action='/gauges'><table>"
		"<tr><td></td><td>First digit</td><td>Last digit</td><td></td></tr>";
	for (int z = 0; z < BAR_ZONES; z++) h += gaugesRow(c, z, n);
	h += String("</table>"
		"<p>Digits are 1 to ") + n + ", from the left. Empty first and last = not shown. "
		"A number and the hourglass are 2 digits.</p>"
		"<input type='submit' value='Save'> "
		"<input type='submit' name='show' value='Save and show for " + GAUGE_SHOW_S + " s'> "
		"<input type='submit' name='defaults' value='Defaults' formnovalidate></form>"
		"<p>Layout: <code>" + htmlEscape(picture) + "</code></p>"
		"<p><code>5</code> 5-hour number, <code>W</code> weekly number, <code>&gt;</code> <code>&lt;</code> bar and its direction, "
		"<code>[]</code> hourglass, <code>.</code> not used</p>"
		"<p><a href='/'>Back</a></p></body></html>";
	server.send(200, "text/html", h);
}

void handleGaugesForm() {
	gaugesSendForm(&_bar_cfg, "");
}

void handleGaugesSave() {
	if (server.hasArg("defaults")) gaugesErase();
	else {
		const BarLayoutCfg c = gaugesFromForm();
		const String error = gaugesError(&c, barDigits());
		if (error.length()) {
			gaugesSendForm(&c, error);      // nothing is saved
			return;
		}
		gaugesSave(&c);
	}
	gaugesLoad();
	if (server.hasArg("show")) mqttShowBarSample(GAUGE_SHOW_S);
	else mqttRedrawBar();
	server.sendHeader("Location", "/gauges");
	server.send(302, "text/plain", "Saved");
}

//________________________________________________________________________________
// entry point, called from setup()

void gaugesSetup() {
	gaugesLoad();
	server.on("/gauges", HTTP_GET, handleGaugesForm);
	server.on("/gauges", HTTP_POST, handleGaugesSave);
}
