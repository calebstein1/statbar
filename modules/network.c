#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <unistd.h>
#include <net/if.h>
#include <net/route.h>
#include <sys/socket.h>
#include <sys/sysctl.h>

#include "statbar.h"

char network_string[7];

static int ethernet_device;
static int wifi_device;

bool
init_network_socket(int *fd)
{
	*fd = socket(AF_ROUTE, SOCK_RAW, 0);
	if (*fd < 0)
	{
		perror("socket");

		return false;
	}

	return true;
}

void
read_network_socket(int fd)
{
	char buf[1024];
	struct rt_msghdr *rtm;
	struct if_msghdr *ifm;
	ssize_t n;

	n = read(fd, buf, sizeof(buf));
	if (n < 0)
	{
		perror("read");

		return;
	}

	rtm = (struct rt_msghdr *)buf;
	if (rtm->rtm_type != RTM_IFINFO) return;

	ifm = (struct if_msghdr *)buf;
	if (ifm->ifm_index != wifi_device && ifm->ifm_index != ethernet_device) return;
	if (!LINK_STATE_IS_UP(ifm->ifm_data.ifi_link_state))
	{
		network_string[0] = '\0';

		return;
	}
	if (ifm->ifm_index == ethernet_device) (void)snprintf(network_string, 7, "%s  ", ETHERNET);
	else if (ifm->ifm_index == wifi_device) (void)snprintf(network_string, 7, "%s  ", WIFI);
}

void
get_initial_network_state(void)
{
	int mib[6];
	char *buf;
	char *next;
	char *end;
	size_t len;
	struct rt_msghdr *rtm;
	struct if_msghdr *ifm;

	mib[0] = CTL_NET;
	mib[1] = AF_ROUTE;
	mib[2] = 0;
	mib[3] = 0;
	mib[4] = NET_RT_IFLIST;
	mib[5] = 0;

	if (sysctl(mib, 6, NULL, &len, NULL, 0) < 0)
	{
		perror("sysctl");

		return;
	}
	buf = malloc(len);
	if (buf == NULL)
	{
		perror("malloc");

		return;
	}
	if (sysctl(mib, 6, buf, &len, NULL, 0) < 0)
	{
		perror("sysctl");
		free(buf);

		return;
	}

	end = buf + len;	
	for (next = buf; next < end; next += ((struct rt_msghdr *)next)->rtm_msglen)
	{
		rtm = (struct rt_msghdr *)next;
		if (rtm->rtm_type != RTM_IFINFO) continue;

		ifm = (struct if_msghdr *)next;
		if (ifm->ifm_index != wifi_device && ifm->ifm_index != ethernet_device) continue;
		if (!LINK_STATE_IS_UP(ifm->ifm_data.ifi_link_state))
		{
			network_string[0] = '\0';

			continue;
		}
		if (ifm->ifm_index == wifi_device) (void)snprintf(network_string, 7, "%s  ", WIFI);
		if (ifm->ifm_index == ethernet_device) (void)snprintf(network_string, 7, "%s  ", ETHERNET);
	}

	free(buf);
}

void set_ethernet_device(char *dev)
{
	ethernet_device = if_nametoindex(dev);
}

void set_wifi_device(char *dev)
{
	wifi_device = if_nametoindex(dev);
}

