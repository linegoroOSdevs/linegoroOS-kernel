#ifndef KEYBORD_H
#define KEYBORD_H

#include <stdint.h>

int keybord_init(void);
int keybord_controller_present(void);
int keybord_try_read_char(char* out_char);
int keybord_poll_check(unsigned int max_polls);

#endif
