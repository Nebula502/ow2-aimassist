#pragma once
#include <string>

#include "runtime.hpp"

// Runs the offsets CLI commands (CLI mode - also used by the GUI).
// Returns -1 if no CLI command was given (the caller may then start the GUI).
// Otherwise returns the exit code (0 = success; any non-zero = FAIL).
int runOffsetsCli(int argc, wchar_t** argv);

// Output capture (used by the ow2_offsets GUI): buffers everything written to cout.
void verifierBeginCapture();
std::string verifierEndCapture();

// Last verify result published by doVerify() (in-process, read by the GUI HEALTH page).
void setLastVerifyInfo(const VerifyInfo& v);
VerifyInfo getLastVerifyInfo();
