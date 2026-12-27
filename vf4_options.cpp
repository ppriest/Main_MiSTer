// Virtua Fighter 4 FT's options on the OSD, for the MiSTer main program that comes with the port (GPL 3, as
// Main_MiSTer is). user_io.cpp calls: the options' lines go into the core's configuration string, on a page of
// their own, and their values are status bits from 96 up, which the core is never given (it takes 64).
//
// The values are kept in a file, one line KEY=VALUE each, and not only in MiSTer's CFG: the game's start script reads
// them there. Under Pinedra Collection it is the game's settings file, where Collection's own page of the game writes
// "full_detail" too; installed by itself (the core's name is then ALONE) it is in the game's folder. The lines of
// others stay as they are. A game that runs has read them at its start.
//
// While the game runs there is a line for the online lobby above the pages: Play Online, or out of the lobby or its match.
//
// The game has two more pages, one for each player: the card reader, with the cards listed from its
// NVRAM (vf4_nvram.cpp), which also takes what is chosen to the game, and the login for the site of its VF.NET server,
// which the game asks the server for when the page is opened. The menu reads the configuration string each time it
// draws a page, and draws it again when vf4_options_changed().

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#include "user_io.h"
#include "vf4_options.h"
#include "vf4_nvram.h"
#include "support/arcade/mra_loader.h"

#define ALONE "vf4ft"
static const char *file_name()
{
	return strcasecmp(user_io_get_core_name(), ALONE) ? "/media/fat/pinedra/settings/virtuafighter4.cfg" : "/media/fat/games/vf4ft/options.cfg";
}

// the first value of each is the default: status bits start as 0
static const struct { const char *bits, *key, *line; int n; const char *value[2]; } OPT[] =
{
	{ "[96]",     "full_detail", "O[96],Detail,Reduced,Full;", 2, { "0", "1" } },
	{ "[97]",     "fight_30",    "O[97],Refresh rate,<60fps,30fps;", 2, { "0", "1" } },
	{ "[98]",     "reverb_off",  "O[98],Reverb,On,Off;", 2, { "0", "1" } },
	{ "[99]",     "freeplay",    "O[99],Free play,Off,On;", 2, { "0", "1" } },
};
#define N (int)(sizeof(OPT) / sizeof(OPT[0]))

static int now[N], ready;

static const struct { const char *card, *load, *eject, *password; } READER[2] =
{
	{ "[104:100]", "[110]", "[111]", "[115]" },
	{ "[109:105]", "[112]", "[113]", "[117]" },
};
static int list[2][VF4_CARDS + 1], listed[2];	// what each line's values stand for: cards, and VF4_NEW_CARD last

static int chosen(int player)
{
	int v = user_io_status_get(READER[player].card);
	return listed[player] ? list[player][(v < listed[player]) ? v : 0] : 0;
}

// a new card, and a new password, is made when its line is chosen a second time, within this many seconds
#define SURE 6
static time_t sure[2], sure_password[2];
static int asking(const time_t *until)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return *until && t.tv_sec < *until;
}

static time_t soon()
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + SURE;
}

// the site of the game's server and a player's login for it, in three lines. A line has 27 characters, and
// what only tells something starts with two spaces, so that it does not look like one to choose. The third is an
// action when the player has chosen a password on the site: nobody can show that one, but the game can make another
static int login_lines(char *to, int max, char page, int pl, const struct vf4_site *s, int in, int sure)
{
	static const char *const say[] = { "", "asking...", "", "", "no card", "no server", "needs https", "no answer", "not trusted", "no clock time",
		"after 1st match", "card is blocked", "try again later" };
	const char *url = vf4_site_url();
	if (!*url) return snprintf(to, max, "P%c-,  %s;P%c-;P%c-;", page, vf4_nvram_size() ? "No server in server.txt" : "VF.NET is off", page, page);
	if (strlen(url) > 25 && strstr(url, "://")) url = strstr(url, "://") + 3;

	char id[16];
	snprintf(id, sizeof(id), "%u", s->id);
	int state = in ? (int)s->state : VF4_SITE_NO_CARD, known = state == VF4_SITE_SHOWN || state == VF4_SITE_OWN;
	int k = snprintf(to, max, "P%c-,  %.25s;P%c-,  Login:    %s;", page, url, page, known ? id : (state < (int)(sizeof(say) / sizeof(say[0]))) ? say[state] : "");
	if (state == VF4_SITE_OWN) return k + snprintf(to + k, max - k, "P%cT%s,%s;", page, READER[pl].password, sure ? "Reset it? Again: yes" : "Password Reset");
	return k + snprintf(to + k, max - k, "P%c-,  Password: %s;", page, (state == VF4_SITE_SHOWN) ? s->password : "");
}

