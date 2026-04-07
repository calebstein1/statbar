#include <stdio.h>
#include <string.h>

#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/sensors.h>

#include "statbar.h"

char cputemp_string[14];

void
get_cputemp(void)
{
	int mib[5];
	struct sensor s;
	size_t s_len = sizeof(struct sensor);
	long temp_c = 0;

	mib[0] = CTL_HW;
	mib[1] = HW_SENSORS;
	mib[2] = 0; /* This should be discovered dynamically rather than hardcoded */
	mib[3] = SENSOR_TEMP;
	mib[4] = 0;

	if (sysctl(mib, 5, &s, &s_len, NULL, 0) == -1)
		logerr("sysctl");
	else
		temp_c = (s.value - 273150000) / 1000000;

	(void)snprintf(cputemp_string, 14, "%s  %3ld°C", cpu_glyph, temp_c);
}

