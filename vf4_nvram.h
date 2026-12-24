// Virtua Fighter 4 FT's NVRAM: see vf4_nvram.cpp
#include <stdint.h>
int vf4_nvram_size();			// 0: another core
int vf4_nvram_put(uint8_t *buf);
int vf4_nvram_changed();
int vf4_nvram_get(uint8_t *buf);
void vf4_nvram_saved();