#define ONLINE "[118]"

struct shown { uint32_t seq; int online, in[2], state[2], ask[2], ask_password[2]; struct vf4_site site[2]; char url[64]; };
static struct shown drawn;
static char first_page;		// player 1's; the next is player 2's

static struct shown readers()
{
	struct shown s = {};
	s.seq = vf4_nvram_seq();
	s.online = vf4_online();
	for (int pl = 0; pl < 2; pl++) s.in[pl] = vf4_card_in(pl), s.state[pl] = vf4_card_state(pl), s.ask[pl] = asking(&sure[pl]), s.ask_password[pl] = asking(&sure_password[pl]), s.site[pl] = vf4_site_of(pl);
	snprintf(s.url, sizeof(s.url), "%s", vf4_site_url());
	return s;
}

// asks for the login each time a player's page is opened, as the password can have been changed on the site since; and
// when the game has nothing to show: another card is in, or its last answer was one that can change
static void ask_login(int page)
{
	static int open = -1, want;
	static time_t seen, last;
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	int pl = first_page ? page - (first_page - '0') : -1;
	if (pl != 0 && pl != 1) pl = -1;
	if (pl != open || t.tv_sec - seen > 1) want = 1, last = 0;
	open = pl;
	seen = t.tv_sec;
	if (pl < 0 || !vf4_card_in(pl) || vf4_card_state(pl) == VF4_COMES || vf4_card_asked(pl)) return;
	if ((!want && vf4_site_of(pl).state != VF4_SITE_NONE) || (last && t.tv_sec - last < 3)) return;
	want = 0;
	last = t.tv_sec;
	vf4_card_ask(pl, VF4_ASK_LOGIN);
}

// called all the time while the menu shows a page of the core's
int vf4_options_changed(int page)
{
	if (!ready || !vf4_nvram_running()) return 0;
	ask_login(page);
	struct shown s = readers();
	return !(s.seq & 1) && memcmp(&s, &drawn, sizeof(s));
}

static const uint8_t *card_of(const uint8_t *b, int c) { return b + 0x8100 + (c - 1) * 0x80; }

static int written(const uint8_t *g)
{
	int used = 0;
	for (int i = 20; i < 0x7f; i++) used |= g[i];
	return g[0] == 0x10 && used;
}

// by the character and the VF.NET ID, or the card's place before it is registered. With "Card:" and " (P2)" 28 characters at most
static const char *name_of(const uint8_t *b, int c)
{
	static const char *const who[16] = { "AKIRA", "SARAH", "LAU", "SHUN", "JEFFRY", "PAI", "JACKY", "KAGE", "LION", "WOLF",
		"AOI", "LEI-FEI", "VANESSA", "DURAL", "GOH", "BRAD" };
	static char s[32];
	const uint8_t *g = card_of(b, c) + 20;
	int id = g[19] | (g[20] << 8) | (g[21] << 16);
	snprintf(s, sizeof(s), "%s %s%d%s", who[g[3] & 15], id ? "" : "card ", id ? id : c, (g[2] & 0x40) ? " full" : "");
	return s;
}

