#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fcntl.h>
#include <unistd.h>
#include <net/if.h>
#include <net/route.h>
#include <sys/socket.h>
#include <sys/sysctl.h>

#include "statbar.h"

static int ethernet_device;
static int wifi_device;
static volatile sig_atomic_t should_quit = 0;

static int
init_network_socket(void)
{
	int fd;

	fd = socket(AF_ROUTE, SOCK_RAW, 0);
	if (fd < 0)
	{
		perror("socket");

		return -1;
	}

	return fd;
}

static void
get_current_network_state(int pipe_fd)
{
	int mib[6];
	char *buf;
	char *next;
	char *end;
	size_t len;
	struct rt_msghdr *rtm;
	struct if_msghdr *ifm;
	char network_string[NETWORK_STRING_SIZE];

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
		if (ifm->ifm_index == wifi_device) (void)snprintf(network_string, NETWORK_STRING_SIZE, "%s  ", WIFI);
		if (ifm->ifm_index == ethernet_device) (void)snprintf(network_string, NETWORK_STRING_SIZE, "%s  ", ETHERNET);
	}

	(void)write(pipe_fd, network_string, NETWORK_STRING_SIZE);
	free(buf);
}

static void
signal_handler(int sig)
{
	if (sig == SIGTERM || sig == SIGINT) should_quit = 1;
}

pid_t
start_network_process(int *pipe_fd)
{
	pid_t pid;
	int network_pipe[2];
	int sock_fd;
	struct pollfd pfd;
	char buf[1024];
	int flags;
	ssize_t n;

	if (pipe(network_pipe) == -1)
	{
		perror("pipe");

		return -1;
	}
	*pipe_fd = network_pipe[0];

	pid = fork();
	if (pid)
	{
		if (pid == -1) (void)close(network_pipe[0]);
		(void)close(network_pipe[1]);

		return pid;
	}

	sock_fd = init_network_socket();
	if (sock_fd == -1) _exit(-1);
	flags = fcntl(sock_fd, F_GETFL, 0);
	(void)fcntl(sock_fd, F_SETFL, flags | O_NONBLOCK);
	pfd.fd = sock_fd;
	pfd.events = POLLIN;
	(void)close(pipe_fd[0]);
	setproctitle("network");
	(void)puts("Network process started");

	(void)signal(SIGTERM, signal_handler);
	(void)signal(SIGINT, signal_handler);

	if (pledge("stdio inet", NULL) == -1)
	{
		perror("pledge");
		(void)close(network_pipe[0]);
		(void)close(network_pipe[1]);

		_exit(1);
	}

	get_current_network_state(network_pipe[1]);
	while(!should_quit)
	{
		if (poll(&pfd, 1, INFTIM) > 0)
		{
			while(1)
			{
				n = read(pfd.fd, buf, sizeof(buf));

				if (n > 0) continue;
				if (n == 0)
				{
					should_quit = 1;

					break;
				}
				if (n < 0)
				{
					if (errno == EAGAIN) break;

					perror("read");
					should_quit = 1;

					break;
				}
			}
			get_current_network_state(network_pipe[1]);
		}

		if (getppid() == 1) break;
	}

	(void)puts("Closing network process");
	(void)close(network_pipe[1]);
	(void)close(sock_fd);

	_exit(0);
}

void set_ethernet_device(char *dev)
{
	ethernet_device = if_nametoindex(dev);
}

void set_wifi_device(char *dev)
{
	wifi_device = if_nametoindex(dev);
}

