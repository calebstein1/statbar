#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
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

#include <X11/Xlib.h>

#include "statbar.h"

#define MAX_STATBAR_LEN 128

enum clocks_e
{
	CLOCK_CLOCK,
	CPUTEMP_CLOCK,
	FANSPEED_CLOCK,
	WEATHER_CLOCK,
	CLOCKS_COUNT
};

static volatile sig_atomic_t should_quit = 0;
static int reload_config = 0;
static int reload_weather = 0;
static int reload_mail = 0;
static int reload_battery = 0;

bool weather_loc_valid = false;
bool mail_path_valid = false;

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
main(int argc, char *argv[])
{
	Display *display;
	Window root;
	char statbar_text[MAX_STATBAR_LEN];
	bool dirty = true;
	int batt_fd;
	int weather_pipe[2];
	pid_t batt_pid;
	unsigned char cmd;
	struct pollfd *cmd_pfd = NULL;
	struct pollfd *batt_pfd = NULL;
	struct pollfd *network_pfd = NULL;
	struct pollfd *weather_pfd = NULL;
	bool hdl_open = false;
	bool network_open = false;
	struct timespec now;
	struct timespec clocks[CLOCKS_COUNT];
	struct timespec *next_event;
	struct timespec next_interval;
	struct timespec clock_interval = { .tv_sec = 60 };
	struct timespec battery_interval = { .tv_sec = 5 };
	struct timespec cputemp_interval = { .tv_sec = 2 };
	struct timespec fanspeed_interval = { .tv_sec = 3 };
	struct timespec weather_interval = { .tv_sec = 1800 };
	struct pollfd *pfd;
	char battery_string[BATTERY_STRING_SIZE];
	int nfds = 2; /* Start with 2 to guarantee space for the network socket and cmd interface */
	int i;

	(void)setvbuf(stdout, NULL, _IOLBF, 0);

	display = XOpenDisplay(NULL);
	if (display == NULL)
	{
		(void)puts("Failed to get display");

		return 1;
	}
	install_signal_handlers();

	statbar_text[0] = '\0';
	root = DefaultRootWindow(display);
	(void)puts("Welcome to statbar");

	/* Init components */
	(void)puts("Reading config...");
	read_config(&clock_interval, &battery_interval, &cputemp_interval, &fanspeed_interval);
	(void)clock_gettime(CLOCK_BOOTTIME, &now);
	normalize_clock_interval(&now, &clocks[CLOCK_CLOCK]);
	timespecadd(&now, &cputemp_interval, &clocks[CPUTEMP_CLOCK]);
	timespecadd(&now, &fanspeed_interval, &clocks[FANSPEED_CLOCK]);
	timespecadd(&now, &weather_interval, &clocks[WEATHER_CLOCK]);
	if (pipe(weather_pipe) != 0)
	{
		perror("pipe");
		weather_loc_valid = false;
	}

	get_clock();
	batt_pid = start_privileged_battery_process(&batt_fd, &battery_interval);
	hdl_open = init_volume(&nfds);
	get_cputemp();
	get_fanspeed();
	get_initial_network_state();
	if (weather_loc_valid) nfds++;
	if (batt_pid > 0) nfds++;

	pfd = malloc(nfds * sizeof(struct pollfd));
	if (pfd == NULL)
	{
		perror("malloc");
		goto cleanup;
	}
	cmd_pfd = &pfd[nfds - 1];
	cmd_pfd->fd = open_command_interface();
	cmd_pfd->events = POLLIN;
	network_pfd = &pfd[nfds - 2];
	network_open = init_network_socket(&network_pfd->fd);
	network_pfd->events = POLLIN;
	if (weather_loc_valid)
	{
		weather_pfd = &pfd[nfds - 3];
		weather_pfd->fd = weather_pipe[0];
		weather_pfd->events = POLLIN;
		get_weather(weather_pipe[1]);
	}
	if (batt_pid > 0)
	{
		batt_pfd = &pfd[nfds - (weather_loc_valid ? 4 : 3)];
		batt_pfd->fd = batt_fd;
		batt_pfd->events = POLLIN;
	}
	if (mail_path_valid) mail_path_valid = get_mail();

	fill_sndio_pfds(pfd);
	if (pledge("stdio rpath cpath inet proc exec route audio", NULL) == -1)
	{
		perror("pledge");

		goto cleanup;
	}
	while (!should_quit)
	{
		if (reload_config)
		{
			read_config(&clock_interval, &battery_interval, &cputemp_interval, &fanspeed_interval);
			reload_config = 0;
		}
		if (mail_path_valid == false)
			close_mail();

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

		if (ppoll(pfd, nfds, &next_interval, NULL) > 0)
		{
			if (hdl_open)
				process_volume_events(pfd, &hdl_open);
			if (cmd_pfd->revents & POLLIN)
			{
				(void)read(cmd_pfd->fd, &cmd, 1);
				(void)printf("Got command 0x%02x: ", cmd);
				switch (cmd)
				{
					case 0x01:
						(void)puts("reloading config");
						reload_config = 1;
						break;
					case 0x02:
						(void)puts("reloading weather");
						reload_weather = 1;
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
			if (batt_pfd->revents & POLLIN)
				(void)read(batt_pfd->fd, battery_string, BATTERY_STRING_SIZE);
			if (network_pfd->revents & POLLIN)
				read_network_socket(network_pfd->fd);
			if (weather_pfd && (weather_pfd->revents & POLLIN))
				read_weather(weather_pfd->fd);

			dirty = true;
		}
		(void)clock_gettime(CLOCK_BOOTTIME, &now);

		/* Mail */
		if (mail_path_valid && reload_mail)
		{
			reload_mail = 0;
			mail_path_valid = get_mail();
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

		/* CPU Temp */
		if (timespeccmp(&now, &clocks[CPUTEMP_CLOCK], >=))
		{
			get_cputemp();
			dirty = true;
			while (timespeccmp(&now, &clocks[CPUTEMP_CLOCK], >=))
				timespecadd(&clocks[CPUTEMP_CLOCK], &cputemp_interval, &clocks[CPUTEMP_CLOCK]);
		}

		/* Fan Speed */
		if (timespeccmp(&now, &clocks[FANSPEED_CLOCK], >=))
		{
			get_fanspeed();
			dirty = true;
			while (timespeccmp(&now, &clocks[FANSPEED_CLOCK], >=))
				timespecadd(&clocks[FANSPEED_CLOCK], &fanspeed_interval, &clocks[FANSPEED_CLOCK]);
		}

		/* Weather */
		if (weather_loc_valid && weather_pfd && (reload_weather == 1 || timespeccmp(&now, &clocks[WEATHER_CLOCK], >=)))
		{
			reload_weather = 0;
			get_weather(weather_pipe[1]);
			while (timespeccmp(&now, &clocks[WEATHER_CLOCK], >=))
				timespecadd(&clocks[WEATHER_CLOCK], &weather_interval, &clocks[WEATHER_CLOCK]);
		}

		if (dirty)
		{
			(void)snprintf(statbar_text, MAX_STATBAR_LEN, "%s%s| %s | %s | %s | %s | %s | %s",
				mail_string,
				network_string,
				weather_string,
				fanspeed_string,
				cputemp_string,
				volume_string,
				battery_string,
				clock_string);
			XStoreName(display, root, statbar_text);
			XFlush(display);
			dirty = false;
		}
	}

cleanup:
	(void)puts("Closing statbar");
	if (batt_pid > 0) (void)kill(batt_pid, SIGTERM); 
	if (hdl_open) close_volume();
	if (network_open) (void)close(network_pfd->fd);
	if (weather_loc_valid) close_weather();
	if (mail_path_valid) close_mail(); 
	(void)XCloseDisplay(display);
	if (weather_pfd)
	{
		weather_pfd = NULL;
		(void)close(weather_pipe[0]);
		(void)close(weather_pipe[1]);
	}
	close_command_interface();
	free(pfd);

	return 0;
}

