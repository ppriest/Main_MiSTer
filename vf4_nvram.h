// Virtua Fighter 4 FT's NVRAM: see vf4_nvram.cpp
#include <stdint.h>
int vf4_nvram_size();			// 0: another core
int vf4_nvram_put(uint8_t *buf);
int vf4_nvram_changed();
int vf4_nvram_get(uint8_t *buf);
void vf4_nvram_saved();

// the card readers; only when vf4_nvram_running()
enum { VF4_EJECT = 0, VF4_CARDS = 30, VF4_NEW_CARD = 31 };	// what is asked for; 1 to VF4_CARDS: that card
int vf4_nvram_running();
int vf4_card_in(int player);		// 1 up; 0 none
enum { VF4_STAYS = 1, VF4_COMES = 2 };
int vf4_card_state(int player);		// the card in is in play; one is about to go in
uint32_t vf4_nvram_seq();		// another when the block is
void vf4_card_ask(int player, int what);
