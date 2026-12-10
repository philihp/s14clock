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
	CHECK(barMaskFor(&s, BAR_RIGHT(13)) == (barMaskFor(&s, BAR_FULL) & ~s.d), "%s: right step 13 is not all but d", name);
	for (int n = 1; n <= 13; n++) {
		uint32_t l = barMaskFor(&s, BAR_LEFT(n)), r = barMaskFor(&s, BAR_RIGHT(n));
		uint32_t next = n < 13 ? barMaskFor(&s, BAR_LEFT(n + 1)) : barMaskFor(&s, BAR_FULL);
		CHECK(popcount(l) == n && popcount(r) == n, "%s: step %d lights %d/%d segments", name, n, popcount(l), popcount(r));
		CHECK((l & next) == l, "%s: left step %d is not inside the next step", name, n);
	}
	CHECK(barMaskFor(&s, 'A') == 0 && barMaskFor(&s, BAR_LEFT(0)) == 0, "%s: a non-bar code gives a mask", name);
}

int main(void) {
	//        5h  5-hour bar  |  weekly bar  wk
	layout(24, 16.67f, 50.0f, "16#9.............#####50");   // 23 and 70 of 140 steps
	layout(24, 100.0f, 100.0f, "FU####################FU");
	layout(24, 99.9f, 99.9f, "99####################99");   // number rounds down, bar is full
	layout(24, 0.0f, 0.0f, "0......................0");   // one digit at the border
	layout(24, -1.0f, -1.0f, "--....................--");   // unknown
	layout(24, 150.0f, -5.0f, "FU##########..........--");   // clamped; negative = unknown
	layout(24, 7.8f, 5.0f, "7.B..................g.5");   // 11 and 7 steps
	layout(24, 42.0f, 64.3f, "42####3........f######64");   // 59 and 90 steps
	layout(24, 100.0f / 140, 0.0f, "0.1....................0");   // one step = 1/140 (0.714 %)
	layout(24, 100.0f * 30 / 140, 0.0f, "21##2..................0");
	layout(24, 0.0f, 100.0f * 27 / 140, "0...................m#19");

	// 12-digit hardware: 4 bar digits per half (56 steps).
	layout(12, 50.0f, 50.0f, "50##....##50");

	CHECK(!barIsCode('A') && barIsCode(BAR_FULL) && barIsCode(BAR_RIGHT(13)) && !barIsCode(0xEE) &&
	      !barIsCode(0xF0) && !barIsCode(0xFE) && !barIsCode(0xE0), "barIsCode");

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
