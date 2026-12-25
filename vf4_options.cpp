// Virtua Fighter 4 FT's options on the OSD, for the MiSTer main program that comes with the port (GPL 3, as
// Main_MiSTer is). user_io.cpp calls: the options' lines go into the core's configuration string, on a page of
// their own, and their values are status bits from 96 up, which the core is never given (it takes 64).
//
// The values are kept in a file, one line KEY=VALUE each, and not only in MiSTer's CFG: the game's start script reads
// them there. Under Pinedra Collection it is the game's settings file, where Collection's own page of the game writes
// "full_detail" too; installed by itself (the core's name is then ALONE) it is in the game's folder. The lines of
// others stay as they are. A game that runs has read them at its start.
//
// Installed by itself the game has a second page, the two card readers: the cards are listed from its NVRAM
// (vf4_nvram.cpp), which also takes what is chosen to the game. The menu reads the configuration string each time it
// draws a page, so the list is as the cards are then.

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

static const struct { const char *card, *load, *eject; } READER[2] =
{
	{ "[104:100]", "[110]", "[111]" },
	{ "[109:105]", "[112]", "[113]" },
};
static int list[2][VF4_CARDS + 1], listed[2];	// what each line's values stand for: cards, and VF4_NEW_CARD last

static int chosen(int player)
{
	int v = user_io_status_get(READER[player].card);
	return listed[player] ? list[player][(v < listed[player]) ? v : 0] : 0;
}

// the block's layout: vf4_save.h, and the game's card_pack for a card's own bytes
static int cards_page(char *to, int max, char page)
{
	static const char *const who[16] = { "AKIRA", "SARAH", "LAU", "SHUN", "JEFFRY", "PAI", "JACKY", "KAGE", "LION", "WOLF",
		"AOI", "BRAD", "BLAZE", "DURAL", "GOH", "VANESSA" };
	static uint8_t b[0x9000];
	static int last[2];
	if (!vf4_nvram_running()) return 0;
	for (int i = 0; !vf4_nvram_get(b); i++)
	{
		if (i == 20) return 0;
		usleep(100);
	}

	int k = snprintf(to, max, "P%c,Cards;", page);
	for (int pl = 0; pl < 2; pl++)
	{
		int in = vf4_card_in(pl), want = chosen(pl), at = 0, n = 0;
		if (b[8 + pl] != last[pl]) want = last[pl] = b[8 + pl];		// the card this player had last

		if (in) k += snprintf(to + k, max - k, "P%c-,Player %d: card %d is in;", page, pl + 1, in);
		else k += snprintf(to + k, max - k, "P%c-,Player %d: no card in;", page, pl + 1);
		k += snprintf(to + k, max - k, "P%cO%s,Card", page, READER[pl].card);
		for (int c = 1; c <= VF4_CARDS; c++)
		{
			const uint8_t *g = b + 0x8100 + (c - 1) * 0x80;
			int used = 0;
			for (int i = 20; i < 0x7f; i++) used |= g[i];
			if (g[0] != 0x10 || !used) continue;
			g += 20;
			if (c == want) at = n;
			list[pl][n++] = c;
			if (g[2] & 0x40) k += snprintf(to + k, max - k, ",%d %s used up", c, who[g[3] & 15]);
			else k += snprintf(to + k, max - k, ",%d %s %dW %dL", c, who[g[3] & 15], g[5] | (g[6] << 8), g[7] | (g[8] << 8));
		}
		if (n < VF4_CARDS)
		{
			if (want == VF4_NEW_CARD) at = n;
			list[pl][n++] = VF4_NEW_CARD;
			k += snprintf(to + k, max - k, ",New card");
		}
		listed[pl] = n;
		if ((int)user_io_status_get(READER[pl].card) != at) user_io_status_set(READER[pl].card, at);
		k += snprintf(to + k, max - k, ";P%cR%s,Load Card;P%cR%s,Eject Card;", page, READER[pl].load, page, READER[pl].eject);
		if (!pl) k += snprintf(to + k, max - k, "P%c-;", page);
	}
	return k;
}

void vf4_options_trigger(const char *opt)
{
	if (!ready || !vf4_nvram_running()) return;
	for (int pl = 0; pl < 2; pl++)
	{
		int k = strlen(READER[pl].load);
		if (!strncmp(opt, READER[pl].load, k) && listed[pl]) vf4_card_ask(pl, chosen(pl));
		if (!strncmp(opt, READER[pl].eject, k)) vf4_card_ask(pl, VF4_EJECT);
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
