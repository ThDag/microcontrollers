#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "terminal.h"

static int piece_list[7][4][2] = {
    {{0, 0}, {1, 0}, {2, 0}, {3, 0}}, {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}}, {{0, 0}, {0, 1}, {1, 1}, {2, 1}},
    {{2, 0}, {0, 1}, {1, 1}, {2, 1}}, {{1, 0}, {2, 0}, {0, 1}, {1, 1}},
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}}};

// this function find the distance of main from origin as cordinate abstracting
// their actual cordinate. and if reverse is true it will make the actual
// cordinate from the abstracted main.
int pixel_cordinate_helper(int origin[2], int pixel[2], int *return_pixel,
                           bool reverse) {
  if (reverse) {
    return_pixel[0] = pixel[0] + origin[0];
    return_pixel[1] = pixel[1] + origin[1];
    return 1;
  }
  return_pixel[0] = pixel[0] - origin[0];
  return_pixel[1] = pixel[1] - origin[1];
  return 1;
}

// all this built on the this pattern thats the case for rotating a cordinate
// around origin clockwise
// clang-format off
// +2 +1
// +1 -2
// -2 -1
// -1 +2
// clang-format on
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

int main() {
  int random_piece[][2] = {{3, 0}, {4, 0}, {5, 0}, {6, 0}};

  int return_pixel[2] = {0};

  int pixel1[2] = {15, 32};
  int pixel2[2] = {16, 29};

  pixel_cordinate_helper(pixel1, pixel2, return_pixel, 0);
  pixel_cordinate_helper(pixel1, return_pixel, return_pixel, 1);
}

// this function moves the piece to nearest to origin so it can be compared to
// piece_list
// int normalize_piece(int hero[4][2]) {
//   bool reached_zero = 0;
//   while (reached_zero == 0) {
//     for (int i = 0; i < 4; i++) {
//       if (hero[i][0] == 0) {
//         reached_zero = 1;
//         break;
//       }
//     }
//     if (reached_zero == 0) {
//       for (int i = 0; i < 4; i++) {
//         hero[i][0]--;
//       }
//     }
//   }
//
//   return 1;
// }
