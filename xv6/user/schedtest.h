// Each child configures itself before the parent opens the start gate.
// The trace fits in one pipe so recording never needs to wait for space.
#define SAMPLES 6

static void
fail(void)
{
  printf("scheduling test FAIL\n");
  exit(1);
}

static void
trace(int children, int (*configure)(int), char *events)
{
  int ready[2], gate[2], log[2];
  if (pipe(ready) || pipe(gate) || pipe(log))
    fail();

  for (int i = 0; i < children; i++) {
    int pid = fork();
    if (pid < 0)
      fail();
    if (pid == 0) {
      close(ready[0]);
      close(gate[1]);
      char mark = 'A' + i;
      char token = configure(i) ? 'E' : 'R';
      if (write(ready[1], &token, 1) != 1 || token == 'E')
        exit(1);
      close(ready[1]);
      // EOF releases all workers together.
      if (read(gate[0], &token, 1) != 0)
        exit(1);
      uint64 start = getruntime();
      for (int j = 0; j < SAMPLES; j++) {
        while (getruntime() - start < j)
          for (volatile int k = 0; k < 10000; k++)
            ;
        if (write(log[1], &mark, 1) != 1)
          exit(1);
      }
      while (getruntime() - start < SAMPLES)
        ;
      exit(0);
    }
  }
  close(ready[1]);
  close(log[1]);
  char token;
  for (int i = 0; i < children; i++)
    if (read(ready[0], &token, 1) != 1 || token != 'R')
      fail();
  // Let the last ready worker block and release near a fresh timer tick.
  pause(2);
  close(gate[1]);
  for (int i = 0; i < children; i++) {
    int status;
    if (wait(&status) < 0 || status != 0)
      fail();
  }
  int n = children * SAMPLES;
  if (read(log[0], events, n) != n)
    fail();
  events[n] = 0;
  printf("tick trace %s\n", events);
  for (int i = 0; i < children; i++) {
    int count = 0;
    for (int j = 0; j < n; j++)
      if (events[j] == 'A' + i)
        count++;
    if (count != SAMPLES)
      fail();
  }
}
