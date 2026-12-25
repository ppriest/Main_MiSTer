// The unlocks of Lumines and Lumines II (PSP) on the OSD, for the MiSTer main program that comes with the ports (GPL 3,
// as Main_MiSTer is). The games run on the ARM: the page shows what the running one says in a file in memory that both
// map, and asks for what is chosen there. The game's side is src/host/unlocks.c of
// https://gitlab.com/DecompRecomp/lumines-recomp.
//
// The page's lines go into the core's configuration string, which the menu reads again each time it draws them. Their
// status bits are from 100 up, which the core is never given (it takes 64).

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "user_io.h"
#include "lumines_options.h"

#define NAME "/tmp/lumines_unlocks"
enum { KINDS = 3, EVERYTHING = KINDS, NOTHING, ACTIONS };

struct shared			// unlocks.c has the same
{
	char magic[8];		// "LUMUNLK1"
	int32_t pid;		// the game's
	uint32_t ready;		// 0: nothing can be unlocked now
	uint32_t have[KINDS], all[KINDS];
	volatile uint32_t ask;	// a count << 8, and what
	volatile uint32_t done;	// the last one the game has acted on
};

static const struct { const char *bit, *text; } LINE[ACTIONS] =
{
	{ "[100]", "Unlock all skins" },
	{ "[101]", "Unlock all stages" },
	{ "[102]", "Unlock all characters" },
	{ "[103]", "Unlock everything" },
	{ "[104]", "Lock everything again" },
};

static int shown;		// the string has the page
static int warned;		// the lock was chosen once,
static uint32_t warned_at;	// at this time in ms

static uint32_t now_ms()
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// The running game's file; each start of a game makes a new one
static struct shared *open_shared()
{
	int fd = open(NAME, O_RDWR | O_CLOEXEC);
	if (fd < 0) return NULL;
	struct stat st;
	struct shared *s = (struct shared *)MAP_FAILED;
	if (!fstat(fd, &st) && st.st_size == (off_t)sizeof(*s))
		s = (struct shared *)mmap(NULL, sizeof(*s), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	if (s == (struct shared *)MAP_FAILED) return NULL;
	if (!memcmp(s->magic, "LUMUNLK1", 8) && s->pid > 0 && (!kill(s->pid, 0) || errno == EPERM)) return s;
	munmap(s, sizeof(*s));
	return NULL;
}

static int write_page(char *text, int max, char page)
{
	int k = snprintf(text, max, "P%c,Unlocks;", page);
	int second = strcasestr(user_io_get_core_name(), "Lumines II") != NULL;
	struct shared *s = open_shared();
	if (s && s->ready)
	{
		static const char *const kind[KINDS] = { "Skins", "Stages", "Characters" };
		if (now_ms() - warned_at > 10000) warned = 0;
		for (int i = 0; i < KINDS; i++) k += snprintf(text + k, max - k, "P%c-,%s: %u of %u;", page, kind[i], s->have[i], s->all[i]);
		k += snprintf(text + k, max - k, "P%c-;", page);
		for (int i = 0; i < ACTIONS; i++)
		{
			if (i == NOTHING) k += snprintf(text + k, max - k, "P%c-;", page);
			k += snprintf(text + k, max - k, "P%cT%s,%s;", page, LINE[i].bit, (i == NOTHING && warned) ? "Sure? Choose it again" : LINE[i].text);
		}
		k += snprintf(text + k, max - k, second ? "P%c-;P%c-,To keep it save in the game:;P%c-,Start in its main menu;" :
			"P%c-;P%c-,For the current player;P%c-,The game saves it;", page, page, page);
	}
	else if (s) k += snprintf(text + k, max - k, second ? "P%c-,Once the game's menu has;P%c-,been opened;" :
		"P%c-,Once there is a player and;P%c-,the menu stands still;", page, page);
	else k += snprintf(text + k, max - k, "P%c-,The game is not running;", page);
	if (s) munmap(s, sizeof(*s));
	return k;
}

// the string, just read from the core: the page goes after its first two fields, the core's name and its UART field
void lumines_options_confstr(char *confstr, int max)
{
	static const char *const names[] = { "Lumines", "Lumines II", "p_Lumines", "p_Lumines II" };
	static char text[1000];
	int ours = 0;
	shown = 0;
	for (const char *n : names) ours |= !strcasecmp(user_io_get_core_name(), n);
	if (!ours) return;

	char *at = strchr(confstr, ';');
	if (at) at = strchr(at + 1, ';');
	if (!at) return;
	at++;

	char want[4] = ";P1";
	while (strstr(confstr, want)) if (want[2]++ == '9') return;	// a page the core does not have
	int k = write_page(text, sizeof(text), want[2]);
	if (k >= (int)sizeof(text) || (int)strlen(confstr) + k + 1 > max) return;
	memmove(at + k, at, strlen(at) + 1);
	memcpy(at, text, k);
	shown = 1;
}

void lumines_options_trigger(const char *opt)
{
	if (!shown) return;
	int what = 0;
	while (what < ACTIONS && strncmp(opt, LINE[what].bit, strlen(LINE[what].bit))) what++;
	if (what == ACTIONS) return;

	int sure = warned && now_ms() - warned_at <= 10000;
	warned = 0;
	if (what == NOTHING && !sure)
	{
		warned = 1;
		warned_at = now_ms();
		return;
	}

	struct shared *s = open_shared();
	if (s && s->ready)
	{
		uint32_t ask = (((s->ask >> 8) + 1) << 8) | what;
		s->ask = ask;
		for (int i = 0; i < 20 && s->done != ask; i++) usleep(5000);	// so that the page has the new numbers
	}
	if (s) munmap(s, sizeof(*s));
}
