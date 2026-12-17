#pragma once
#include "threads.h"
#include "signals.h"
#include "ipc.h"

// Without a handler the worker runs the original standalone M1 demonstration.
int run_worker(const std::string& module, const std::string& worker,
               const Prepare& prepare = {}, const Handler& handle = {}, Channels* source = nullptr,
               const std::function<void()>& service = {});
int run_stage(int argc, char** argv, const std::function<int(bool)>& stage, int special = 0);
