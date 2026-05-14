#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fcntl.h>
#include <unistd.h>

#include "statbar.h"

#define MAX_RETRY_ATTEMPTS 5

char weather_string[48] = "...";

static char *weather_location;

char **
get_weather_location_ptr(void)
{
	return &weather_location;
}

void
get_weather(int fd)
{
	pid_t pid = fork();
	char *argv[] = { "/usr/local/bin/weatherbar", weather_location, NULL };

	if (pid != 0)
	{
		if (pid < 0) perror("fork");

		return;
	}
	(void)dup2(STDOUT_FILENO, STDERR_FILENO);
	(void)dup2(fd, STDOUT_FILENO);
	if (execv("/usr/local/bin/weatherbar", argv) < 0)
	{
		perror("execv");
		_exit(1);
	}
}

void
read_weather(int fd)
{
	ssize_t n = read(fd, weather_string, sizeof(weather_string));
	char *lnbrk;
	char garbage[1024];
	int flags = fcntl(fd, F_GETFL, 0);

	if (n < 0)
	{
		perror("read");
		
		return;
	}
	lnbrk = strchr(weather_string, '\n');
	if (lnbrk) *lnbrk = '\0';
	(void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	while (read(fd, garbage, sizeof(garbage)) > 0);
	(void)fcntl(fd, F_SETFL, flags);
}

void
close_weather(void)
{
	free(weather_location);
}

