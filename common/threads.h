#pragma once

#include "ipc.h"

using Prepare = std::function<std::string(const std::string&)>;

// The producer reads worker output and prepares records. The consumer owns
// downstream I/O. The calling thread continues supervising the child process.
void run_pair(const std::string& module, int input, const Prepare& prepare,
              const Handler& consume, const std::function<void()>& service,
              const std::function<void()>& supervise);
