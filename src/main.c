#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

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
	BATTERY_CLOCK,
	CPUTEMP_CLOCK,
	FANSPEED_CLOCK,
	WEATHER_CLOCK,
	CLOCKS_COUNT
};

static volatile sig_atomic_t should_quit = 0;
static volatile sig_atomic_t reload_config = 0;
static volatile sig_atomic_t reload_mail = 0;
static volatile sig_atomic_t reload_battery = 0;
static volatile sig_atomic_t reload_weather = 0;
static bool weather_loc_valid = false;
static bool mail_path_valid = false;

int weather_pipe[2];

void
read_config(
	struct timespec *clock_interval,
	struct timespec *battery_interval,
	struct timespec *cputemp_interval,
	struct timespec *fanspeed_interval
){
	char *config_full_path;
	char *path_sep;
	time_t clock_ms;
	time_t battery_ms;
	time_t cputemp_ms;
	char **weather_location;
	uid_t uid;
	struct passwd *pw;
	int mkdir_ret;
	FILE *file;
	char *line = NULL;
	char *delim;
	char *nline;
	int val;
	int i = 0;
	size_t n = 0;

	puts("Reading config...");

	uid = getuid();
	pw = getpwuid(uid);

	if (pw == NULL)
	{
		perror("getpwuid");

		return;
	}

	if (asprintf(&config_full_path, "%s/.config/statbar/statbar.conf", pw->pw_dir) == -1)
	{
		perror("asprintf");

		return;
	}
	path_sep = config_full_path + 1;
	path_sep = strchr(path_sep, '/');
	while (path_sep)
	{
		*path_sep = '\0';
		mkdir_ret = mkdir(config_full_path, 0700);
		if (mkdir_ret != 0 && errno != EEXIST)
		{
			perror("mkdir");
			free(config_full_path);

			return;
		}
		*path_sep = '/';
		path_sep++;
		path_sep = strchr(path_sep, '/');
	}
	file = fopen(config_full_path, "r");
	if (file == NULL)
	{
		free(config_full_path);

		return;
	}
	free(config_full_path);

	while (getline(&line, &n, file) > 0)
	{
		i++;
		delim = strchr(line, ':');
		if (delim == NULL || *(delim + 1) == '\n' || *(delim + 1) == '\0')
			goto read_err;

		nline = strchr(delim, '\n');
		if (nline != NULL) *nline = '\0';

		if (strncmp(line, "weather location", strlen("weather location")) == 0)
		{
			weather_location = get_weather_location_ptr();
			if (weather_loc_valid && *weather_location != NULL) close_weather();
			delim++;
			while (*delim == ' ') delim++;
			*weather_location = strdup(delim);
			if (*weather_location == NULL)
				perror("strdup");
			else
				weather_loc_valid = true;

			continue;
		}
		if (strncmp(line, "inbox directory", strlen("inbox directory")) == 0)
		{
			if (mail_path_valid && *get_mail_path_ptr() != NULL) close_mail();
			delim++;
			while (*delim == ' ') delim++;
			if (asprintf(get_mail_path_ptr(), "%s/new", delim) == -1)
				perror("asprintf");
			else
				mail_path_valid = true;

			continue;
		}
		if (strncmp(line, "ethernet device", strlen("ethernet device")) == 0)
		{
			delim++;
			while (*delim == ' ') delim++;
			set_ethernet_device(delim);
			continue;
		}
		if (strncmp(line, "wifi device", strlen("wifi device")) == 0)
		{
			delim++;
			while (*delim == ' ') delim++;
			set_wifi_device(delim);
			continue;
		}

		/* 10 minute max is arbitrary */
		delim++;
		val = (int)strtonum(delim, 1, 600000, NULL);
		if (val == 0)
			goto read_err;

		if (strncmp(line, "clock interval", strlen("clock interval")) == 0)
		{
			clock_interval->tv_sec = val / 1000;
			clock_interval->tv_nsec = (val % 1000) * 1000000;
		}
		else if (strncmp(line, "battery interval", strlen("battery interval")) == 0)
		{
			battery_interval->tv_sec = val / 1000;
			battery_interval->tv_nsec = (val % 1000) * 1000000;
		}
		else if (strncmp(line, "cputemp interval", strlen("cputemp interval")) == 0)
		{
			cputemp_interval->tv_sec = val / 1000;
			cputemp_interval->tv_nsec = (val % 1000) * 1000000;
		}
		else if (strncmp(line, "fanspeed interval", strlen("fanspeed interval")) == 0)
		{
			fanspeed_interval->tv_sec = val / 1000;
			fanspeed_interval->tv_nsec = (val % 1000) * 1000000;
		}
		else
		{
			goto read_err;
		}

		n = 0;
		continue;

	read_err:
		(void)fprintf(stderr, "Config syntax error line %d: %s\n", i, line);
		free(line);
		(void)fclose(file);

		return;
	}
	free(line);
	if (ferror(file))
		perror("getline");
	(void)fclose(file);
}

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
		case SIGHUP:
			reload_config = 1;
			break;
		case SIGCHLD:
			while (waitpid(-1, NULL, WNOHANG) > 0);
			break;
		case SIGWINCH:
			reload_weather = 1;
			break;
		case SIGUSR1:
			reload_mail = 1;
			break;
		case SIGUSR2:
			reload_battery = 1;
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
	if (sigaction(SIGHUP, &sa, NULL) == -1) perror("sigaction");
	if (sigaction(SIGCHLD, &sa, NULL) == -1) perror("sigaction");
	if (sigaction(SIGWINCH, &sa, NULL) == -1) perror("sigaction");
	if (sigaction(SIGUSR1, &sa, NULL) == -1) perror("sigaction");
	if (sigaction(SIGUSR2, &sa, NULL) == -1) perror("sigaction");
}

