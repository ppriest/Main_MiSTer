// Virtua Fighter 4 FT's options on the OSD, for the MiSTer main program that comes with the port (GPL 3, as
// Main_MiSTer is). user_io.cpp calls: the options' lines go into the core's configuration string, on a page of
// their own, and their values are status bits from 96 up, which the core is never given (it takes 64).
//
// The values are kept in a file, one line KEY=VALUE each, and not only in MiSTer's CFG: the game's start script reads
// them there. Under Pinedra Collection it is the game's settings file, where Collection's own page of the game writes
// "full_detail" too; installed by itself (the core's name is then ALONE) it is in the game's folder. The lines of
// others stay as they are. A game that runs has read them at its start.
//
// Installed by itself the game has two more pages. The two card readers: the cards are listed from its NVRAM
// (vf4_nvram.cpp), which also takes what is chosen to the game. And the login for the site of its VF.NET server, which
// the game has and shows for a minute. The menu reads the configuration string each time it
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
	{ "[97]",     "fight_60",    "O[97],Refresh rate,30fps,<60fps;", 2, { "0", "1" } },
	{ "[98]",     "reverb_off",  "O[98],Reverb,On,Off;", 2, { "0", "1" } },
	{ "[99]",     "freeplay",    "O[99],Free play,Off,On;", 2, { "0", "1" } },
};
#define N (int)(sizeof(OPT) / sizeof(OPT[0]))

static int now[N], ready;

