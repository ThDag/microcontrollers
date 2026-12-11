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

  // unsigned char c;
  // while (1) {
  //   ssize_t n = read(STDIN_FILENO, &c, 1);
  //   if (n > 0) {
  //     if (c == 27) { // ESC to quit
  //       break;
  //     }
  //     printf("%d ", c);
  //     fflush(stdout);
  //   }
  //
  //   usleep(10000); // 10 ms pause; run non-blocking work here
  // }

  // tcsetattr(STDIN_FILENO, TCSANOW, &old);
  return 0;
}

// int main(void) {
//   printf("start\n");
//   fflush(stdout);
//   return terminal_init();
// }
