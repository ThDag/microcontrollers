#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "terminal.h"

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
//

void delay_ms(long ms) {
  struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};
  while (nanosleep(&ts, &ts) == -1) {
  }
}

// direction has to be 1,2,3 or 4. in order of w,a,s,d
int move_update_hero(int *hero, char canvas[][24], int direction) {
  int x = hero[0];
  int y = hero[1];

  char *current_line = canvas[y];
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
  current_line = canvas[y];
  current_line[x] = ' ';

  // printf("xy: %i - %i \n", x, y);
  // printf("hero: %i - %i \n", hero[0], hero[1]);
  return 1;
}

int move_hero_down(int *hero, char canvas[][24], int row_count) {
  int below_hero[] = {hero[0], hero[1] + 1};
  char char_below_hero = canvas[below_hero[1]][below_hero[0]];
  if (char_below_hero != '#') {
    printf("below is not hashtag \n");
    return 0;
  } else if (below_hero[1] == row_count) {
    printf("reached bottom \n");
    return 0;
  }

  printf("%i %i\n", below_hero[1], row_count);
  char *current_line = canvas[hero[1]];
  current_line[hero[0]] = '#';
  hero[0] = below_hero[0];
  hero[1] = below_hero[1];
  current_line = canvas[hero[1]];
  current_line[hero[0]] = ' ';

  return 1;
}

int init_new_hero(int *hero, char canvas[][24], int row_count) {
  hero[0] = 10;
  hero[1] = 0;

  return 1;
}

int main(void) {
  terminal_init();

  // move the line to end of screen
  // for (int i = 0; i < 100; i++) {
  //   printf("\n");
  // }

  char canvas[9][24] = {
      "######################", "######################",
      "######################", "######################",
      "######################", "######################",
      "######################", "######################",
      "######################",
  };
  int canvas_row_count = sizeof(canvas) / sizeof(canvas[0]);

  int hero[] = {10, 0};

  unsigned char c;
  while (1) {
    ssize_t n = read(STDIN_FILENO, &c, 1);
    if (n > 0) {
      // printf("%i ", (int)c);
      // if (c == 119) {
      //   move_update_hero(hero, canvas, 1);
      // } else if (c == 97) {
      //   move_update_hero(hero, canvas, 2);
      // } else if (c == 115) {
      //   move_update_hero(hero, canvas, 3);
      // } else if (c == 100) {
      //   move_update_hero(hero, canvas, 4);
      // }
      int hero_moved_down = move_hero_down(hero, canvas, canvas_row_count);

      if (!hero_moved_down) {
        init_new_hero(hero, canvas, canvas_row_count);
      }

      for (int i = 0; i < 2; i++) {
        printf("\n");
      }
      for (unsigned long j = 0; j < sizeof(canvas) / sizeof(canvas[0]); j++) {
        printf("%s \n", canvas[j]);
      }
    }
    usleep(100000); // 10 ms pause; run non-blocking work here
  }
}
