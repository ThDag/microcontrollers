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

  // move the line to end of screen
  for (int i = 0; i < 20; i++) {
    printf("\n");
  }

  char line1[] = "###########";
  char line2[] = "###########";
  char line3[] = "###########";
  char line4[] = "###########";
  char line5[] = "###########";
  char line6[] = "###########";

  char *lines[6] = {
      line1, line2, line3, line4, line5, line6,
  };

  int *dots[] = {
      (int[]){0, 0}, (int[]){1, 0}, (int[]){2, 0}, (int[]){3, 0},
      (int[]){4, 0}, (int[]){5, 0}, (int[]){5, 1}, (int[]){5, 2},
      (int[]){5, 3}, (int[]){5, 4}, (int[]){5, 5},
  };

  for (int i = 0; i < sizeof(dots) / sizeof(dots[0]); i++) {

    int x = dots[i][0];
    int y = dots[i][1];

    char *current_line = lines[y];
    current_line[x] = ' ';

    if (i != 0) {
      x = dots[i - 1][0];
      y = dots[i - 1][1];

      current_line = lines[y];
      current_line[x] = '#';
    }

    for (int j = 0; j < 6; j++) {
      printf("%s \n", lines[j]);
    }
    delay_ms(100);
  }

  // int x = dots[2][0]; // 2
  // int y = dots[2][1]; // 3
  //
  // char *current_line = lines[y];
  // current_line[x] = ' ';
  //
}
