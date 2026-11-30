#pragma once

#include <stdint.h>

#define PROGRESS_FILE "SOKOBAN.SAV"
#define PROGRESS_MAGIC0 'S'
#define PROGRESS_MAGIC1 'K'
#define PROGRESS_MAGIC2 'B'
#define PROGRESS_VERSION 1

uint8_t progress_load(uint8_t *flags, uint8_t count);
void progress_save(const uint8_t *flags, uint8_t count);
