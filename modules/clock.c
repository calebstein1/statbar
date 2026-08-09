#include <stdlib.h>
#include <time.h>

#include <signal.h>

#include "statbar.h"

static volatile sig_atomic_t should_quit = 0;
static volatile sig_atomic_t renormalize = 0;

static void
get_clock(char *clock_string)
{
	time_t current_time;
	struct tm loc_time;

	current_time = time(NULL);
	if (localtime_r(&current_time, &loc_time) == NULL)
	{
		perror("localtime_r");

		return;
	}
	(void)strftime(clock_string, CLOCK_STRING_SIZE, "%F %l:%M %p", &loc_time);
}

static void
normalize_clock_interval(struct timespec *next)
{
	time_t current_time;
	struct tm loc_time;

	current_time = time(NULL);
	if (localtime_r(&current_time, &loc_time) == NULL)
	{
		next->tv_sec = 60;
		next->tv_nsec = 0;

		return;
	}
	next->tv_sec = 60 - loc_time.tm_sec;
	next->tv_nsec = 0;
}

static void
signal_handler(int sig)
{
	if (sig == SIGTERM || sig == SIGINT) should_quit = 1;
	if (sig == SIGUSR1) renormalize = 1;
}

pid_t
start_clock_process(int *pipe_fd)
{
	pid_t pid;
	int clock_pipe[2];
	struct timespec interval;
	char clock_string[CLOCK_STRING_SIZE + 1];

	if (pipe(clock_pipe) == -1)
	{
		perror("pipe");

		return -1;
	}
	*pipe_fd = clock_pipe[0];

	pid = fork();
	if (pid)
	{
		if (pid == -1) (void)close(clock_pipe[0]);
		(void)close(clock_pipe[1]);

		return pid;
	}

	(void)close(clock_pipe[0]);
	setproctitle("clock");
	(void)puts("Clock process started");

	(void)signal(SIGTERM, signal_handler);
	(void)signal(SIGINT, signal_handler);
	(void)signal(SIGUSR1, signal_handler);

	if (pledge("stdio", NULL) == -1)
	{
		perror("pledge");
		(void)close(clock_pipe[0]);
		(void)close(clock_pipe[1]);

		_exit(1);
	}

	normalize_clock_interval(&interval);

	while (!should_quit)
	{
		if (renormalize)
		{
			normalize_clock_interval(&interval);
			renormalize = 0;
		}
		get_clock(clock_string);
		(void)dprintf(clock_pipe[1], "%s", clock_string);

		(void)nanosleep(&interval, NULL);
		interval.tv_sec = 60;
		interval.tv_nsec = 0;

		if (getppid() == 1) break;
	}
	(void)puts("Closing clock process");
	(void)close(clock_pipe[1]);

	_exit(0);
}

