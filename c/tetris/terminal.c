#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "terminal.h"

int terminal_init(void) {
  struct termios old, raw;
  tcgetattr(STDIN_FILENO, &old);
  raw = old;
  raw.c_lflag &= ~(ICANON | ECHO);
  raw.c_cc[VMIN] = 0;
  raw.c_cc[VTIME] = 0;
  tcsetattr(STDIN_FILENO, TCSANOW, &raw);

  return 0;
}

double calculate_time_taken(struct timespec *t0, struct timespec *t1) {
  struct timespec start = *t0;
  struct timespec end = *t1;
  double time_taken;
  time_taken = (end.tv_sec - start.tv_sec) * 1e9;
  time_taken = (time_taken + (end.tv_nsec - start.tv_nsec)) * 1e-9;

  return time_taken;
}

int generate_random_num(int max) {
  struct timespec t0;
  clock_gettime(CLOCK_REALTIME, &t0);
  srand(t0.tv_nsec);
  return rand() % max;
}
