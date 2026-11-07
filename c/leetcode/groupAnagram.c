#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void print_bin8(uint8_t n) {
  for (int i = 7; i >= 0; i--) {
    putchar((n & (1 << i)) ? '1' : '0');
  }
  putchar('\n');
}

bool isAnagram(char **strs, int strsSize, int *returnSize,
               int **returnColumnSizes) {}

int main() {

  char s[] = "abcdefghijklmnwxybdabdaz";
  char t[] = "abcdefghijklmnwxybdabdaz";

  bool result = isAnagram(s, t);
}
