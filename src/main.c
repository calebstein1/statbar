#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "statbar.h"

#define NFDS 7

static volatile sig_atomic_t should_quit = 0;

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
	int output_fd;
	int clock_fd;
	int batt_fd;
	int vol_fd;
	int timer_fd;
	int timerval_fd;
	int network_fd;
	int mail_fd;
	pid_t fifo_pid;
	pid_t clock_pid;
	pid_t batt_pid;
	pid_t vol_pid;
	pid_t timer_pid;
	pid_t network_pid;
	pid_t mail_pid;
	unsigned char cmd;
	struct pollfd pfd[NFDS];
	struct pollfd *cmd_pfd = &pfd[0];
	struct pollfd *clock_pfd = &pfd[1];
	struct pollfd *batt_pfd = &pfd[2];
	struct pollfd *vol_pfd = &pfd[3];
	struct pollfd *timer_pfd = &pfd[4];
	struct pollfd *network_pfd = &pfd[5];
	struct pollfd *mail_pfd = &pfd[6];
	char clock_string[CLOCK_STRING_SIZE + 1];
	char battery_string[BATTERY_STRING_SIZE + 1];
	char volume_string[VOLUME_STRING_SIZE + 1];
	char timer_string[TIMER_STRING_SIZE + 1];
	char network_string[NETWORK_STRING_SIZE + 1];
	char mail_string[MAIL_STRING_SIZE + 1];
	int renormalize_clock = 0;
	int reload_mail = 0;
	int reload_battery = 0;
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
	timerval_fd = open_timer();
	if (timerval_fd == -1)
	{
		(void)puts("Failed to open timer FIFO");

		return -1;
	}

	clock_pid = start_clock_process(&clock_fd);
	batt_pid = start_privileged_battery_process(&batt_fd);
	vol_pid = start_volume_process(&vol_fd);
	timer_pid = start_timer_process(&timer_fd, timerval_fd);
	network_pid = start_network_process(&network_fd);
	mail_pid = start_mail_process(&mail_fd);

	cmd_pfd->fd = open_command_interface();
	cmd_pfd->events = POLLIN;
	if (clock_pid > 0)
	{
		clock_pfd->fd = clock_fd;
		clock_pfd->events = POLLIN;
	}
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
	if (mail_pid > 0)
	{
		mail_pfd->fd = mail_fd;
		mail_pfd->events = POLLIN;
	}

	fifo_pid = start_fifo_assistant();
	if (pledge("stdio proc", NULL) == -1)
	{
		perror("pledge");

		goto cleanup;
	}
	while (!should_quit)
	{
		if (poll(pfd, NFDS, INFTIM) > 0)
		{
			if (cmd_pfd->revents & POLLIN)
			{
				(void)read(cmd_pfd->fd, &cmd, 1);
				(void)printf("Got command 0x%02x: ", cmd);
				switch (cmd)
				{
					case 0x02:
						(void)puts("renormalizing clock interval");
						renormalize_clock = 1;
						break;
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
			if (clock_pfd->revents & POLLIN)
			{
				n = read(clock_pfd->fd, clock_string, CLOCK_STRING_SIZE);
				if (n > 0) clock_string[n] = '\0';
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
			if (mail_pfd->revents & POLLIN)
			{
				n = read(mail_pfd->fd, mail_string, MAIL_STRING_SIZE);
				if (n > 0) mail_string[n] = '\0';
			}
		}

		if (renormalize_clock)
		{
			renormalize_clock = 0;
			(void)kill(clock_pid, SIGUSR1);
		}

		/* Mail */
		if (reload_mail)
		{
			reload_mail = 0;
			(void)kill(mail_pid, SIGUSR1);
		}

		if (reload_battery)
		{
			reload_battery = 0;
			(void)kill(batt_pid, SIGUSR1);
		}

		(void)dprintf(output_fd, "%s | %s | %s | %s | %s%s\n",
			clock_string,
			battery_string,
			volume_string,
			timer_string,
			network_string,
			mail_string);
	}

cleanup:
	(void)puts("Closing statbar");
	if (clock_pid > 0) (void)kill(clock_pid, SIGTERM);
	if (batt_pid > 0) (void)kill(batt_pid, SIGTERM); 
	if (vol_pid > 0) (void)kill(vol_pid, SIGTERM);
	if (timer_pid > 0) (void)kill(timer_pid, SIGTERM);
	if (network_pid > 0) (void)kill(network_pid, SIGTERM);
	if (mail_pid > 0) (void)kill(mail_pid, SIGTERM);
	if (fifo_pid > 0) (void)kill(fifo_pid, SIGTERM);
	close_fifos(0);

	return 0;
}

