#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_NAME 32
#define TABLE_SIZE 10

typedef struct {
  char name[MAX_NAME];
  int age;
} person;

person DUMMY_PERSON = {.name = "NULL_text", .age = 0};
person *hash_table[TABLE_SIZE];

void init_table() {
  for (int i = 0; i < TABLE_SIZE; i++) {
    hash_table[i] = NULL;
  }
}

unsigned int hash(char *name) {
  int hash = 0;
  for (int i = 0; i < strlen(name); i++) {
    hash += name[i];
    hash = (hash * name[i]) % TABLE_SIZE;
  }

  return hash;
}

bool hash_table_insert(person *person) {
  unsigned int index = hash(person->name);

  if (hash_table[index] == NULL) {
    hash_table[index] = person;
    return 1;
  } else {
    // if the spot is taken iterate until you find an empty spot or reach the
    // end
    int next_index = 1;
    while (next_index + index < TABLE_SIZE) {
      if (hash_table[index + next_index] == NULL) {
        hash_table[index + next_index] = person;
        return 1;
      }
      next_index += 1;
    };
    return 0;
  }
}

// the purpose of seperating the address look and the actual lookup that returns
// the person pointer is so that we can use the same function for delete
// function aswell. because delete needs the address of the location on the
// hash_table.
person **hash_table_lookup_address(char *name) {
  int index = hash(name);
  if (hash_table[index] != NULL && strcmp(hash_table[index]->name, name) == 0) {
    return &hash_table[index];
  }
  if (hash_table[index] != NULL && strcmp(hash_table[index]->name, name) != 0) {
    // if the index is not null but also not the name then we must iterate until
    // we find it, reach null or reach the end of table

    int next_index = 1;
    while (next_index + index < TABLE_SIZE) {
      if (hash_table[index + next_index] == NULL) {
        break;
      }
      if (strcmp(hash_table[index + next_index]->name, name) == 0) {
        return &hash_table[index + next_index];
      }
      next_index += 1;
    }
  }
  return NULL;
}

person *hash_table_lookup(char *name) {
  person **result = hash_table_lookup_address(name);
  if (result == NULL) {
    return NULL;
  }

  return *result;
}

bool hash_table_delete(char *name) {
  int index = hash(name);

  person **address_of_hash_table = hash_table_lookup_address(name);

  if (address_of_hash_table != NULL) {
    *address_of_hash_table = &DUMMY_PERSON;
    return 1;
  }

  return 0;
}

void print_table() {
  for (int i = 0; i < TABLE_SIZE; i++) {
    if (hash_table[i] == NULL) {
      printf("%i ---\n", i);
    } else {
      printf("%i %s \n", i, hash_table[i]->name);
    }
  }
}

int main(void) {

  person john = {.name = "johnhh", .age = 41};
  person augh = {.name = "mike", .age = 14};
  person bobby = {.name = "bob", .age = 12};
  person taha = {.name = "genious", .age = 62};
  person dumbass = {.name = "bum", .age = 19};
  person hate = {.name = "ihateyou", .age = 82};
  person love = {.name = "iloveyou", .age = 55};
  person bruh = {.name = "bruh", .age = 55};
  person heyo = {.name = "heyo", .age = 55};

  int is_error = 1;
  int result = hash_table_insert(&john);
  is_error *= result;
  result = hash_table_insert(&augh);
  is_error *= result;
  result = hash_table_insert(&bobby);
  is_error *= result;
  result = hash_table_insert(&taha);
  is_error *= result;
  result = hash_table_insert(&dumbass);
  is_error *= result;
  result = hash_table_insert(&hate);
  is_error *= result;
  result = hash_table_insert(&love);
  is_error *= result;
  result = hash_table_insert(&bruh);
  is_error *= result;
  result = hash_table_insert(&heyo);
  is_error *= result;

  if (is_error == 0) {
    printf("something went wrong somewhere idk\n");
  }

  // hash_table_delete("mike");
  // person *lookedup = hash_table_lookup("ihateyou");
  // printf("%i \n\n", lookedup->age);

  print_table();
}
