#pragma once
#include <stdbool.h>
#include <stddef.h>

bool download_by_id(char *msg, size_t size, int *saved_id);
void download_selected_level(int id, char *msg, size_t size, int *saved_id);