// The block's layout: vf4_save.h, and the game's card_pack for a card's own bytes.
// A page for each player, alike: the card in the reader, the cards to choose from, and the login for the site. Lines that
// say nothing are there too: the ones below stay where they are
static int card_page(char *to, int max, char page, int pl, const uint8_t *b)
{
	static int last[2], fresh[2], begun[2];
	int in = drawn.in[pl], state = drawn.state[pl], want = chosen(pl), at = 0, n = 0, found = 0, free = -1;
	if (in < 1 || in > VF4_CARDS) in = 0;
	int kept = in && written(card_of(b, in));
	if (in && (in != last[pl] || (kept && fresh[pl]))) want = last[pl] = in;	// the line starts at the card that is in
	if (in) fresh[pl] = !kept;
	if (b[0] == 'V' && !begun[pl]++ && !in && b[8 + pl] && b[8 + pl] != drawn.in[!pl]) want = b[8 + pl];	// at the card played with last time

	int k = snprintf(to, max, "P%c,Player %d Card;", page, pl + 1);
	if (state == VF4_COMES) k += snprintf(to + k, max - k, "P%c-,  Loading...;P%c-;", page, page);
	else if (kept)
	{
		const uint8_t *g = card_of(b, in) + 20;
		k += snprintf(to + k, max - k, "P%c-,  %s;P%c-,  %s %dW %dL;", page, name_of(b, in), page, (state == VF4_STAYS) ? "in play" : "loaded", g[5] | (g[6] << 8), g[7] | (g[8] << 8));
	}
	else if (in) k += snprintf(to + k, max - k, "P%c-,  New card;P%c-,  saved at character select;", page, page);
	else k += snprintf(to + k, max - k, "P%c-,  No card inserted;P%c-;", page, page);

	k += snprintf(to + k, max - k, "P%c-;P%cO%s,Card", page, page, READER[pl].card);
	for (int c = 1; c <= VF4_CARDS; c++)
	{
		if (!written(card_of(b, c))) continue;
		int theirs = c == drawn.in[!pl];	// the other player has it: loading it here takes it from them
		if (c == want) at = n, found = 1;
		if (!theirs && free < 0) free = n;
		list[pl][n++] = c;
		k += snprintf(to + k, max - k, ",%s%s", name_of(b, c), !theirs ? "" : pl ? " (P1)" : " (P2)");
	}
	if (n < VF4_CARDS)
	{
		if (want == VF4_NEW_CARD || (want == in && !found)) at = n, found = 1;	// a new one is not listed until it is written
		if (free < 0) free = n;
		list[pl][n++] = VF4_NEW_CARD;
		k += snprintf(to + k, max - k, ",New card");
	}
	if (!found && free >= 0) at = free;		// not the other player's, unless it is chosen
	listed[pl] = n;
	if (list[pl][at] != VF4_NEW_CARD) sure[pl] = drawn.ask[pl] = 0;
	if ((int)user_io_status_get(READER[pl].card) != at) user_io_status_set(READER[pl].card, at);
	k += snprintf(to + k, max - k, ";P%cT%s,%s;P%cT%s,Eject Card;", page, READER[pl].load, drawn.ask[pl] ? "Make a new card? Again: yes" : "Load Card", page, READER[pl].eject);

	k += snprintf(to + k, max - k, "P%c-;", page);
	k += login_lines(to + k, max - k, page, pl, &drawn.site[pl], in, drawn.ask_password[pl]);
	return k;
}

// on the core's first page, and it closes the OSD: the lobby is on the game's own screen
static int online_line(char *to, int max)
{
	static const char *const say[] = { "", "Play Online (Lobby)", "Leave the Lobby", "Leave the Match" };
	int at = vf4_nvram_running() ? vf4_online() : VF4_ONLINE_NO;
	return (at > VF4_ONLINE_NO && at <= VF4_ONLINE_MATCH) ? snprintf(to, max, "R" ONLINE ",%s;", say[at]) : 0;
}

static int card_pages(char *to, int max, char page)
{
	static uint8_t b[0x9000];
	first_page = page;
	if (!vf4_nvram_running()) return 0;
	drawn = readers();
	for (int i = 0; !vf4_nvram_get(b); i++)
	{
		if (i == 20) return 0;
		usleep(100);
	}
	int k = card_page(to, max, page, 0, b);
	return k + card_page(to + k, max - k, page + 1, 1, b);
}

void vf4_options_trigger(const char *opt)
{
	if (!ready || !vf4_nvram_running()) return;
	if (!strncmp(opt, ONLINE, strlen(ONLINE))) vf4_online_choose();
	for (int pl = 0; pl < 2; pl++)
	{
		int k = strlen(READER[pl].load), yes = asking(&sure[pl]), yes_password = asking(&sure_password[pl]);
		sure[pl] = sure_password[pl] = 0;
		if (!strncmp(opt, READER[pl].password, k))
		{
			if (yes_password) vf4_card_ask(pl, VF4_ASK_PASSWORD);
			else sure_password[pl] = soon();
		}
		if (!strncmp(opt, READER[pl].eject, k)) vf4_card_ask(pl, VF4_EJECT);
		if (strncmp(opt, READER[pl].load, k) || !listed[pl]) continue;
		if (chosen(pl) != VF4_NEW_CARD || yes) vf4_card_ask(pl, chosen(pl));
		else sure[pl] = soon();
	}
}

