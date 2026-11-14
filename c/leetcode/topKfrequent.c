// code is written with these premises
//
// Constraints:
// 1 <= nums.length <= 105
// -104 <= nums[i] <= 104
// k is in the range [1, the number of unique elements in the array].
// It is guaranteed that the answer is unique.
//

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

// --------------------------------------------------------

typedef struct {

  uint32_t *data;
  int count;
  int capacity;

} intVector;

intVector *intVector_init() {
  intVector *newVector = malloc(sizeof(intVector));

  newVector->capacity = 8;
  newVector->count = 0;
  newVector->data = malloc(sizeof(uint32_t) * newVector->capacity);

  if (!newVector->data) {
    free(newVector);
    return NULL;
  }

  return newVector;
}

bool intVector_push(intVector *intVector, uint32_t item) {
  if (intVector->count >= intVector->capacity) {
    int newCapacity = intVector->capacity * 2;
    uint32_t *new_data =
        realloc(intVector->data, newCapacity * sizeof(uint32_t));

    if (!new_data)
      return 0; // Allocation failure

    intVector->data = new_data;
    intVector->capacity = newCapacity;
  }

  intVector->data[intVector->count++] = item;

  return 1;
}

bool intVector_clean(intVector *intVector) {
  free(intVector->data);
  free(intVector);

  return 1;
}

bool intVector_print(intVector *intVector) {
  for (int i = 0; i < intVector->count; i++) {
    printf("%i - %i \n", i, intVector->data[i]);
  }
  return 1;
}

// ----------------------------------------------------------------------
static int joe[20004] = {0};

void printJoe(int *joe) {
  for (int i = 0; i < 20004; i++) {
    if (joe[i] != 0) {
      printf("%i -- %i \n", i, joe[i]);
    }
  }
}

int compare(const void *a, const void *b) {
  uint32_t x = *(uint32_t *)a;
  uint32_t y = *(uint32_t *)b;

  if (joe[x] > joe[y])
    return -1;
  if (joe[x] == joe[y])
    return 0;
  return 1;
}

int *topKFrequent(int *nums, int numsSize, int k, int *returnSize) {
  // for leetcode; it doesn't reset static defined variables in every run
  memset(joe, 0, sizeof(joe));

  intVector *uniqueNums = intVector_init();

  for (int i = 0; i < numsSize; i++) {
    if (joe[nums[i] + 10000] == 0) {
      intVector_push(uniqueNums, (uint32_t)nums[i] + 10000);
    }
    // the +10000 is for sliding all the numbers so we got no negative numbers
    // (range starts at -10000)
    joe[nums[i] + 10000] += 1;
  }

  int len = uniqueNums->count;
  qsort(uniqueNums->data, len, sizeof(uint32_t), compare);

  for (int i = 0; i <= k; i++) {
    uniqueNums->data[i] -= 10000;
  }

  // intVector_print(uniqueNums);
  // printJoe(joe);
  *returnSize = k;
  return (int *)uniqueNums->data;
}

int main() {
  // int nums[32] = {1, 2, 1, 2, 1, 2, 3, 1, 3, 2};
  int nums[10] = {1, 2, 4, 1, 3, 5, 5, 3, 1, 2};

  int dummy_int = 0;

  bool result =
      topKFrequent(&nums[0], sizeof(nums) / sizeof(nums[0]), 3, &dummy_int);
  printf("%li", sizeof(nums) / sizeof(nums[0]));
}
