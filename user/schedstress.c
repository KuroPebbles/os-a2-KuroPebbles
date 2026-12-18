// Scratch stress for MLFQ under CPUS=3: lots of fork/sleep/exit + getpinfo.
#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/pinfo.h"
#include "user/user.h"

static struct pinfo tab[64];

int
main(int argc, char *argv[])
{
  int rounds = 30;
  for (int r = 0; r < rounds; r++) {
    for (int i = 0; i < 12; i++) {
      int pid = fork();
      if (pid == 0) {
        volatile int x = 0;
        int kind = (r + i) % 3;
        if (kind == 0) {
          for (int k = 0; k < 2000000; k++) x++;      // CPU hog
        } else if (kind == 1) {
          for (int k = 0; k < 5; k++) pause(1);       // sleeper
        } else {
          if (fork() == 0) { for (int k = 0; k < 300000; k++) x++; exit(0); }
          wait(0);                                    // nested fork
        }
        exit(0);
      }
      if (pid < 0) { printf("fork failed\n"); exit(1); }
    }
    for (int i = 0; i < 4; i++)
      if (getpinfo(tab, 64) < 0) { printf("getpinfo failed\n"); exit(1); }
    for (int i = 0; i < 12; i++)
      if (wait(0) < 0) { printf("lost a child\n"); exit(1); }
  }
  printf("schedstress: OK\n");
  exit(0);
}
