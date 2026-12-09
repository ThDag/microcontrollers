#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void print_array(int *array, int arraySize) {
  for (int i = 0; i < arraySize; i++) {
    printf("%i -- %i \n", i, array[i]);
  }
  printf("------ \n ");
}

bool calculatePrefixSuffix(int *array, int arraySize, int *prefix,
                           int *suffix) {
  // the first elements got nothing before them so they are one (not zero
  // because when we calculate the result of that index we multiply prefix and
  // suffix)
  prefix[0] = 1;
  suffix[arraySize - 1] = 1;

  int currentproduct = 1;
  for (int i = 1; i < arraySize; i++) {
    currentproduct *= array[i - 1];
    prefix[i] = currentproduct;
  }

  currentproduct = 1;
  for (int i = arraySize - 2; i >= 0; i--) {
    currentproduct *= array[i + 1];
    suffix[i] = currentproduct;
  }

  // print_array(prefix, arraySize);
  // print_array(suffix, arraySize);

  return 1;
}

int *productExceptSelf(int *nums, int numsSize, int *returnSize) {
  int *returnArray = malloc(numsSize * sizeof(int));
  *returnSize = numsSize;

  int zeroCount = 0;
  int zeroIndex = 0;
  for (int i = 0; i < numsSize; i++) {
    if (nums[i] == 0) {
      zeroCount += 1;
      zeroIndex = i;
    }
  }

  if (zeroCount > 0) {
    memset(returnArray, 0, numsSize * sizeof(int));
  }
  if (zeroCount == 1) {

    int theNumber = 1;
    for (int i = 0; i < numsSize; i++) {
      if (i != zeroIndex)
        theNumber *= nums[i];
    }
    returnArray[zeroIndex] = theNumber;

  } else {

    int prefix[numsSize] = {};
    int suffix[numsSize] = {};
    calculatePrefixSuffix(nums, numsSize, prefix, suffix);

    for (int i = 0; i < numsSize; i++) {
      returnArray[i] = prefix[i] * suffix[i];
    }
  }

  return returnArray;
}

int main() {
  int nums[] = {-1, 1, 0, -3, 3};
  int dummy_int = 0;
  int array_size = sizeof(nums) / sizeof(int);

  int *agustus = productExceptSelf(nums, array_size, &dummy_int);
  print_array(agustus, array_size);
  // calculatePrefixSuffix(nums, 6);
}

// // brute for solution
// int *productExceptSelf(int *nums, int numsSize, int *returnSize) {
//   int *returnArray = malloc(numsSize * sizeof(int));
//   *returnSize = numsSize;
//
//   for (int i = 0; i < numsSize; i++) {
//     int theNumber = 1;
//
//     for (int j = 0; j < numsSize; j++) {
//       if (j == i)
//         continue;
//       theNumber *= nums[j];
//     }
//     returnArray[i] = theNumber;
//   }
//
//   // print_array(returnArray, numsSize);
//   return returnArray;
// }
