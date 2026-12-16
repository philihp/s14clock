// Host test for s14clock_firmware/bar_math.h
// Build and run from the repo root:
//   cc -std=c99 -Wall -o /tmp/bar_test test/bar_math_test.c && /tmp/bar_test
//
// Layout notation, one character per digit:
//   number digits (first two, last two): the character itself, '.' for blank
//   bar digits:
//     .    empty         #    full (14 segments)
//     1-9, A-D  filled from the left, 1 to 13 steps (A = 10)
//     a-m       filled from the right, 1 to 13 steps
//   box digits: [ and ]
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../s14clock_firmware/map.h"
#include "../s14clock_firmware/bar_math.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int popcount(uint32_t m) { int n = 0; for (; m; m &= m - 1) n++; return n; }

static char sym(uint8_t c) {
	if (c == ' ') return '.';
	if (c == BAR_FULL) return '#';
	if (c == BAR_BOX_LEFT) return '[';
	if (c == BAR_BOX_RIGHT) return ']';
	if (c >= BAR_LEFT(1) && c <= BAR_LEFT(13)) return "123456789ABCD"[c - BAR_LEFT(1)];
	if (c >= BAR_RIGHT(1) && c <= BAR_RIGHT(13)) return (char) ('a' + c - BAR_RIGHT(1));
	return '?';
}

static void layout(int n, float five, float week, const char *expect) {
	uint8_t out[24];
	char got[25];
	barLayout(out, n, five, week);
	for (int i = 0; i < n; i++)
		got[i] = (i < 2 || i >= n - 2) ? (out[i] == ' ' ? '.' : (char) out[i]) : sym(out[i]);
	got[n] = 0;
	CHECK(!strcmp(got, expect), "n=%d 5h=%.4f wk=%.4f\n  want %s\n  got  %s", n, five, week, expect, got);
}

// Like layout(), for a layout that is not the default. Number digits can be
// at any position.
static void custom(int n, const BarLayoutCfg *c, float five, float week, const char *expect) {
	uint8_t out[24];
	char got[25];
	barLayoutDraw(out, n, c, five, week);
	for (int i = 0; i < n; i++) {
		const BarZone a = c->zone[BAR_Z_NUM5], b = c->zone[BAR_Z_NUMW];
		const int num = (i + 1 >= a.first && i + 1 <= a.last) || (i + 1 >= b.first && i + 1 <= b.last);
		got[i] = num ? (out[i] == ' ' ? '.' : (char) out[i]) : sym(out[i]);
	}
	got[n] = 0;
	CHECK(!strcmp(got, expect), "custom n=%d 5h=%.4f wk=%.4f\n  want %s\n  got  %s", n, five, week, expect, got);
}

static void check(const BarLayoutCfg *c, int n, int err, int za, int zb, const char *what) {
	int a = -1, b = -1;
	const int got = barLayoutCheck(c, n, &a, &b);
	CHECK(got == err && (err == BAR_OK || a == za) && (err != BAR_ERR_OVERLAP || b == zb),
	      "%s: want %d (%d, %d), got %d (%d, %d)", what, err, za, zb, got, a, b);
}

static void text(int n, const BarLayoutCfg *c, const char *expect) {
	char got[25];
	barLayoutText(got, n, c);
	CHECK(!strcmp(got, expect), "text: want %s, got %s", expect, got);
}

