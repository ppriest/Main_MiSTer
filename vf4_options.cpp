// Virtua Fighter 4 FT's options on the OSD, for the MiSTer main program that comes with the port (GPL 3, as
// Main_MiSTer is). user_io.cpp calls: the options' lines go into the core's configuration string, on a page of
// their own, and their values are status bits from 96 up, which the core is never given (it takes 64).
//
// The values are kept in a file, one line KEY=VALUE each, and not only in MiSTer's CFG: the game's start script reads
// them there. Under Pinedra Collection it is the game's settings file, where Collection's own page of the game writes
// "full_detail" too; installed by itself (the core's name is then ALONE) it is in the game's folder. The lines of
// others stay as they are. A game that runs has read them at its start.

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

// the lines after the string's first two fields (the core's name and its UART field)
void vf4_options_confstr(char *confstr, int max)
{
	char add[800], page = '1';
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