// the lines after the string's first two fields (the core's name and its UART field)
void vf4_options_confstr(char *confstr, int max)
{
	static char add[4000];
	char page = '1';
	char *at = strchr(confstr, ';');
	if (at) at = strchr(at + 1, ';');
	if (!at) return;
	at++;

	for (char want[4] = ";P1"; page <= '9'; page++)		// a page the core does not have
	{
		want[2] = page;
		if (!strstr(confstr, want)) break;
	}
	if (page > '9') return;

	int k = online_line(add, sizeof(add));
	k += snprintf(add + k, sizeof(add) - k, "P%c,Virtua Fighter 4 FT;P%c-,Used from the next start:;", page, page);
	for (int i = 0; i < N; i++) k += snprintf(add + k, sizeof(add) - k, "P%c%s", page, OPT[i].line);

	if (page < '8') k += card_pages(add + k, sizeof(add) - k, page + 1);

	if ((int)strlen(confstr) + k + 1 > max) return;
	memmove(at + k, at, strlen(at) + 1);
	memcpy(at, add, k);
	ready = 1;
}

static int find(const char *line)
{
	for (int i = 0; i < N; i++)
	{
		int k = strlen(OPT[i].key);
		if (!strncmp(line, OPT[i].key, k) && line[k] == '=') return i;
	}
	return -1;
}

// after MiSTer has read its CFG: the file's values, and the defaults for those it does not have
void vf4_options_load()
{
	if (!ready) return;
	vf4_nvram_collection();
	memset(now, 0, sizeof(now));

	char line[256];
	FILE *f = fopen(file_name(), "r");
	while (f && fgets(line, sizeof(line), f))
	{
		int i = find(line);
		if (i < 0) continue;
		const char *v = strchr(line, '=') + 1;
		for (int j = 0; j < OPT[i].n; j++) if (!strncmp(v, OPT[i].value[j], 1)) now[i] = j;
	}
	if (f) fclose(f);

	for (int i = 0; i < N; i++) user_io_status_set(OPT[i].bits, now[i]);
}

static void save()
{
	char line[256];
	struct stat st;
	char name[128], part[128];
	snprintf(name, sizeof(name), "%s", file_name());
	*strrchr(name, '/') = 0;
	if (stat(name, &st)) return;		// the folder is not there: nothing would read it
	snprintf(name, sizeof(name), "%s", file_name());
	snprintf(part, sizeof(part), "%s.new", file_name());

	FILE *in = fopen(name, "r"), *f = fopen(part, "w");
	if (f)
	{
		int start = 1, keep = 1;		// a line longer than the buffer comes in pieces
		while (in && fgets(line, sizeof(line), in))
		{
			if (start) keep = find(line) < 0;
			if (keep) fputs(line, f);
			start = strchr(line, '\n') != NULL;
		}
		if (!start && keep) fputc('\n', f);
		for (int i = 0; i < N; i++) fprintf(f, "%s=%s\n", OPT[i].key, OPT[i].value[now[i]]);
		if (!fclose(f)) rename(part, name);
	}
	if (in) fclose(in);
}

// twice a second: a value changed on the OSD, or what the game keeps (vf4_nvram.cpp)
void vf4_options_poll()
{
	static struct timespec last;
	struct timespec t;
	if (!ready) return;
	clock_gettime(CLOCK_MONOTONIC, &t);
	if ((t.tv_sec - last.tv_sec) * 1000 + (t.tv_nsec - last.tv_nsec) / 1000000 < 500) return;
	last = t;

	int changed = 0;
	for (int i = 0; i < N; i++)
	{
		int v = user_io_status_get(OPT[i].bits);
		if (v >= OPT[i].n) v = 0;
		if (v != now[i]) now[i] = v, changed = 1;
	}
	if (changed) save();
	if (vf4_nvram_changed()) arcade_nvm_save();
}