static void layouts(void) {
	BarLayoutCfg d = barLayoutDefault(24), c;
	CHECK(sizeof(BarLayoutCfg) == 12, "the layout is %d bytes, want 12", (int) sizeof(BarLayoutCfg));
	check(&d, 24, BAR_OK, 0, 0, "default 24");
	c = barLayoutDefault(12); check(&c, 12, BAR_OK, 0, 0, "default 12");
	c = barLayoutDefault(8);  check(&c, 8, BAR_OK, 0, 0, "default 8");
	check(&d, 12, BAR_ERR_RANGE, BAR_Z_BOX, 0, "24-digit layout on 12 digits");
	text(24, &d, "55>>>>>>>>>[]<<<<<<<<<WW");

	// Direction: each bar is lit from the end that its flag gives.
	c = d; c.flags ^= BAR_F_BAR5_RTL | BAR_F_BARW_RTL;
	custom(24, &c, 16.67f, 50.0f, "16.......g#[]####7....50");
	text(24, &c, "55<<<<<<<<<[]>>>>>>>>>WW");

	// Numbers below 10: leading zero, or one digit at the left or the right.
	c = d; c.flags |= BAR_F_NUM5_ZERO | BAR_F_NUMW_ZERO;
	custom(24, &c, 7.8f, 5.0f, "07A........[]........f05");
	custom(24, &c, 42.0f, 100.0f, "42###B.....[]#########FU");
	custom(24, &c, -1.0f, 0.0f, "--.........[].........00");
	c = d; c.flags ^= BAR_F_NUM5_RIGHT | BAR_F_NUMW_RIGHT;
	custom(24, &c, 7.8f, 5.0f, ".7A........[]........f5.");
	c.flags |= BAR_F_NUM5_ZERO;                  // the zero wins over the alignment
	custom(24, &c, 7.8f, 5.0f, "07A........[]........f5.");

	// Zones in another sequence, a hidden zone and digits that no zone uses.
	const BarLayoutCfg m = { BAR_CFG_VERSION, { { 1, 2 }, { 7, 14 }, { 23, 24 }, { 15, 22 }, { 4, 5 } }, BAR_F_BARW_RTL };
	check(&m, 24, BAR_OK, 0, 0, "numbers at the left, box at the right");
	custom(24, &m, 50.0f, 25.0f, "50.25.####..........##[]");
	text(24, &m, "55.WW.>>>>>>>><<<<<<<<[]");
	c = m; c.zone[BAR_Z_BOX] = (BarZone) { 0, 0 }; c.zone[BAR_Z_NUMW] = (BarZone) { 0, 0 };
	check(&c, 24, BAR_OK, 0, 0, "two zones hidden");
	custom(24, &c, 50.0f, 25.0f, "50....####..........##..");
	text(24, &c, "55....>>>>>>>><<<<<<<<..");
	c = d; c.zone[BAR_Z_BAR5] = (BarZone) { 3, 3 };
	check(&c, 24, BAR_OK, 0, 0, "a bar of one digit");
	custom(24, &c, 50.0f, -1.0f, "507........[].........--");

	// Errors.
	c = d; c.version = 2;                         check(&c, 24, BAR_ERR_VERSION, 0, 0, "version");
	c = d; c.flags = 0x40;                        check(&c, 24, BAR_ERR_VERSION, 0, 0, "unknown flag");
	c = d; c.zone[BAR_Z_NUMW] = (BarZone) { 24, 25 }; check(&c, 24, BAR_ERR_RANGE, BAR_Z_NUMW, 0, "after the last digit");
	c = d; c.zone[BAR_Z_BAR5] = (BarZone) { 0, 11 };  check(&c, 24, BAR_ERR_RANGE, BAR_Z_BAR5, 0, "only the last digit is set");
	c = d; c.zone[BAR_Z_BAR5] = (BarZone) { 11, 3 };  check(&c, 24, BAR_ERR_RANGE, BAR_Z_BAR5, 0, "first after last");
	c = d; c.zone[BAR_Z_NUM5] = (BarZone) { 1, 1 };   check(&c, 24, BAR_ERR_WIDTH, BAR_Z_NUM5, 0, "number of 1 digit");
	c = d; c.zone[BAR_Z_BOX] = (BarZone) { 12, 14 };  check(&c, 24, BAR_ERR_WIDTH, BAR_Z_BOX, 0, "box of 3 digits");
	c = d; c.zone[BAR_Z_BARW] = (BarZone) { 13, 22 }; check(&c, 24, BAR_ERR_OVERLAP, BAR_Z_BOX, BAR_Z_BARW, "bar on the box");
	c = d; c.zone[BAR_Z_NUMW] = (BarZone) { 2, 3 };   check(&c, 24, BAR_ERR_OVERLAP, BAR_Z_NUM5, BAR_Z_NUMW, "number on a number");
}

