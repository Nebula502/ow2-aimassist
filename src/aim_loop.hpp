#pragma once
#include <memory>

#include "input.hpp"
#include "runtime.hpp"

// Aim loop (runs on its own thread). Returns 0 on normal exit; otherwise an error code.
int runAimLoop(Runtime& rt, std::unique_ptr<InputBackend> input);
