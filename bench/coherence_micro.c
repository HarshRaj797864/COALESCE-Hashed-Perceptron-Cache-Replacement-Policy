// Sharing patterns with hand-known coherence counts, run as a real 4-thread program. Usage: coherence_micro CASE ROUNDS
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef NT
#define NT 4
#endif
#ifndef ACT0
#define ACT0 0
#endif
#if ACT0 < 0 || ACT0 + 4 > NT
#error "the acting threads ACT0 .. ACT0 + 3 must lie in 0 .. NT - 1"
#endif
#define LINE 64
#define WPL (LINE / sizeof(uint64_t))
#define RING_LINES 64
#define FLUSH_LINES 256
#define SWEEP_LINES 2048
#define W_STEP 100000
#define W_BULK 200000
#define W_TAIL 400000

#ifdef M5OPS
static inline void m5_reset_stats(void) { __asm__ volatile(".byte 0x0f, 0x04\n\t.word 0x40" : : "D"(0), "S"(0) : "memory"); }
static inline void m5_dump_stats(void) { __asm__ volatile(".byte 0x0f, 0x04\n\t.word 0x41" : : "D"(0), "S"(0) : "memory"); }
#else
static inline void m5_reset_stats(void) {}
static inline void m5_dump_stats(void) {}
#endif

enum op { NONE, LD, ST, RMW, LOCK, FLUSH, SWEEP };

struct line { volatile uint64_t v; char pad[LINE - sizeof(uint64_t)]; } __attribute__((aligned(LINE)));

static struct line start_mark[NT], end_mark[NT], sink[NT];
static struct line *X;
static uint64_t *ring[NT];
static volatile uint64_t *flushbuf[NT], *sweepbuf[NT];
static long ROUNDS;
static const char *CASE;
static pthread_barrier_t start;
#ifdef BARRIER_STEPS
static pthread_barrier_t step_barrier;
#define STEP_WAIT(t, w) (pthread_barrier_wait(&step_barrier), (uint64_t)0)
#else
#define STEP_WAIT(t, w) chase((t), (w))
#endif

struct step { enum op op[4]; enum op all; enum op last; long wait; };

static int schedule(const char *c, struct step *s)
{
#define S(a, b, cc, d, w) (s[n].op[0] = a, s[n].op[1] = b, s[n].op[2] = cc, s[n].op[3] = d, s[n].all = NONE, s[n].last = NONE, s[n].wait = w, n++)
#define SALL(o, w) (S(NONE, NONE, NONE, NONE, w), s[n - 1].all = o)
#define SLAST(o, w) (S(NONE, NONE, NONE, NONE, w), s[n - 1].last = o)
  int n = 0;
  if (!strcmp(c, "pp_lock")) { S(LOCK, NONE, NONE, NONE, W_STEP); S(NONE, LOCK, NONE, NONE, W_STEP); S(LOCK, NONE, NONE, NONE, W_STEP); S(NONE, LOCK, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "pp_store")) { S(ST, NONE, NONE, NONE, W_STEP); S(NONE, ST, NONE, NONE, W_STEP); S(ST, NONE, NONE, NONE, W_STEP); S(NONE, ST, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "pp_rmw")) { S(RMW, NONE, NONE, NONE, W_STEP); S(NONE, RMW, NONE, NONE, W_STEP); S(RMW, NONE, NONE, NONE, W_STEP); S(NONE, RMW, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "readers")) { S(LD, NONE, NONE, NONE, W_STEP); S(NONE, LD, NONE, NONE, W_STEP); S(NONE, NONE, LD, NONE, W_STEP); S(NONE, NONE, NONE, ST, W_STEP); }
  else if (!strcmp(c, "upgrade")) { S(LD, NONE, NONE, NONE, W_STEP); S(NONE, LD, NONE, NONE, W_STEP); S(ST, NONE, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "ctl")) { S(LD, NONE, NONE, NONE, W_STEP); S(NONE, NONE, NONE, NONE, W_BULK); S(NONE, ST, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "priv_E")) { S(LD, NONE, NONE, NONE, W_STEP); S(FLUSH, FLUSH, FLUSH, FLUSH, W_BULK); S(NONE, ST, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "priv_S")) { S(LD, NONE, NONE, NONE, W_STEP); S(NONE, NONE, LD, NONE, W_STEP); S(FLUSH, FLUSH, FLUSH, FLUSH, W_BULK); S(NONE, ST, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "llc_out")) { S(LD, NONE, NONE, NONE, W_STEP); S(NONE, SWEEP, SWEEP, SWEEP, W_BULK); S(NONE, ST, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "offchip")) { S(LD, NONE, NONE, NONE, W_STEP); S(SWEEP, SWEEP, SWEEP, SWEEP, W_BULK); S(NONE, ST, NONE, NONE, W_STEP); }
  else if (!strcmp(c, "s16")) { SALL(LD, W_STEP); SLAST(ST, W_STEP); }
  else return -1;
  return n;
#undef S
#undef SALL
#undef SLAST
}

