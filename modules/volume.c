#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <poll.h>
#include <sys/poll.h>
#include <unistd.h>

#include <sndio.h>

#include "statbar.h"

static struct sioctl_hdl *hdl;
static volatile sig_atomic_t should_quit = 0;
static unsigned int ctl_addr = -1;

static void
onval(void *arg, unsigned int addr, unsigned int val)
{
	char *vglyph;

	if (ctl_addr != addr) return;

	if (val == 0)
		vglyph = VOLMUTE;
	else if (val < 128)
		vglyph = VOLLOW;
	else
		vglyph = VOL;

	(void)dprintf(*(int *)arg, "%s  %3d%%", vglyph, val * 100 / 255);
}

static void
ondesc(void *arg, struct sioctl_desc *desc, int val)
{
	char *vglyph;

	if (val == 0)
		vglyph = VOLMUTE;
	else if (val < 128)
		vglyph = VOLLOW;
	else
		vglyph = VOL;

	if (ctl_addr == -1 &&
		desc != NULL &&
		strcmp(desc->func, "level") == 0 &&
		strcmp(desc->node0.name, "output") == 0)
	{
		(void)dprintf(*(int *)arg, "%s  %3d%%", vglyph, val * 100 / 255);
		ctl_addr = desc->addr;
	}
}

static int
init_volume(int *nfds, void *fd)
{
	hdl = sioctl_open(SIO_DEVANY, SIOCTL_READ, 0);
	if (hdl == NULL)
	{
		(void)puts("Could not open sndio");

		return -1;
	}
	*nfds = sioctl_nfds(hdl);
	(void)sioctl_ondesc(hdl, ondesc, fd);
	(void)sioctl_onval(hdl, onval, fd);

	return true;
}

static void
signal_handler(int sig)
{
	if (sig == SIGTERM || sig == SIGINT) should_quit = 1;
}

pid_t
start_volume_process(int *pipe_fd, char *prname)
{
	pid_t pid;
	int vol_pipe[2];
	int nfds;
	struct pollfd *pfd;

	if (pipe(vol_pipe) == -1)
	{
		perror("pipe");

		return -1;
	}
	*pipe_fd = vol_pipe[0];

	pid = fork();
	if (pid)
	{
		if (pid == -1) (void)close(vol_pipe[0]);
		(void)close(vol_pipe[1]);

		return pid;
	}

	if (pledge("stdio inet unix rpath", NULL) == -1)
	{
		perror("pledge");
		(void)close(vol_pipe[0]);
		(void)close(vol_pipe[1]);

		_exit(1);
	}
	if (init_volume(&nfds, &vol_pipe[1]) == -1) _exit(1);
	(void)close(vol_pipe[0]);
	(void)strcpy(prname, "sb-vol");
	(void)puts("Volume process started");

	(void)signal(SIGTERM, signal_handler);
	(void)signal(SIGINT, signal_handler);

	pfd = malloc(nfds * sizeof(struct pollfd));
	if (pfd == NULL)
	{
		perror("malloc");

		_exit(1);
	}
	(void)sioctl_pollfd(hdl, pfd, POLLIN);

	if (pledge("stdio", NULL) == -1)
	{
		perror("pledge");
		free(pfd);
		(void)close(vol_pipe[1]);

		_exit(1);
	}
	while(!should_quit)
	{
		if (poll(pfd, nfds, INFTIM) > 0)
		{
			if (sioctl_revents(hdl, pfd) & POLLHUP)
			{
				(void)puts("Lost connection to sndio\n");

				break;
			}
		}

		if (getppid() == 1) break;
	}
	(void)puts("Closing volume process");
	(void)sioctl_close(hdl);
	free(pfd);
	(void)close(vol_pipe[1]);

	_exit(0);
}

