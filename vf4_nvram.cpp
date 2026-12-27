// Virtua Fighter 4 FT's NVRAM. The game runs on the ARM and the core has nothing of it, so what MiSTer saves and loads
// for an arcade core goes to and from the game here: the block is in a file in memory that both have mapped. Kept as
// any other's: config/nvram/<the .mra's name>.nvm (support/arcade/mra_loader.cpp calls this).
//
// The game's side is src/port/pinedra/vf4_save.c of https://gitlab.com/DecompRecomp/vf4ft-recomp.

#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "user_io.h"
#include "vf4_nvram.h"

#define ALONE "vf4ft"
#define COLLECTION "p_Virtua Fighter 4 FT"
#define NAME  "/tmp/vf4_nvram"
#define SIZE  0x9000

struct shared				// vf4_save.c has the same
{
	char magic[8];			// "VF4NVRM1"
	volatile uint32_t seq;		// odd while the game writes the block
	volatile uint32_t saved;	// the seq that is in the .nvm
	uint32_t size;
	int32_t pid;			// this program's: the game takes no file of one that has ended
	volatile uint32_t ask[2];	// each player's card, asked for on the OSD: a count << 8, and what (vf4_nvram.h)
	volatile uint32_t done[2];	// the ask the game has acted on
	volatile uint32_t in[2];	// the card in each reader, 1 up; 0 none
	volatile uint32_t state[2];	// of each reader: VF4_STAYS, VF4_COMES
	uint32_t own;			// 1: the game keeps the block in a file of its own, and nothing is saved here
	volatile uint16_t online_ask;	// another each time the online line is chosen
	volatile uint8_t online_done;
	volatile uint8_t online;	// the game's: VF4_ONLINE_*
	uint8_t block[SIZE];
	struct vf4_site site[2];	// each player's code for VF.NET's site, while it is good
	char url[64];			// of the site
	struct vf4_site_qr qr[2];	// with each code
};

static struct shared *now;

static struct shared *map(const char *name, int flags)
{
	int fd = open(name, flags | O_RDWR | O_CLOEXEC, 0600);
	if (fd < 0) return NULL;
	struct stat st;
	void *p = MAP_FAILED;
	// one left by a main from before the site's has no more than the block
	if ((!(flags & O_CREAT) || !ftruncate(fd, sizeof(struct shared))) && !fstat(fd, &st) && st.st_size >= (off_t)offsetof(struct shared, site))
		p = mmap(NULL, sizeof(struct shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	return (p == MAP_FAILED) ? NULL : (struct shared *)p;
}

// the block as the game left it, with its seq; 0 while it is being written
static int copy(struct shared *s, uint8_t *buf, uint32_t *seq)
{
	*seq = s->seq;
	__sync_synchronize();
	if (*seq & 1) return 0;
	memcpy(buf, s->block, SIZE);
	__sync_synchronize();
	return s->seq == *seq;
}

int vf4_nvram_size()
{
	return strcasecmp(user_io_get_core_name(), ALONE) ? 0 : SIZE;
}

// at the start: buf is the .nvm, or zeros. 1: the game had changes that were not saved when the core before was left;
// buf has them now, to be saved
int vf4_nvram_put(uint8_t *buf)
{
	int newer = 0;
	uint32_t seq;
	struct shared *old = map(NAME, 0);
	if (old)
	{
		if (!memcmp(old->magic, "VF4NVRM1", 8) && old->size == SIZE && old->saved != old->seq) newer = copy(old, buf, &seq);
		munmap(old, sizeof(*old));
	}

	unlink(NAME ".new");
	now = map(NAME ".new", O_CREAT | O_EXCL);
	if (!now) return newer;
	memcpy(now->block, buf, SIZE);
	now->size = SIZE;
	now->pid = getpid();
	memcpy(now->magic, "VF4NVRM1", 8);
	rename(NAME ".new", NAME);
	return newer;
}

// Collection loads the core without an .mra, so there is no .nvm: the game has nvram.bin in its data folder
void vf4_nvram_collection()
{
	if (strcasecmp(user_io_get_core_name(), COLLECTION)) return;
	unlink(NAME ".new");
	now = map(NAME ".new", O_CREAT | O_EXCL);
	if (!now) return;
	now->size = SIZE;
	now->own = 1;
	now->pid = getpid();
	memcpy(now->magic, "VF4NVRM1", 8);
	rename(NAME ".new", NAME);
}

int vf4_nvram_changed()
{
	return now && !now->own && now->saved != now->seq && !(now->seq & 1);
}

static uint32_t taken;
int vf4_nvram_get(uint8_t *buf)
{
	return now && copy(now, buf, &taken);
}

void vf4_nvram_saved()
{
	if (now) now->saved = taken;
}

int vf4_nvram_running()
{
	return now && (vf4_nvram_size() || (now->own && !strcasecmp(user_io_get_core_name(), COLLECTION)));
}

int vf4_card_in(int player)
{
	return now->in[player];
}

int vf4_card_state(int player)
{
	return now->state[player];
}

struct vf4_site vf4_site_of(int player)
{
	struct vf4_site s;
	memcpy(&s, &now->site[player], sizeof(s));
	s.code[sizeof(s.code) - 1] = 0;
	return s;
}

struct vf4_site_qr vf4_site_qr_of(int player)
{
	struct vf4_site_qr q;
	memcpy(&q, &now->qr[player], sizeof(q));
	if (q.side > 37) q.side = 0;
	return q;
}

const char *vf4_site_url()
{
	static char s[sizeof(now->url)];
	memcpy(s, now->url, sizeof(s));
	s[sizeof(s) - 1] = 0;
	return strpbrk(s, ",;") ? "" : s;	// these end a field of the configuration string
}

int vf4_card_asked(int player)
{
	return now->ask[player] != now->done[player];
}

int vf4_online()
{
	return now->online;
}

void vf4_online_choose()
{
	now->online_ask++;
}

uint32_t vf4_nvram_seq()
{
	return now->seq;
}

void vf4_card_ask(int player, int what)
{
	now->ask[player] = (((now->ask[player] >> 8) + 1) << 8) | what;
}