static void segments(const char *name, const uint32_t *f) {
	BarSegments s = barSegmentsFromFont(f);
	uint32_t all[] = { s.a, s.b, s.c, s.d, s.e, s.f, s.g1, s.g2, s.h, s.i, s.j, s.k, s.l, s.m };
	uint32_t seen = 0;
	for (int i = 0; i < 14; i++) {
		CHECK(popcount(all[i]) == 1, "%s: segment %d has %d bits", name, i, popcount(all[i]));
		CHECK(!(seen & all[i]), "%s: segment %d overlaps another", name, i);
		seen |= all[i];
	}
	// Upper and lower, checked with glyphs that the derivation does not use:
	// 'M' lights the two upper diagonals, 'W' the two lower ones, '4' only the upper-left vertical.
	CHECK((f['M'] & s.h) && (f['M'] & s.j) && !(f['M'] & s.k) && !(f['M'] & s.m), "%s: M does not match h j", name);
	CHECK((f['W'] & s.k) && (f['W'] & s.m) && !(f['W'] & s.h) && !(f['W'] & s.j), "%s: W does not match k m", name);
	CHECK((f['4'] & s.f) && !(f['4'] & s.e), "%s: 4 does not match f", name);

	CHECK(popcount(barMaskFor(&s, BAR_FULL)) == 14, "%s: full digit is not 14 segments", name);
	CHECK(barMaskFor(&s, BAR_LEFT(1)) == s.f, "%s: left step 1 is not the upper-left vertical", name);
	CHECK(barMaskFor(&s, BAR_LEFT(2)) == (s.f | s.e), "%s: left step 2 is not f e", name);
	CHECK(barMaskFor(&s, BAR_RIGHT(1)) == s.b, "%s: right step 1 is not the upper-right vertical", name);
	CHECK(barMaskFor(&s, BAR_RIGHT(13)) == (barMaskFor(&s, BAR_FULL) & ~s.e), "%s: right step 13 is not all but e", name);
	CHECK(barMaskFor(&s, BAR_LEFT(13)) == (barMaskFor(&s, BAR_FULL) & ~s.c), "%s: left step 13 is not all but c", name);
	CHECK((barMaskFor(&s, BAR_LEFT(12)) ^ barMaskFor(&s, BAR_LEFT(10))) == (s.a | s.d), "%s: left steps 11-12 are not a d", name);
	CHECK((barMaskFor(&s, BAR_RIGHT(12)) ^ barMaskFor(&s, BAR_RIGHT(10))) == (s.a | s.d), "%s: right steps 11-12 are not a d", name);
	for (int n = 1; n <= 13; n++) {
		uint32_t l = barMaskFor(&s, BAR_LEFT(n)), r = barMaskFor(&s, BAR_RIGHT(n));
		uint32_t next = n < 13 ? barMaskFor(&s, BAR_LEFT(n + 1)) : barMaskFor(&s, BAR_FULL);
		CHECK(popcount(l) == n && popcount(r) == n, "%s: step %d lights %d/%d segments", name, n, popcount(l), popcount(r));
		CHECK((l & next) == l, "%s: left step %d is not inside the next step", name, n);
	}
	CHECK(barMaskFor(&s, 'A') == 0 && barMaskFor(&s, BAR_LEFT(0)) == 0, "%s: a non-bar code gives a mask", name);
}

