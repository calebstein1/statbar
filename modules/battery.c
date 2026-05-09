#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <fcntl.h>
#include <unistd.h>
#include <machine/apmvar.h>
#include <sys/ioctl.h>

#include "statbar.h"

char battery_string[11];

static int fd;

bool
init_battery(void)
{
	fd = open("/dev/apm", O_RDONLY);
	if (fd < 0)
	{
		perror("battery: open");
		(void)strcpy(battery_string, UNKNOWN);

		return false;
	}
	get_battery();

	return true;
}

void
get_battery()
{
	struct apm_power_info pinfo;
	char pstate[5];

	if (ioctl(fd, APM_IOC_GETPOWER, &pinfo) < 0)
	{
		perror("battery: ioctl");
		(void)strcpy(battery_string, UNKNOWN);

		return;
	}

	if (pinfo.ac_state == APM_AC_ON)
		(void)strcpy(pstate, BATTAC);
	else if (pinfo.battery_state == APM_BATT_LOW)
		(void)strcpy(pstate, BATTMID);
	else if (pinfo.battery_state == APM_BATT_CRITICAL)
		(void)strcpy(pstate, BATTLOW);
	else if (pinfo.ac_state == APM_AC_UNKNOWN || pinfo.battery_state == APM_BATT_UNKNOWN)
		(void)strcpy(pstate, UNKNOWN);
	else
		(void)strcpy(pstate, BATT);

	(void)snprintf(battery_string, 11, "%s  %3d%%", pstate, pinfo.battery_life);
}

void
close_battery(void)
{
	(void)close(fd);
}

