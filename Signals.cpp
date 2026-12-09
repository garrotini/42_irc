#include "Signals.hpp"

static volatile sig_atomic_t g_stop = 0;

static void handleStop(int sig)
{
	(void)sig;
	g_stop = 1;
}

void setupSignals()
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sa.sa_handler = handleStop;
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGQUIT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);

	sa.sa_handler = SIG_IGN;
	sigaction(SIGPIPE, &sa, NULL);
}

bool stopRequested()
{
	return g_stop != 0;
}