static uint64_t chase(int t, long n)
{
  uint64_t i = 0, *r = ring[t];
  for (long k = 0; k < n; k++)
    i = r[i * WPL];
  return i;
}

static uint64_t reads(volatile uint64_t *buf, long lines)
{
  uint64_t s = 0;
  for (long k = 0; k < lines; k++)
    s += buf[k * WPL];
  return s;
}

static void *worker(void *arg)
{
  const int t = (int)(intptr_t)arg;
  struct step st[8];
  const int ns = schedule(CASE, st);
  uint64_t acc = 0;
  ring[t] = aligned_alloc(4096, (size_t)RING_LINES * LINE);
  for (long k = 0; k < RING_LINES; k++)
    ring[t][k * WPL] = (uint64_t)((k * 29 + 1) % RING_LINES);
  flushbuf[t] = aligned_alloc(4096, (size_t)FLUSH_LINES * LINE);
  sweepbuf[t] = aligned_alloc(4096, (size_t)SWEEP_LINES * LINE);
  memset((void *)flushbuf[t], 1, (size_t)FLUSH_LINES * LINE);
  memset((void *)sweepbuf[t], 1, (size_t)SWEEP_LINES * LINE);
  pthread_barrier_wait(&start);

  start_mark[t].v = 1;
  if (t == 0)
    m5_reset_stats();
  acc += chase(t, W_STEP);
  for (long j = 0; j < ROUNDS; j++) {
    const int a = t - ACT0;
    const int role = (a >= 0 && a < 4) ? (int)((a - j % 4 + 4) % 4) : -1;
    volatile uint64_t *x = &X[j].v;
    for (int s = 0; s < ns; s++) {
      enum op o = role >= 0 ? st[s].op[role] : NONE;
      if (st[s].all != NONE)
        o = st[s].all;
      if (st[s].last != NONE && t == NT - 1)
        o = st[s].last;
      switch (o) {
      case LD: acc += *x; break;
      case ST: *x = (uint64_t)j; break;
      case RMW: __asm__ volatile("addq $1, %0" : "+m"(*x)); break;
      case LOCK: __atomic_fetch_add(x, 1, __ATOMIC_SEQ_CST); break;
      case FLUSH: acc += reads(flushbuf[t], FLUSH_LINES); break;
      case SWEEP: acc += reads(sweepbuf[t], SWEEP_LINES); break;
      case NONE: break;
      }
      acc += STEP_WAIT(t, st[s].wait);
    }
  }
  end_mark[t].v = 1;
  if (t == 0)
    m5_dump_stats();
  acc += chase(t, W_TAIL);
  sink[t].v = acc;
  return NULL;
}

int main(int argc, char **argv)
{
  if (argc != 3) {
    fprintf(stderr, "usage: %s CASE ROUNDS\n", argv[0]);
    return 2;
  }
  CASE = argv[1];
  ROUNDS = atol(argv[2]);
  struct step tmp[8];
  if (schedule(CASE, tmp) < 0) {
    fprintf(stderr, "unknown case %s\n", CASE);
    return 2;
  }
  X = aligned_alloc(4096, 4096 * (size_t)(ROUNDS / 64 + 1));
  printf("start_mark %p end_mark %p X %p case %s rounds %ld threads %d actors %d\n", (void *)start_mark, (void *)end_mark, (void *)X, CASE, ROUNDS, NT, ACT0);
  fflush(stdout);
  pthread_barrier_init(&start, NULL, NT);
#ifdef BARRIER_STEPS
  pthread_barrier_init(&step_barrier, NULL, NT);
#endif
  pthread_t th[NT];
  for (int t = 1; t < NT; t++)
    pthread_create(&th[t], NULL, worker, (void *)(intptr_t)t);
  worker((void *)0);
  for (int t = 1; t < NT; t++)
    pthread_join(th[t], NULL);
  uint64_t s = 0;
  for (int t = 0; t < NT; t++)
    s += sink[t].v;
  printf("done %llu\n", (unsigned long long)s);
  return 0;
}
