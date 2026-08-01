#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/_time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/time.h>

#include "statbar.h"

static volatile sig_atomic_t should_quit = 0;

static void
signal_handler(int sig)
{
	if (sig == SIGTERM || sig == SIGINT) should_quit = 1;
}

pid_t
start_timer_process(int *pipe_fd, int timerval_fd)
{
	pid_t pid;
	int timer_pipe[2];
	struct pollfd pfd;
	int flags;
	ssize_t n;
	char buf[1024];
	char *delim;
	struct timespec init;
	struct timespec start;
	struct timespec cur;
	struct timespec elapsed;
	struct timespec display;
	long min;
	long sec;

	if (pipe(timer_pipe) == -1)
	{
		perror("pipe");

		return -1;
	}
	*pipe_fd = timer_pipe[0];

	pid = fork();
	if (pid)
	{
		if (pid == -1) (void)close(timer_pipe[0]);
		(void)close(timer_pipe[1]);

		return pid;
	}

	flags = fcntl(timerval_fd, F_GETFL, 0);
	(void)fcntl(timerval_fd, F_SETFL, flags | O_NONBLOCK);
	pfd.fd = timerval_fd;
	pfd.events = POLLIN;
	(void)close(timer_pipe[0]);
	setproctitle("timer");
	(void)puts("Timer process started");

	(void)signal(SIGTERM, signal_handler);
	(void)signal(SIGINT, signal_handler);

	if (pledge("stdio", NULL) == -1)
	{
		perror("pledge");
		(void)close(timer_pipe[0]);
		(void)close(timer_pipe[1]);

		_exit(1);
	}

	(void)dprintf(timer_pipe[1], "%s  00:00", TIMER);
	while(!should_quit)
	{
		if (poll(&pfd, 1, INFTIM) > 0)
		{
			(void)memset(buf, '\0', sizeof(buf));
			n = read(pfd.fd, buf, sizeof(buf));

			if (n < 0 && errno == EAGAIN) continue;
		}
		delim = strchr(buf, ':');
		if (delim)
		{
			*delim = '\0';
			delim++;

			min = strtol(buf, NULL, 10) * 60;
			sec = strtol(delim, NULL, 10);
			init.tv_sec = (time_t)(min + sec);
		}
		else
		{
			sec = strtol(buf, NULL, 10);
			init.tv_sec = (time_t)sec;
		}
		init.tv_nsec = 0;

		while(1)
		{
			n = read(pfd.fd, buf, sizeof(buf));

			if (n > 0) continue;
			if (n == 0)
			{
				should_quit = 1;

				break;
			}
			if (n < 0)
			{
				if (errno == EAGAIN) break;

				perror("read");
				should_quit = 1;

				break;
			}
		}

		(void)clock_gettime(CLOCK_MONOTONIC, &start);
		while(!should_quit)
		{
			(void)clock_gettime(CLOCK_MONOTONIC, &cur);
			timespecsub(&cur, &start, &elapsed);
			timespecsub(&init, &elapsed, &display);
			if (display.tv_sec == 0)
			{
				(void)dprintf(timer_pipe[1], "%s  00:00", TIMER);

				break;
			}
			else
			{
				(void)dprintf(timer_pipe[1], "%s  %02jd:%02jd", TIMER,
						(intmax_t)display.tv_sec / 60,
						(intmax_t)display.tv_sec % 60);
			}

			if (poll(&pfd, 1, 1000) > 0) break;
		}

		if (getppid() == 1) break;
	}
	(void)puts("Closing timer process");
	(void)close(timer_pipe[1]);

	_exit(0);
}

