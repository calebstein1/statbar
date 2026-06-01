#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <machine/apmvar.h>
#include <sys/ioctl.h>
#include <sys/time.h>

#include "statbar.h"

static int fd;
static volatile sig_atomic_t should_quit = 0;

int
init_battery(void)
{
	fd = open("/dev/apm", O_RDONLY);
	if (fd < 0)
	{
		perror("open");

		return -1;
	}

	return 0;
}

static void
get_battery(int pipe_fd)
{
	struct apm_power_info pinfo;
	char *pstate;

	if (ioctl(fd, APM_IOC_GETPOWER, &pinfo) < 0)
	{
		perror("ioctl");

		return;
	}

	if (pinfo.ac_state == APM_AC_ON)
		pstate = BATTAC;
	else if (pinfo.battery_state == APM_BATT_LOW)
		pstate = BATTMID;
	else if (pinfo.battery_state == APM_BATT_CRITICAL)
		pstate = BATTLOW;
	else if (pinfo.ac_state == APM_AC_UNKNOWN || pinfo.battery_state == APM_BATT_UNKNOWN)
		pstate = UNKNOWN;
	else
		pstate = BATT;

	(void)dprintf(pipe_fd, "%s  %3d%%", pstate, pinfo.battery_life);
}

static void
signal_handler(int sig)
{
	if (sig == SIGTERM || sig == SIGINT) should_quit = 1;
}

pid_t
start_privileged_battery_process(int *pipe_fd, const struct timespec *timeout, char *prname)
{
	pid_t pid;
	int batt_pipe[2];

	if (pipe(batt_pipe) == -1)
	{
		perror("pipe");

		return -1;
	}
	*pipe_fd = batt_pipe[0];

	pid = fork();
	if (pid)
	{
		if (pid == -1) (void)close(batt_pipe[0]);
		(void)close(batt_pipe[1]);

		return pid;
	}

	if (init_battery() == -1) _exit(-1);
	(void)close(batt_pipe[0]);
	(void)strcpy(prname, "sb-batt");
	(void)puts("Battery process started");

	(void)signal(SIGTERM, signal_handler);
	(void)signal(SIGINT, signal_handler);
	(void)signal(SIGUSR1, signal_handler);

	while(!should_quit)
	{
		get_battery(batt_pipe[1]);
		(void)nanosleep(timeout, NULL);

		if (getppid() == 1) break;
	}
	(void)puts("Closing battery process");
	(void)close(batt_pipe[1]);

	_exit(0);
}

