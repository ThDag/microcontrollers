#include <stdio.h>
#include <termios.h>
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
