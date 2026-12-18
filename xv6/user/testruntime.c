#include "kernel/types.h"
#include "user/user.h"

int
main(void)
{
  uint64 before = getruntime();
  int start = uptime();
  while (uptime() - start < 5)
    for (volatile int i = 0; i < 100000; i++)
      ;
  uint64 busy = getruntime();
  pause(5);
  uint64 slept = getruntime();
  printf("CPU ticks before=%d busy=%d after pause(5)=%d\n",
         (int)before, (int)busy, (int)slept);

  int pid = fork();
  if (pid == 0) {
    uint64 initial = getruntime();
    printf("child initial=%d\n", (int)initial);
    exit(initial >= slept);
  }
  int status;
  if (pid < 0 || wait(&status) != pid || status != 0 ||
      busy <= before || slept - busy >= 5) {
    printf("testruntime FAIL\n");
    exit(1);
  }
  printf("testruntime PASS\n");
  exit(0);
}
