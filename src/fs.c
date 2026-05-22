#include <stdlib.h>
#include <string.h>

#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <unistd.h>
#include <sys/stat.h>

#include "statbar.h"

static int fifo_rdfd;
static int fifo_wrfd;
static char *fifopath;

static int
mkdir_recursive(char *path)
{
	char *path_sep;
	int mkdir_ret;

	path_sep = path + 1;
	path_sep = strchr(path_sep, '/');
	while (path_sep)
	{
		*path_sep = '\0';
		mkdir_ret = mkdir(path, 0700);
		if (mkdir_ret != 0 && errno != EEXIST)
			return -1;

		*path_sep = '/';
		path_sep++;
		path_sep = strchr(path_sep, '/');
	}

	return 0;
}

void
read_config(
	struct timespec *clock_interval,
	struct timespec *battery_interval,
	struct timespec *cputemp_interval,
	struct timespec *fanspeed_interval
){
	char *config_full_path;
	time_t clock_ms;
	time_t battery_ms;
	time_t cputemp_ms;
	char **weather_location;
	uid_t uid;
	struct passwd *pw;
	FILE *file;
	char *line = NULL;
	char *delim;
	char *nline;
	int val;
	int i = 0;
	size_t n = 0;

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
	if (mkdir_recursive(config_full_path) != 0)
	{
		perror("mkdir_recursive");
		free(config_full_path);

		return;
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
		(void)printf("Config syntax error line %d: %s\n", i, line);
		free(line);
		(void)fclose(file);

		return;
	}
	free(line);
	if (ferror(file))
		perror("getline");
	(void)fclose(file);
}

int
open_command_interface(void)
{
	uid_t uid;
	struct passwd *pw;

	(void)puts("Creating FIFO...");

	uid = getuid();
	pw = getpwuid(uid);

	if (pw == NULL)
	{
		perror("getpwuid");

		return -1;
	}

	if (asprintf(&fifopath, "%s/.local/state/statbarcmd", pw->pw_dir) == -1)
	{
		perror("asprintf");

		return -1;
	}
	if (mkfifo(fifopath, 0600) != 0 && errno != EEXIST)
	{
		perror("mkfifo");
		free(fifopath);

		return -1;
	}
	fifo_rdfd = open(fifopath, O_RDONLY | O_NONBLOCK);
	if (fifo_rdfd == -1)
	{
		perror("open");
		free(fifopath);

		return -1;
	}
	fifo_wrfd = open(fifopath, O_WRONLY);
	if (fifo_wrfd == -1)
	{
		perror("open");
		(void)close(fifo_rdfd);
		free(fifopath);

		return -1;
	}

	return fifo_rdfd;
}

void
close_command_interface(void)
{
	(void)close(fifo_rdfd);
	(void)close(fifo_wrfd);
	(void)remove(fifopath);
	free(fifopath);
}

