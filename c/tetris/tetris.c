#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "terminal.h"

// direction has to be 1,2,3 or 4. in order of w,a,s,d
int move_update_hero(int hero[4][2], char canvas[][10], int direction) {
  for (int i = 0; i < 4; i++) {

    int x = hero[i][0];
    int y = hero[i][1];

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
    hero[i][0] = x;
    hero[i][1] = y;
  }
  // for (int i = 0; i < 4; i++) {
  //   char *current_line = canvas[hero[i][1]];
  //   current_line[hero[i][0]] = '.';
  // }

  // printf("xy: %i - %i \n", x, y);
  // printf("hero: %i - %i \n", hero[0], hero[1]);
  return 1;
}

int move_hero_down(int hero[4][2], char canvas[][10], int row_count) {
  bool can_move_down = 1;
  for (int i = 0; i < 4; i++) {

    int below_hero[] = {hero[i][0], hero[i][1] + 1};
    char char_below_hero = canvas[below_hero[1]][below_hero[0]];
    if (char_below_hero != '#' && char_below_hero != '.') {
      printf("below is not hashtag \n");
      can_move_down = 0;
      break;
    } else if (below_hero[1] >= row_count) {
      printf("reached bottom \n");
      can_move_down = 0;
      break;
    }
  }

  if (can_move_down) {
    // seperate loops for erasing and drawing because if in one loop each pixel
    // paints over the previous one
    char *current_line;
    // for (int i = 0; i < 4; i++) {
    //   // printf("%i %i\n", below_hero[1], row_count);
    //   current_line = canvas[hero[i][1]];
    //   current_line[hero[i][0]] = '#';
    // }
    for (int i = 0; i < 4; i++) {
      hero[i][1]++;
      // current_line = canvas[hero[i][1]];
      // current_line[hero[i][0]] = '.';
    }
  }

  if (!can_move_down) {
    // turn the dot into space character for hero
    for (int i = 0; i < 4; i++) {
      char *current_line = canvas[hero[i][1]];
      current_line[hero[i][0]] = ' ';
      // printf("hero %i %i", hero[i][0], hero[i][1]);
    }
    return 0;
  }

  return 1;
}

int handle_completed_rows(int hero[][2], char canvas[][10], int row_count,
                          int column_count) {
  // default 4 because thats the max possible lines cleared in one move
  int rows_completed[4] = {0};
  int next_idx = 0;

  // check each row to see if it is full
  for (int i = 0; i < row_count; i++) {
    bool complete_flag = 1;
    for (int j = 0; j < column_count; j++) {
      if (canvas[i][j] != ' ') {
        complete_flag = 0;
        // printf("CP %i %i ", i, j);
        break;
      };
    }
    if (complete_flag) {
      rows_completed[next_idx] = i;
      next_idx++;
    }
  }

  // shift lines down above any line completed (aka delete lines)
  for (int i = 0; i < next_idx; i++) {
    int delete_index = rows_completed[i];
    for (int j = delete_index; j > 0; j--) {
      // printf("%i -- ", j);

      // size if column_count + 1 because of the null termination char.
      memcpy(canvas[j], canvas[j - 1], column_count + 1);
    }
  }

  // printf("rows completeed \n");
  // for (int i = 0; i < 4; i++) {
  //   printf("%i - ", rows_completed[i]);
  // }
  return 1;
}

int init_new_hero(int hero[4][2], char canvas[][10], int row_count) {
  // hero[0][0] = 5;
  // hero[0][1] = 0;
  // hero[1][0] = 6;
  // hero[1][1] = 0;
  // hero[2][0] = 5;
  // hero[2][1] = 1;
  // hero[3][0] = 6;
  // hero[3][1] = 1;

  // this is so 2 pieces that got 2 orientation has same chance for pieces with
  // one orientation
  int piece_index[10] = {0, 0, 1, 1, 2, 2, 3, 4, 5, 6};
  // index points are the first cordinate for each piece
  int piece_list[7][4][2] = {
      {{4, 0}, {3, 0}, {5, 0}, {6, 0}}, {{4, 0}, {5, 0}, {4, 1}, {5, 1}},
      {{4, 1}, {4, 0}, {3, 1}, {5, 1}}, {{4, 1}, {3, 0}, {3, 1}, {5, 1}},
      {{4, 1}, {5, 0}, {3, 1}, {5, 1}}, {{4, 0}, {5, 0}, {3, 1}, {4, 1}},
      {{4, 0}, {3, 0}, {4, 1}, {5, 1}}};

  int random_num = generate_random_num(10);
  // int piece[4][2] = piece_list[piece_index[random_num]];

  memcpy(hero, piece_list[piece_index[random_num]], sizeof(piece_list[0]));

  // for (int i = 0; i < 4; i++) {
  //   char *current_line = canvas[hero[i][1]];
  //   current_line[hero[i][0]] = '.';
  // }

  return 1;
}

