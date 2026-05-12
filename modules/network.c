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

static char ethernet_device[IF_NAMESIZE];
static char wifi_device[IF_NAMESIZE];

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
	char ifname[IF_NAMESIZE];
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
	if (if_indextoname(ifm->ifm_index, ifname) == NULL)
	{
		(void)fprintf(stderr, "No name assosiated with index %u\n", ifm->ifm_index);

		return;
	}
	if (!LINK_STATE_IS_UP(ifm->ifm_data.ifi_link_state))
	{
		network_string[0] = '\0';

		return;
	}
	if (strcmp(ifname, ethernet_device) == 0) (void)snprintf(network_string, 7, "%s  ", ETHERNET);
	else if (strcmp(ifname, wifi_device) == 0) (void)snprintf(network_string, 7, "%s  ", WIFI);
}

void
get_initial_network_state(void)
{
	int mib[6];
	char ifname[IF_NAMESIZE];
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
		if (if_indextoname(ifm->ifm_index, ifname) == NULL)
		{
			(void)fprintf(stderr, "No name assosiated with index %u\n", ifm->ifm_index);

			continue;
		}
		if (!LINK_STATE_IS_UP(ifm->ifm_data.ifi_link_state))
		{
			network_string[0] = '\0';

			continue;
		}
		if (strcmp(ifname, wifi_device) == 0) (void)snprintf(network_string, 7, "%s  ", WIFI);
		if (strcmp(ifname, ethernet_device) == 0) (void)snprintf(network_string, 7, "%s  ", ETHERNET);
	}

	free(buf);
}

void set_ethernet_device(char *dev)
{
	(void)strlcpy(ethernet_device, dev, IF_NAMESIZE);
}

void set_wifi_device(char *dev)
{
	(void)strlcpy(wifi_device, dev, IF_NAMESIZE);
}

