// Host test for s14clock_firmware/transitions.h
//   cc -std=c99 -Wall -o /tmp/transitions_test test/transitions_test.c && /tmp/transitions_test
#include <stdio.h>
#include "../s14clock_firmware/transitions.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
	const char *names[] = { "none", "shutter", "shift", "drip", "flip", "flash", "spin" };
	for (int i = 0; i < 7; i++) CHECK(transitionFromName(names[i]) == i, "%s", names[i]);
	CHECK(transitionFromName("FLASH") == 5 && transitionFromName("Spin") == 6, "any case");
	CHECK(transitionFromName("0") == 0 && transitionFromName("6") == 6, "numbers");
	CHECK(transitionFromName("7") == -1 && transitionFromName("10") == -1, "numbers out of range");
	CHECK(transitionFromName("") == -1 && transitionFromName(0) == -1, "empty");
	CHECK(transitionFromName("sparkle") == -1 && transitionFromName("flashflashflash") == -1, "unknown");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails ? 1 : 0;
}
