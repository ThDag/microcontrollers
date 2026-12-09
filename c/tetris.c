#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void delay_ms(long ms) {
  struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};
  while (nanosleep(&ts, &ts) == -1) {
  }
}

int main(void) {
  char line1[] = "##### #####";
  char line2[] = "####   ####";
  char line3[] = "####   ####";
  char line4[] = "###########";
  char line5[] = "## ## ## ##";
  char line6[] = "###########";

  char *lines[6] = {
      line1, line2, line3, line4, line5, line6,
  };

  for (int i = 0; i < 7; i++) {
    if (i == 3) {
      char *current_line = lines[i];
      current_line[2] = 'W';
    }
    printf("%s \n", lines[i]);
  }
}
