#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "statbar.h"

#define NFDS 5

enum clocks_e
{
	CLOCK_CLOCK,
	CLOCKS_COUNT
};

static volatile sig_atomic_t should_quit = 0;
static int reload_mail = 0;
static int reload_battery = 0;

void
sig_handler(int sig)
{
	int saved_errno = errno;

	switch (sig)
	{
		case SIGTERM:
		case SIGINT:
			should_quit = 1;
			break;
		case SIGCHLD:
			while (waitpid(-1, NULL, WNOHANG) > 0);
			break;
	}
	errno = saved_errno;
}

void
install_signal_handlers(void)
{
	struct sigaction sa;

	sa.sa_handler = sig_handler;
	sa.sa_flags = 0;
	(void)sigemptyset(&sa.sa_mask);

	if (sigaction(SIGTERM, &sa, NULL) == -1) perror("sigaction");
	if (sigaction(SIGINT, &sa, NULL) == -1) perror("sigaction");
	if (sigaction(SIGCHLD, &sa, NULL) == -1) perror("sigaction");
}

int
main(void)
{
	bool dirty = true;
	int output_fd;
	int batt_fd;
	int vol_fd;
	int timer_fd;
	int timerval_fd;
	int network_fd;
	pid_t batt_pid;
	pid_t vol_pid;
	pid_t timer_pid;
	pid_t network_pid;
	unsigned char cmd;
	bool network_open = false;
	struct timespec now;
	struct timespec clocks[CLOCKS_COUNT];
	struct timespec *next_event;
	struct timespec next_interval;
	struct timespec clock_interval = { .tv_sec = 60 };
	struct timespec battery_interval = { .tv_sec = 10 };
	struct pollfd pfd[NFDS];
	struct pollfd *cmd_pfd = &pfd[0];
	struct pollfd *batt_pfd = &pfd[1];
	struct pollfd *vol_pfd = &pfd[2];
	struct pollfd *timer_pfd = &pfd[3];
	struct pollfd *network_pfd = &pfd[4];
	char battery_string[BATTERY_STRING_SIZE];
	char volume_string[VOLUME_STRING_SIZE];
	char timer_string[TIMER_STRING_SIZE];
	char network_string[NETWORK_STRING_SIZE];
	int i;
	ssize_t n;

	(void)setvbuf(stdout, NULL, _IOLBF, 0);
	(void)puts("Welcome to statbar");
	output_fd = open_output();
	if (output_fd == -1)
	{
		(void)puts("Failed to open output FIFO");

		return -1;
	}
	install_signal_handlers();

	/* Init components */
	(void)puts("Reading config...");
	read_config();
	(void)clock_gettime(CLOCK_BOOTTIME, &now);
	normalize_clock_interval(&now, &clocks[CLOCK_CLOCK]);
	timerval_fd = open_timer();
	if (timer_fd == -1)
	{
		(void)puts("Failed to open timer FIFO");

		return -1;
	}

	get_clock();
	batt_pid = start_privileged_battery_process(&batt_fd, &battery_interval);
	vol_pid = start_volume_process(&vol_fd);
	timer_pid = start_timer_process(&timer_fd, timerval_fd);
	network_pid = start_network_process(&network_fd);

	cmd_pfd->fd = open_command_interface();
	cmd_pfd->events = POLLIN;
	if (batt_pid > 0)
	{
		batt_pfd->fd = batt_fd;
		batt_pfd->events = POLLIN;
	}
	if (vol_pid > 0)
	{
		vol_pfd->fd = vol_fd;
		vol_pfd->events = POLLIN;
	}
	if (timer_pid > 0)
	{
		timer_pfd->fd = timer_fd;
		timer_pfd->events = POLLIN;
	}
	if (network_pid > 0)
	{
		network_pfd->fd = network_fd;
		network_pfd->events = POLLIN;
	}
	get_mail();

	if (pledge("stdio rpath cpath proc", NULL) == -1)
	{
		perror("pledge");

		goto cleanup;
	}
	while (!should_quit)
	{
		(void)clock_gettime(CLOCK_BOOTTIME, &now);
		next_event = NULL;
		for (i = 0; i < CLOCKS_COUNT; i++)
		{
			if (next_event == NULL)
			{
				next_event = &clocks[i];
			}
			else
			{
				if (timespeccmp(next_event, &clocks[i], >))
					next_event = &clocks[i];
			}
		}
		if (timespeccmp(&now, next_event, >=))
		{
			next_interval.tv_sec = 0;
			next_interval.tv_nsec = 0;
		}
		else
		{
			timespecsub(next_event, &now, &next_interval);
		}

		if (ppoll(pfd, NFDS, &next_interval, NULL) > 0)
		{
			if (cmd_pfd->revents & POLLIN)
			{
				(void)read(cmd_pfd->fd, &cmd, 1);
				(void)printf("Got command 0x%02x: ", cmd);
				switch (cmd)
				{
					case 0x03:
						(void)puts("reloading mail");
						reload_mail = 1;
						break;
					case 0x04:
						(void)puts("reloading battery");
						reload_battery = 1;
						break;
				}
			}
			if (batt_pfd->revents & POLLIN)
			{
				n = read(batt_pfd->fd, battery_string, BATTERY_STRING_SIZE);
				if (n > 0) battery_string[n] = '\0';
			}
			if (vol_pfd->revents & POLLIN)
			{
				n = read(vol_pfd->fd, volume_string, VOLUME_STRING_SIZE);
				if (n > 0) volume_string[n] = '\0';
			}
			if (timer_pfd->revents & POLLIN)
			{
				n = read(timer_pfd->fd, timer_string, TIMER_STRING_SIZE);
				if (n > 0) timer_string[n] = '\0';
			}
			if (network_pfd->revents & POLLIN)
			{
				n = read(network_pfd->fd, network_string, NETWORK_STRING_SIZE);
				if (n > 0) network_string[n] = '\0';
			}

			dirty = true;
		}
		(void)clock_gettime(CLOCK_BOOTTIME, &now);

		/* Mail */
		if (reload_mail)
		{
			reload_mail = 0;
			get_mail();
			dirty = true;
		}

		/* Clock */
		if (timespeccmp(&now, &clocks[CLOCK_CLOCK], >=))
		{
			get_clock();
			dirty = true;
			while (timespeccmp(&now, &clocks[CLOCK_CLOCK], >=))
				timespecadd(&clocks[CLOCK_CLOCK], &clock_interval, &clocks[CLOCK_CLOCK]);
		}

		/* Battery */
		if (reload_battery)
		{
			reload_battery = 0;
			(void)kill(batt_pid, SIGUSR1);
		}

		if (dirty)
		{
			(void)dprintf(output_fd, "%s | %s | %s | %s | %s%s\n",
				clock_string,
				battery_string,
				volume_string,
				timer_string,
				network_string,
				mail_string);
			dirty = false;
		}
	}

cleanup:
	(void)puts("Closing statbar");
	if (batt_pid > 0) (void)kill(batt_pid, SIGTERM); 
	if (vol_pid > 0) (void)kill(vol_pid, SIGTERM);
	if (timer_pid > 0) (void)kill(timer_pid, SIGTERM);
	if (network_pid > 0) (void)kill(network_pid, SIGTERM);
	close_mail(); 
	close_fifos();

	return 0;
}

