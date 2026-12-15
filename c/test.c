#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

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

int main(void) {
  terminal_init();
  printf("jsfdklfjskdlfjsldkf \n");
  printf("fjdslkfjskldjkl");
  printf("\b\b _xx______");
  printf("\x1b[A");
  printf("\x1b[A");
  printf("\x1b[A"); // this moves the cursor up
  printf("\r 000000");
}
