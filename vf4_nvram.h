// Virtua Fighter 4 FT's NVRAM: see vf4_nvram.cpp
#include <stdint.h>
int vf4_nvram_size();			// 0: another core
int vf4_nvram_put(uint8_t *buf);
void vf4_nvram_collection();	// under Pinedra Collection, when the core is loaded: the game saves by itself, the file is for the OSD
int vf4_nvram_changed();
int vf4_nvram_get(uint8_t *buf);
void vf4_nvram_saved();

// the card readers; only when vf4_nvram_running()
enum { VF4_EJECT = 0, VF4_CARDS = 30, VF4_NEW_CARD = 31, VF4_ASK_CODE = 34 };	// what is asked for; 1 to VF4_CARDS: that card
int vf4_nvram_running();
int vf4_card_in(int player);		// 1 up; 0 none
enum { VF4_STAYS = 1, VF4_COMES = 2 };
int vf4_card_asked(int player);		// the game has not acted on the last ask yet
int vf4_card_state(int player);		// the card in is in play; one is about to go in
// the online lobby: where the game is. The game has the same (vf4_lobby.h)
enum { VF4_ONLINE_NO, VF4_ONLINE_ALONE, VF4_ONLINE_LOBBY, VF4_ONLINE_MATCH };
int vf4_online();
void vf4_online_choose();		// in it, or out

uint32_t vf4_nvram_seq();		// another when the block is
void vf4_card_ask(int player, int what);

// a code to log in to the site of the game's server with. The game has the same (vf4_plus.h)
enum { VF4_SITE_NONE, VF4_SITE_ASKING, VF4_SITE_SHOWN, VF4_SITE_OLD, VF4_SITE_NO_CARD, VF4_SITE_NO_SERVER, VF4_SITE_NOT_PLUS,
	VF4_SITE_NO_ANSWER, VF4_SITE_NOT_TRUSTED, VF4_SITE_NO_CLOCK, VF4_SITE_NEW, VF4_SITE_BLOCKED, VF4_SITE_LATER };
struct vf4_site { uint32_t state, id; char code[12]; };
struct vf4_site_qr { uint8_t side, row[37][5]; };	// side modules square, a bit each, 1 dark; side 0: none
struct vf4_site vf4_site_of(int player);
struct vf4_site_qr vf4_site_qr_of(int player);	// the site's address with the code
const char *vf4_site_url();		// "" without a server
