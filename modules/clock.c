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
