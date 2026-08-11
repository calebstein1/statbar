#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dirent.h>
#include <signal.h>
#include <unistd.h>

#include "statbar.h"

#define MAX_MAILDIRS 8

static char *mail_path[MAX_MAILDIRS];
static sig_atomic_t should_quit = 0;
static sig_atomic_t reload = 0;

char **
get_append_mail_path_ptr(void)
{
	int i;

	for (i = 0; i < MAX_MAILDIRS; i++)
	{
		if (mail_path[i] == NULL) return &mail_path[i];
	}

	return NULL;
}

static void
get_mail(int fd)
{
	DIR *dir;
	struct dirent *dp;
	int new_mail = 0;
	int i = 0;

	while (mail_path[i])
	{
		dir = opendir(mail_path[i]);
		if (dir == NULL)
		{
			perror("opendir");

			continue;
		}
		for (;;)
		{
			dp = readdir(dir);

			if (dp == NULL ||
				(strcmp(dp->d_name, ".") != 0
				&& strcmp(dp->d_name, "..") != 0)) break;
		}
		if (dp) new_mail = 1;
		(void)closedir(dir);

		if (new_mail || ++i == MAX_MAILDIRS) break;
	}
	
	(void)dprintf(fd, "%s  ", new_mail ? MAIL : "");
}

static void
close_mail(void)
{
	int i = 0;

	while (mail_path[i])
	{
		free(mail_path[i]);

		if (++i == MAX_MAILDIRS) break;
	}
}

static void
signal_handler(int sig)
{
	if (sig == SIGTERM || sig == SIGINT) should_quit = 1;
	if (sig == SIGUSR1) reload = 1;
}

pid_t
start_mail_process(int *pipe_fd)
{
	pid_t pid;
	int mail_pipe[2];

	if (pipe(mail_pipe) == -1)
	{
		perror("pipe");

		return -1;
	}
	*pipe_fd = mail_pipe[0];

	pid = fork();
	if (pid)
	{
		if (pid == -1) (void)close(mail_pipe[0]);
		(void)close(mail_pipe[1]);

		return pid;
	}

	(void)close(mail_pipe[0]);
	setproctitle("mail");
	(void)puts("Mail process started");

	(void)signal(SIGTERM, signal_handler);
	(void)signal(SIGINT, signal_handler);
	(void)signal(SIGUSR1, signal_handler);

	if (pledge("stdio rpath", NULL) == -1)
	{
		perror("pledge");
		(void)close(mail_pipe[0]);
		(void)close(mail_pipe[1]);

		_exit(1);
	}

	get_mail(mail_pipe[1]);

	while(!should_quit)
	{
		if (reload)
		{
			reload = 0;

			get_mail(mail_pipe[1]);
		}
		(void)pause();

		if (getppid() == 1) break;
	}
	(void)puts("Closing mail process");
	(void)close(mail_pipe[1]);
	close_mail();

	_exit(0);
}

