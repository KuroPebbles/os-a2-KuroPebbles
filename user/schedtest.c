// Scratch checks for getpinfo + MLFQ (run with CPUS=1). Not part of the spec.
#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/pinfo.h"
#include "user/user.h"

#define MAXP 64
static struct pinfo tab[MAXP];
static int fails = 0;

static void
check(int ok, char *what)
{
  printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    fails++;
}

static int
me(struct pinfo *out)
{
  int n = getpinfo(tab, MAXP), pid = getpid();
  for (int i = 0; i < n; i++)
    if (tab[i].pid == pid) {
      *out = tab[i];
      return 1;
    }
  return 0;
}

static void
spin(int nticks)
{
  int t0 = uptime();
  volatile int x = 0;
  while (uptime() - t0 < nticks)
    x++;
}

int
main(int argc, char *argv[])
{
  struct pinfo a, b;

  int n = getpinfo(tab, MAXP);
  check(n >= 3, "getpinfo sees init, sh, me");
  check(getpinfo(tab, -1) == -1, "max < 0 -> -1");
  check(getpinfo(tab, 0) == 0, "max == 0 -> 0");
  check(getpinfo(tab, 1) == 1, "stops after max");
  check(getpinfo((struct pinfo *)0xffffffffff000L, MAXP) == -1, "bad buf -> -1");
  check(me(&a) && strcmp(a.name, "schedtest") == 0, "finds itself by name");

  // Align just after a boost so the demotion check isn't interrupted by one.
  while (uptime() % 64 != 1)
    ;
  me(&a);
  int t0 = uptime();
  spin(30);
  int el = uptime() - t0;
  me(&b);
  printf("spin %d ticks: runticks +%d nsched +%d level %d -> %d\n", el,
         b.runticks - a.runticks, b.nsched - a.nsched, a.level, b.level);
  check(b.runticks - a.runticks >= el - 2, "charged ~every tick while alone");
  check(b.nsched > a.nsched, "nsched grows");
  check(b.level == 3, "hog demoted to level 3 within 30 ticks");
  check(b.ctime <= t0, "ctime in the past");

  // child counters start fresh
  int pfd[2];
  pipe(pfd);
  int pid = fork();
  if (pid == 0) {
    struct pinfo c;
    me(&c);
    int ok = c.runticks <= 1 && c.nsched <= 2 && c.level == 0;
    write(pfd[1], &ok, sizeof(ok));
    exit(0);
  }
  int ok = 0;
  read(pfd[0], &ok, sizeof(ok));
  wait(0);
  check(ok, "child starts with fresh counters at level 0");

  // boost: after crossing a multiple of 64, a spinner is back near the top.
  while (uptime() % 64 != 63)
    ;
  while (uptime() % 64 != 0)
    ;
  me(&a);
  printf("right after boost: level %d\n", a.level);
  check(a.level <= 1, "boost moved us back up");

  // fairness / no starvation: 4 hogs for ~200 ticks, all make progress.
  int kids[4];
  for (int i = 0; i < 4; i++) {
    if ((kids[i] = fork()) == 0) {
      spin(200);
      exit(0);
    }
  }
  pause(100);
  n = getpinfo(tab, MAXP);
  int minrt = 1 << 30, maxrt = 0;
  for (int i = 0; i < n; i++)
    for (int k = 0; k < 4; k++)
      if (tab[i].pid == kids[k]) {
        printf("  hog pid %d level %d runticks %d nsched %d\n", tab[i].pid,
               tab[i].level, tab[i].runticks, tab[i].nsched);
        if (tab[i].runticks < minrt) minrt = tab[i].runticks;
        if (tab[i].runticks > maxrt) maxrt = tab[i].runticks;
      }
  check(minrt > 5, "every hog got CPU time (no starvation)");
  check(maxrt < 3 * minrt + 10, "hogs share roughly fairly");
  for (int i = 0; i < 4; i++)
    wait(0);

  printf(fails ? "schedtest: FAILED %d\n" : "schedtest: ALL OK\n", fails);
  exit(fails != 0);
}