static void box(void) {
	// PCG32 reference output (pcg32-demo: seed 42, stream 54).
	BarPcg r;
	barPcgSeed(&r, 42u, 54u);
	const uint32_t want[] = { 0xa15c02b7, 0x7b47f409, 0xba1d3330, 0x83d2f293, 0xbfa4784b, 0xcbed606e };
	for (int i = 0; i < 6; i++) {
		uint32_t got = barPcgNext(&r);
		CHECK(got == want[i], "pcg32 output %d: %08x, want %08x", i, got, want[i]);
	}

	// Lit count over the window. R is a window end at a whole hour.
	const double R = 1796900400.0, W = BAR_WINDOW_S, part = W / BAR_BOX_STATES;
	CHECK(barBoxLit(R - 100, 0) == -1 && barBoxLit(0, R) == -1, "unknown time or window end");
	CHECK(barBoxLit(R - W - 60, R) == 20, "before the window: full");
	CHECK(barBoxLit(R - W, R) == 20 && barBoxLit(R - W + part - 1, R) == 20, "first part: full");
	CHECK(barBoxLit(R - W + part + 1, R) == 19, "second part: 19");
	CHECK(barBoxLit(R - W + 10 * part + 1, R) == 10, "eleventh part: 10");
	CHECK(barBoxLit(R - part + 1, R) == 0 && barBoxLit(R - 1, R) == 0, "last part: border only");
	CHECK(barBoxLit(R, R) == 0 && barBoxLit(R + 3600, R) == 0, "after the window: border only");
	int seen[BAR_BOX_STATES] = { 0 };
	for (double t = R - W; t < R; t += 60) seen[barBoxLit(t, R)]++;
	for (int k = 0; k < BAR_BOX_STATES; k++)
		CHECK(seen[k] >= 14 && seen[k] <= 15, "%d lit shows for %d minutes, want about 14.3", k, seen[k]);

	// Sets: right size, each inside the next, same order for the same window.
	CHECK(barBoxSet(R, 20) == BAR_BOX_ALL && barBoxSet(R, 0) == 0 && barBoxSet(R, -1) == 0, "box set ends");
	for (int k = 0; k < BAR_BOX_INNER; k++) {
		const uint32_t a = barBoxSet(R, k), b = barBoxSet(R, k + 1);
		CHECK(popcount(a) == k, "box set %d has %d segments", k, popcount(a));
		CHECK((a & b) == a, "box set %d is not inside set %d", k, k + 1);
		CHECK(a == barBoxSet(R + 20, k), "box set %d changes with a few seconds of jitter", k);
	}
	uint8_t o1[BAR_BOX_INNER], o2[BAR_BOX_INNER];
	barBoxOrder(o1, R);
	barBoxOrder(o2, R + W);
	CHECK(memcmp(o1, o2, sizeof(o1)) != 0, "the next window has the same order");

	// Top to bottom: positions 4*lv .. 4*lv+3 hold exactly level lv, for many windows.
	// Each level is a different order in at least one window (the shuffle works).
	int moved[BAR_BOX_LEVELS] = { 0 };
	uint32_t allSeen = 0;
	for (int w = 0; w < 50; w++) {
		uint8_t o[BAR_BOX_INNER];
		barBoxOrder(o, R + w * W);
		uint32_t seen = 0;
		for (int lv = 0; lv < BAR_BOX_LEVELS; lv++) {
			uint32_t want = 0, got = 0;
			for (int i = 0; i < BAR_BOX_PER_LEVEL; i++) {
				want |= 1UL << BAR_BOX_LEVEL[lv][i];
				got |= 1UL << o[lv * BAR_BOX_PER_LEVEL + i];
				if (o[lv * BAR_BOX_PER_LEVEL + i] != BAR_BOX_LEVEL[lv][i]) moved[lv] = 1;
			}
			CHECK(got == want, "window %d: level %d has the wrong segments", w, lv);
			seen |= got;
		}
		allSeen |= seen;
		CHECK(seen == BAR_BOX_ALL, "window %d: order is not all 20 segments", w);
	}
	for (int lv = 0; lv < BAR_BOX_LEVELS; lv++) CHECK(moved[lv], "level %d is never shuffled", lv);
	CHECK(allSeen == BAR_BOX_ALL, "the levels do not cover all 20 segments");

	// The levels by segment: level 1 = upper verticals, level 5 = lower diagonals.
	BarSegments sv = barSegmentsFromFont(asciiA_v3);
	uint32_t l1, r1, l0, r0;
	barBoxMasks(&sv, 0, &l0, &r0);
	uint32_t lvl1 = 0, lvl5 = 0;
	for (int i = 0; i < 4; i++) { lvl1 |= 1UL << BAR_BOX_LEVEL[0][i]; lvl5 |= 1UL << BAR_BOX_LEVEL[4][i]; }
	barBoxMasks(&sv, lvl1, &l1, &r1);
	CHECK((l1 & ~l0) == (sv.i | sv.b) && (r1 & ~r0) == (sv.f | sv.i), "level 1 is not the upper verticals");
	barBoxMasks(&sv, lvl5, &l1, &r1);
	CHECK((l1 & ~l0) == (sv.k | sv.m) && (r1 & ~r0) == (sv.k | sv.m), "level 5 is not the lower diagonals");
	printf("order for window end %.0f:", R);
	for (int i = 0; i < BAR_BOX_INNER; i++) printf(" %d", o1[i]);
	printf("\n");

	// Masks: the border is always lit; a full box lights all 14 segments of each digit.
	BarSegments s = barSegmentsFromFont(asciiA_v3);
	uint32_t l, rr;
	barBoxMasks(&s, 0, &l, &rr);
	CHECK(l == (s.a | s.d | s.f | s.e) && rr == (s.a | s.d | s.b | s.c), "empty box is not the border");
	barBoxMasks(&s, BAR_BOX_ALL, &l, &rr);
	CHECK(popcount(l) == 14 && popcount(rr) == 14, "full box: %d and %d segments", popcount(l), popcount(rr));
	barBoxMasks(&s, 1UL << 8, &l, &rr);
	CHECK(l == (s.a | s.d | s.f | s.e | s.b) && rr == (s.a | s.d | s.b | s.c), "index 8 is not the left digit's b");
	barBoxMasks(&s, 1UL << 19, &l, &rr);
	CHECK(rr == (s.a | s.d | s.b | s.c | s.e), "index 19 is not the right digit's e");
}

