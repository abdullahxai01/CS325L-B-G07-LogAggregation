#include "kernel/types.h"
#include "user/user.h"
#include "schedtest.h"

static int
configure(int i)
{
  return setlogquantum(1) || setlogpriority(i == 0 ? 0 : 10) ||
         setlogpriority(-1) != -1 || setlogpriority(11) != -1;
}

int
main(int argc, char **argv)
{
  char events[3 * SAMPLES + 1];
  printf("A priority 0, B and C priority 10\n");
  trace(3, configure, events);
  if (argc == 2 && strcmp(argv[1], "single") == 0 &&
      strcmp(events, "BCBCBCBCBCBCAAAAAA") &&
      strcmp(events, "CBCBCBCBCBCBAAAAAA"))
    fail();
  printf("testpriority PASS (rejected -1, 11)\n");
  exit(0);
}
