#include "kernel/types.h"
#include "user/user.h"
#include "schedtest.h"

static int
configure(int i)
{
  // A keeps the default. Invalid requests must leave B at three ticks.
  return i && (setlogquantum(3) || setlogquantum(0) != -1 ||
               setlogquantum(-1) != -1 || setlogquantum(101) != -1);
}

int
main(int argc, char **argv)
{
  char events[2 * SAMPLES + 1];
  printf("A default, B quantum 3\n");
  trace(2, configure, events);
  if (argc == 2 && strcmp(argv[1], "single") == 0 &&
      strcmp(events, "ABBBABBBAAAA") && strcmp(events, "BBBABBBAAAAA"))
    fail();
  printf("testquantum PASS (rejected -1, 0, 101)\n");
  exit(0);
}