static const struct { const char *card, *load, *eject, *login, *password; } READER[2] =
{
	{ "[104:100]", "[110]", "[111]", "[114]", "[115]" },
	{ "[109:105]", "[112]", "[113]", "[116]", "[117]" },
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

// what the page says of a player's login for VF.NET's site, in two lines
static void login_lines(char to[2][32], const struct vf4_site *s)
{
	static const char *const say[] = { "", "asking the server...", "", "password is your own", "no card inserted", "no server in server.txt",
		"server.txt has http://", "server does not answer", "server not trusted", "MiSTer has no clock time", "play a match first", "card is blocked", "try again later" };
	to[0][0] = to[1][0] = 0;
	if (s->state == VF4_SITE_SHOWN)
	{
		snprintf(to[0], sizeof(to[0]), "ID %u", s->id);
		snprintf(to[1], sizeof(to[1]), "Initial password %s", s->password);
	}
	else if (s->state && s->state < sizeof(say) / sizeof(say[0])) snprintf(to[0], sizeof(to[0]), "%s", say[s->state]);
}

struct shown { uint32_t seq; int in[2], state[2], ask[2], ask_password[2]; struct vf4_site site[2]; };
static struct shown drawn;

static struct shown readers()
{
	struct shown s = {};
	s.seq = vf4_nvram_seq();
	for (int pl = 0; pl < 2; pl++) s.in[pl] = vf4_card_in(pl), s.state[pl] = vf4_card_state(pl), s.ask[pl] = asking(&sure[pl]), s.ask_password[pl] = asking(&sure_password[pl]), s.site[pl] = vf4_site_of(pl);
	return s;
}

int vf4_options_changed()
{
	if (!ready || !vf4_nvram_running()) return 0;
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

// by the character and the VF.NET ID, or the card's place before it is registered. With "Card:" 28 characters at most
static const char *name_of(const uint8_t *b, int c)
{
	static const char *const who[16] = { "AKIRA", "SARAH", "LAU", "SHUN", "JEFFRY", "PAI", "JACKY", "KAGE", "LION", "WOLF",
		"AOI", "BRAD", "BLAZE", "DURAL", "GOH", "VANESSA" };
	static char s[32];
	const uint8_t *g = card_of(b, c) + 20;
	int id = g[19] | (g[20] << 8) | (g[21] << 16);
	snprintf(s, sizeof(s), "%s %s%d%s", who[g[3] & 15], id ? "" : "card ", id ? id : c, (g[2] & 0x40) ? " full" : "");
	return s;
}

// the block's layout: vf4_save.h, and the game's card_pack for a card's own bytes
static int cards_page(char *to, int max, char page)
{
	static uint8_t b[0x9000];
	static int last[2], fresh[2];
	if (!vf4_nvram_running()) return 0;
	drawn = readers();
	for (int i = 0; !vf4_nvram_get(b); i++)
	{
		if (i == 20) return 0;
		usleep(100);
	}

	int k = snprintf(to, max, "P%c,Cards;", page);
	for (int pl = 0; pl < 2; pl++)
	{
		int in = drawn.in[pl], state = drawn.state[pl], want = chosen(pl), at = 0, n = 0, found = 0;
		if (in < 1 || in > VF4_CARDS) in = 0;
		int kept = in && written(card_of(b, in));
		if (in && (in != last[pl] || (kept && fresh[pl]))) want = last[pl] = in;	// the line starts at the card that is in
		if (in) fresh[pl] = !kept;

		if (state == VF4_COMES) k += snprintf(to + k, max - k, "P%c-,Player %d: loading...;", page, pl + 1);
		else k += snprintf(to + k, max - k, "P%c-,Player %d: %s;", page, pl + 1, kept ? name_of(b, in) : in ? "new card" : "no card inserted");
		// the line is there without a card too: the ones below stay where they are
		if (state != VF4_COMES && kept)
		{
			const uint8_t *g = card_of(b, in) + 20;
			k += snprintf(to + k, max - k, "P%c-,%s %dW %dL;", page, (state == VF4_STAYS) ? "in play" : "loaded", g[5] | (g[6] << 8), g[7] | (g[8] << 8));
		}
		else if (state != VF4_COMES && in) k += snprintf(to + k, max - k, "P%c-,saved at character select;", page);
		else k += snprintf(to + k, max - k, "P%c-;", page);
		k += snprintf(to + k, max - k, "P%cO%s,Card", page, READER[pl].card);
		for (int c = 1; c <= VF4_CARDS; c++)
		{
			if (!written(card_of(b, c))) continue;
			if (c == drawn.in[!pl]) continue;	// the other player has it
			if (c == want) at = n, found = 1;
			list[pl][n++] = c;
			k += snprintf(to + k, max - k, ",%s", name_of(b, c));
		}
		if (n < VF4_CARDS)
		{
			if (want == VF4_NEW_CARD || (want == in && !found)) at = n;	// a new one is not listed until it is written
			list[pl][n++] = VF4_NEW_CARD;
			k += snprintf(to + k, max - k, ",New card");
		}
		listed[pl] = n;
		if (list[pl][at] != VF4_NEW_CARD) sure[pl] = drawn.ask[pl] = 0;
		if ((int)user_io_status_get(READER[pl].card) != at) user_io_status_set(READER[pl].card, at);
		k += snprintf(to + k, max - k, ";P%cT%s,%s;P%cT%s,Eject Card;", page, READER[pl].load, drawn.ask[pl] ? "Make a new card? Again: yes" : "Load Card", page, READER[pl].eject);
		if (!pl) k += snprintf(to + k, max - k, "P%c-;", page);
	}
	return k;
}

// a page of its own: with it the cards' would be longer than the OSD
static int site_page(char *to, int max, char page)
{
	if (!vf4_nvram_running()) return 0;
	int k = snprintf(to, max, "P%c,VF.NET Site;", page);
	for (int pl = 0; pl < 2; pl++)
	{
		char line[2][32];
		login_lines(line, &drawn.site[pl]);
		k += snprintf(to + k, max - k, "P%c-,Player %d;P%cT%s,Show Site Login;P%cT%s,%s;P%c-%s%s;P%c-%s%s;", page, pl + 1, page, READER[pl].login,
			page, READER[pl].password, drawn.ask_password[pl] ? "Change it? Again: yes" : "New Initial Password", page, *line[0] ? "," : "", line[0], page, *line[1] ? "," : "", line[1]);
		if (!pl) k += snprintf(to + k, max - k, "P%c-;", page);
	}
	return k;
}

void vf4_options_trigger(const char *opt)
{
	if (!ready || !vf4_nvram_running()) return;
	for (int pl = 0; pl < 2; pl++)
	{
		int k = strlen(READER[pl].load), yes = asking(&sure[pl]), yes_password = asking(&sure_password[pl]);
		sure[pl] = sure_password[pl] = 0;
		if (!strncmp(opt, READER[pl].login, k)) vf4_card_ask(pl, VF4_ASK_LOGIN);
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

	int k = snprintf(add, sizeof(add), "P%c,Virtua Fighter 4 FT;P%c-,Used from the next start:;", page, page);
	for (int i = 0; i < N; i++) k += snprintf(add + k, sizeof(add) - k, "P%c%s", page, OPT[i].line);

	if (page < '9') k += cards_page(add + k, sizeof(add) - k, page + 1);
	if (page < '8') k += site_page(add + k, sizeof(add) - k, page + 2);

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