int render_canvas(int hero[4][2], char canvas[][10], int row_count,
                  int column_count) {

  // clear hero renderings and refresh them
  for (int i = 0; i < row_count; i++) {
    for (int j = 0; j < column_count; j++) {
      if (canvas[i][j] == '.')
        canvas[i][j] = '#';
    }
  }
  for (int i = 0; i < 4; i++) {
    canvas[hero[i][1]][hero[i][0]] = '.';
  }

  for (int i = 0; i < row_count; i++) {
    for (int j = 0; j < column_count; j++) {
      if (canvas[i][j] == '.') {
        printf("##");
      } else if (canvas[i][j] == ' ') {
        printf("[]");
      } else {
        printf("--");
      }
      // printf("%c%c", canvas[i][j], canvas[i][j]);
    }
    printf("\n");
  }
  printf("\x1b[20A");

  return 1;
}

int rotate_hero(int hero[4][2], char canvas[][10]) {

  for (int i = 1; i < 4; i++) {
    int temp_pixel[2] = {0};
    memcpy(temp_pixel, hero[i], sizeof(temp_pixel));

    // pixel_cordinate_helper(hero[0], temp_pixel, temp_pixel, 0);
    temp_pixel[0] = hero[0][0] - temp_pixel[0];
    temp_pixel[1] = hero[0][1] - temp_pixel[1];

    // flip the x y
    int temp_int = temp_pixel[0];
    temp_pixel[0] = temp_pixel[1];
    temp_pixel[1] = temp_int;

    // flip their positivity according to the pattern
    if ((temp_pixel[0] > 0 && temp_pixel[1] > 0) ||
        (temp_pixel[0] < 0 && temp_pixel[1] < 0)) {
      temp_pixel[0] *= -1;

    } else {
      temp_pixel[1] *= -1;
    }

    // pixel_cordinate_helper(hero[0], temp_pixel, hero[i], 1);
    temp_pixel[0] = hero[0][0] + temp_pixel[0];
    temp_pixel[1] = hero[0][1] + temp_pixel[1];

    memcpy(hero[i], temp_pixel, sizeof(temp_pixel));
  }

  return 1;
}

int main(void) {
  terminal_init();

  struct timespec t0, t1;

  char canvas[20][10] = {
      "##########", "##########", "##########", "##########", "##########",
      "##########", "##########", "##########", "##########", "##########",
      "##########", "##########", "##########", "##########", "##########",
      "##########", "##########", "##########", "##########", "##########",
  };
  int canvas_row_count = sizeof(canvas) / sizeof(canvas[0]);
  int canvas_column_count = sizeof(canvas) / canvas_row_count;

  int hero[4][2] = {};
  init_new_hero(hero, canvas, canvas_row_count);

  unsigned char c;
  while (1) {

    int hero_moved_down = move_hero_down(hero, canvas, canvas_row_count);

    for (int i = 0; i < 8; i++) {
      clock_gettime(CLOCK_REALTIME, &t0);

      ssize_t n = read(STDIN_FILENO, &c, 1);
      if (n > 0) {
        // printf("%i ", (int)c);

        if (c == 119) {
          // move_update_hero(hero, canvas, 1);
          rotate_hero(hero, canvas);
        } else if (c == 97) {
          move_update_hero(hero, canvas, 2);
        } else if (c == 115) {
          move_update_hero(hero, canvas, 3);
        } else if (c == 100) {
          move_update_hero(hero, canvas, 4);
        }
      }
      if (!hero_moved_down) {
        handle_completed_rows(hero, canvas, canvas_row_count,
                              canvas_column_count);
        init_new_hero(hero, canvas, canvas_row_count);
        hero_moved_down = 1;
      }

      render_canvas(hero, canvas, canvas_row_count, canvas_column_count);

      clock_gettime(CLOCK_REALTIME, &t1);
      double time_taken = calculate_time_taken(&t0, &t1);
      usleep(100000 - (time_taken * 10000));
    }
  }
}