int
main(int argc, char *argv[])
{
	Display *display = XOpenDisplay(NULL);
	Window root;
	char statbar_text[MAX_STATBAR_LEN];
	bool dirty = true;
	struct pollfd *network_pfd = NULL;
	struct pollfd *weather_pfd = NULL;
	bool apm_open = false;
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
	struct timespec weather_interval = { .tv_sec = 3600 };
	struct pollfd *pfd;
	int nfds = 1; /* Start with 1 to guarantee space for the network socket */
	int i;

	(void)setvbuf(stdout, NULL, _IOLBF, 0);

	if (display == NULL)
	{
		(void)fputs("Failed to get display\n", stderr);

		return 1;
	}
	install_signal_handlers();

	statbar_text[0] = '\0';
	root = DefaultRootWindow(display);
	(void)puts("Welcome to statbar");

	/* Init components */
	read_config(&clock_interval, &battery_interval, &cputemp_interval, &fanspeed_interval);
	(void)clock_gettime(CLOCK_BOOTTIME, &now);
	normalize_clock_interval(&now, &clocks[CLOCK_CLOCK]);
	timespecadd(&now, &battery_interval, &clocks[BATTERY_CLOCK]);
	timespecadd(&now, &cputemp_interval, &clocks[CPUTEMP_CLOCK]);
	timespecadd(&now, &fanspeed_interval, &clocks[FANSPEED_CLOCK]);
	timespecadd(&now, &weather_interval, &clocks[WEATHER_CLOCK]);
	if (pipe(weather_pipe) != 0)
	{
		perror("pipe");
		weather_loc_valid = false;
	}

	get_clock();
	apm_open = init_battery();
	hdl_open = init_volume(&nfds);
	get_cputemp();
	get_fanspeed();
	get_initial_network_state();
	if (weather_loc_valid) nfds++;

	pfd = malloc(nfds * sizeof(struct pollfd));
	if (pfd == NULL)
	{
		perror("malloc");
		goto cleanup;
	}
	network_pfd = &pfd[nfds - 1];
	network_open = init_network_socket(&network_pfd->fd);
	network_pfd->events = POLLIN;
	if (weather_loc_valid)
	{
		weather_pfd = &pfd[nfds - 2];
		weather_pfd->fd = weather_pipe[0];
		get_weather(weather_pipe[1]);
	}
	if (mail_path_valid) mail_path_valid = get_mail();

	fill_sndio_pfds(pfd);
	weather_pfd->events = POLLIN;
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
		if (reload_battery || (apm_open && timespeccmp(&now, &clocks[BATTERY_CLOCK], >=)))
		{
			reload_battery = 0;
			get_battery();
			dirty = true;
			while (timespeccmp(&now, &clocks[BATTERY_CLOCK], >=))
				timespecadd(&clocks[BATTERY_CLOCK], &battery_interval, &clocks[BATTERY_CLOCK]);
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
	if (apm_open) close_battery();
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
	free(pfd);

	return 0;
}

