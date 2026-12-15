#ifndef TERMINAL_H
#define TERMINAL_H

int terminal_init(void);

double calculate_time_taken(struct timespec *t0, struct timespec *t1);

int generate_random_num(int max);

#endif
