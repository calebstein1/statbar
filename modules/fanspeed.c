#include <stdio.h>
#include <string.h>

#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/sensors.h>

#include "statbar.h"

char fanspeed_string[16];

void
get_fanspeed(void)
{
	int mib[5];
	struct sensor s;
	size_t s_len = sizeof(struct sensor);
	int rpm = -1;

	mib[0] = CTL_HW;
	mib[1] = HW_SENSORS;
	mib[2] = 7; /* This should be discovered dynamically rather than hardcoded */
	mib[3] = SENSOR_FANRPM;
	mib[4] = 0;

	if (sysctl(mib, 5, &s, &s_len, NULL, 0) == -1)
		perror("sysctl");
	else
		rpm = s.value;

	(void)snprintf(fanspeed_string, 16, "%s  %5d RPM", fan_glyph, rpm);
}

