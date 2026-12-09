#ifndef SIGNALS_HPP
#define SIGNALS_HPP

#include <cerrno>
#include <csignal>
#include <cstring>

void setupSignals();
bool stopRequested();

#endif