int main(void) {
	//        5h  5-hour bar  box  weekly bar  wk
	layout(24, 16.67f, 50.0f, "16#7.......[]....g####50");   // 21 and 63 of 126 steps
	layout(24, 100.0f, 100.0f, "FU#########[]#########FU");
	layout(24, 99.9f, 99.9f, "99#########[]#########99");   // number rounds down, bar is full
	layout(24, 0.0f, 0.0f, "0..........[]..........0");   // one digit at the border
	layout(24, -1.0f, -1.0f, "--.........[].........--");   // unknown
	layout(24, 150.0f, -5.0f, "FU#########[].........--");   // clamped; negative = unknown
	layout(24, 7.8f, 5.0f, "7.A........[]........f.5");   // 10 and 6 steps
	layout(24, 42.0f, 64.3f, "42###B.....[]...k#####64");   // 53 and 81 steps
	layout(24, 100.0f / 126, 0.0f, "0.1........[]..........0");   // one step = 1/126 (0.794 %)
	layout(24, 100.0f * 30 / 126, 0.0f, "23##2......[]..........0");
	layout(24, 0.0f, 100.0f * 27 / 126, "0..........[].......m#21");

	// 12-digit hardware: 3 bar digits per half (42 steps).
	layout(12, 50.0f, 50.0f, "50#7.[].g#50");

	CHECK(!barIsCode('A') && barIsCode(BAR_FULL) && barIsCode(BAR_RIGHT(13)) && barIsCode(BAR_BOX_LEFT) &&
	      barIsCode(BAR_BOX_RIGHT) && !barIsCode(0xF0) && !barIsCode(0xFF) && !barIsCode(0xE0), "barIsCode");

	layouts();
	box();

	segments("asciiA_v2", asciiA_v2);
	segments("asciiB_v2", asciiB_v2);
	segments("asciiA_v2l", asciiA_v2l);
	segments("asciiB_v2l", asciiB_v2l);
	segments("asciiA_v3", asciiA_v3);
	segments("asciiB_v3", asciiB_v3);
	segments("asciiA_v3_c", asciiA_v3_c);
	segments("asciiB_v3_c", asciiB_v3_c);

	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails ? 1 : 0;
}
