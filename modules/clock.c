#include <string.h>
#include <time.h>

#include "statbar.h"

char clock_string[26];

void
get_clock(void)
{
	time_t current_time;
	struct tm loc_time;

	current_time = time(NULL);
	if (localtime_r(&current_time, &loc_time) == NULL)
	{
		logerr("localtime_r");

		return;
	}
	(void)strftime(clock_string, sizeof(clock_string), "%F %l:%M %p", &loc_time);
}

void
normalize_clock_interval(const struct timespec *now, struct timespec *next)
{
	time_t current_time;
	struct tm loc_time;

	current_time = time(NULL);
	if (localtime_r(&current_time, &loc_time) == NULL)
	{
		logerr("localtime_r");
		next->tv_sec = now->tv_sec + 60;
		next->tv_nsec = now->tv_nsec;

		return;
	}
	next->tv_sec = now->tv_sec + 60 - loc_time.tm_sec;
	next->tv_nsec = now->tv_nsec;
}

