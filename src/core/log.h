// log.h - append-only text log in the launcher data folder.
#pragma once
#include "rt/rt.h"

void log_open(const char* path);     // rotates the previous log to *.old
void log_write(const char* fmt, ...);
const char* log_path();
