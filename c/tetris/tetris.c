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
int move_update_hero(int *hero, char lines[][24], int direction) {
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

// int handle_filled_lines(char lines[][24], int row_count) {
//   printf("he");
//   for (int i = 0; i < row_count; i++) {
//     for (int j = 0; sizeof(lines[0]) / sizeof(lines[0][0]); j++) {
//       if (lines[i][j] != ' ') {
//         return 0;
//       }
//     }
//   }
//   return 1;
// }

int main(void) {
  terminal_init();

  // move the line to end of screen
  // for (int i = 0; i < 100; i++) {
  //   printf("\n");
  // }

  char lines[9][24] = {
      "######################", "######################",
      "######################", "######################",
      "######################", "######################",
      "######################", "######################",
      "######################",
  };

  int hero[] = {5, 5};

  unsigned char c;
  while (1) {
    ssize_t n = read(STDIN_FILENO, &c, 1);
    if (n > 0) {
      // printf("%i ", (int)c);
      if (c == 119) {
        move_update_hero(hero, lines, 1);
      } else if (c == 97) {
        move_update_hero(hero, lines, 2);
      } else if (c == 115) {
        move_update_hero(hero, lines, 3);
      } else if (c == 100) {
        move_update_hero(hero, lines, 4);
      }

      for (int i = 0; i < 50; i++) {
        printf("\n");
      }
      for (unsigned long j = 0; j < sizeof(lines) / sizeof(lines[0]); j++) {
        printf("%s \n", lines[j]);
      }
    }
    usleep(100000); // 10 ms pause; run non-blocking work here
  }
}
