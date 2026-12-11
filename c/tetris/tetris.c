#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "terminal.h"

void delay_ms(long ms) {
  struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};
  while (nanosleep(&ts, &ts) == -1) {
  }
}

// direction has to be 1,2,3 or 4. in order of w,a,s,d
int move_update_hero(int *hero, char **lines, int direction) {
  int x = hero[0];
  int y = hero[1];

  char *current_line = lines[y];
  current_line[x] = '#';
  switch (direction) {
  case 1:
    y -= 1;
    break;
  case 2:
    x -= 1;
    break;
  case 3:
    y += 1;
    break;
  case 4:
    x += 1;
    break;
  }
  hero[0] = x;
  hero[1] = y;
  current_line = lines[y];
  current_line[x] = ' ';

  // printf("xy: %i - %i \n", x, y);
  // printf("hero: %i - %i \n", hero[0], hero[1]);
  return 1;
}

int main(void) {
  terminal_init();

  // move the line to end of screen
  for (int i = 0; i < 100; i++) {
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

  for (unsigned long i = 0; i < sizeof(dots) / sizeof(dots[0]); i++) {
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

  int hero[] = {5, 5};

  unsigned char c;
  while (1) {
    ssize_t n = read(STDIN_FILENO, &c, 1);
    if (n > 0) {
      // printf("%i ", (int)c);
      // fflush(stdout);
      if (c == 119) {
        move_update_hero(hero, lines, 1);
      } else if (c == 97) {
        move_update_hero(hero, lines, 2);
      } else if (c == 115) {
        move_update_hero(hero, lines, 3);
      } else if (c == 100) {
        move_update_hero(hero, lines, 4);
      }
      for (int j = 0; j < 6; j++) {
        printf("%s \n", lines[j]);
      }
    }
    usleep(100000); // 10 ms pause; run non-blocking work here
  }
}
