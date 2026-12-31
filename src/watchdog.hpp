#pragma once
#include "runtime.hpp"

// =============================================================================
//  watchdog - detects a stalled GUI / aim thread and writes a Stack Trace
//             (when available) to watchdog.log
//             (helps diagnose where the process froze after a hang).
// =============================================================================
void watchdogMain(Runtime* rt);
