// bar.h - quota bar glyphs for the scan() ISR
//
// While _bar_active is set, scan() draws codes 0xE1..0xFD from the tables
// here, not from the font. When it is clear, those codes are Aurebesh again.
// The tables are made once per font table by barSetup(), from glyphs that
// the font already has, so the bar works on every hardware revision and
// in rotated mode.

#pragma once
#include "bar_math.h"

#define BAR_FONTS 4

static volatile uint8_t _bar_active = 0;
// The layout in use. Set by gaugesLoad() (gauges.h); read in the main loop only.
static BarLayoutCfg _bar_cfg;
static const uint32_t *_bar_font[BAR_FONTS];
static uint32_t _bar_mask[BAR_FONTS][BAR_CODES];   // index: code - BAR_CODE_BASE
static uint8_t  _bar_on[BAR_FONTS][BAR_CODES];
static BarSegments _bar_seg[BAR_FONTS];
// Box digits: [font][0 = left, 1 = right]. Written by barSetBox() in the main
// loop, read by scan(). Each value is one 32-bit store, so it is atomic.
static volatile uint32_t _bar_box_mask[BAR_FONTS][2];
static volatile uint8_t  _bar_box_on[BAR_FONTS][2];

// Digits that the gauges can use on this hardware.
static inline int barDigits() {
	return _num_of_digits > 24 ? 24 : _num_of_digits;
}

void barSetup(const uint32_t *a, const uint32_t *b, const uint32_t *ac, const uint32_t *bc) {
	const uint32_t *fonts[BAR_FONTS] = { a, b, ac, bc };
	for (int f = 0; f < BAR_FONTS; f++) {
		_bar_font[f] = fonts[f];
		BarSegments s = barSegmentsFromFont(fonts[f]);
		_bar_seg[f] = s;
		for (int i = 0; i < BAR_CODES; i++) {
			uint32_t m = barMaskFor(&s, BAR_CODE_BASE + i);
			_bar_mask[f][i] = m;
			_bar_on[f][i] = barOnTime(m);
		}
	}
}

// Set the box digits. known = 0 leaves both box digits dark.
void barSetBox(uint32_t set, uint8_t known) {
	for (int f = 0; f < BAR_FONTS; f++) {
		uint32_t l = 0, r = 0;
		if (known) barBoxMasks(&_bar_seg[f], set, &l, &r);
		_bar_box_mask[f][0] = l;
		_bar_box_mask[f][1] = r;
		_bar_box_on[f][0] = barOnTime(l);
		_bar_box_on[f][1] = barOnTime(r);
	}
}

// Called from scan(). Returns 1 and sets *mask, *on for a bar code.
static inline uint8_t barLookup(const uint32_t *font, uint8_t ch, uint32_t *mask, uint8_t *on) {
	if (!_bar_active || !barIsCode(ch)) return 0;
	for (int f = 0; f < BAR_FONTS; f++) {
		if (_bar_font[f] == font) {
			if (ch == BAR_BOX_LEFT || ch == BAR_BOX_RIGHT) {
				const int side = ch == BAR_BOX_RIGHT;
				*mask = _bar_box_mask[f][side];
				*on = _bar_box_on[f][side];
				return 1;
			}
			*mask = _bar_mask[f][ch - BAR_CODE_BASE];
			*on = _bar_on[f][ch - BAR_CODE_BASE];
			return 1;
		}
	}
	return 0;
}
