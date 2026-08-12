#include <stdlib.h>
#include <string.h>

#include <fcntl.h>
#include <pwd.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>

#include "statbar.h"

static int cmd_rdfd;
static int cmd_wrfd;
static char *cmdpath;
static int out_rdfd;
static int out_wrfd;
static char *outpath;
static int timer_rdfd;
static int timer_wrfd;
static char *timerpath;
static sig_atomic_t should_quit = 0;

static int
mkdir_recursive(char *path)
{
	char *path_sep;
	int mkdir_ret;

	path_sep = path + 1;
	path_sep = strchr(path_sep, '/');
	while (path_sep)
	{
		*path_sep = '\0';
		mkdir_ret = mkdir(path, 0700);
		if (mkdir_ret != 0 && errno != EEXIST)
			return -1;

		*path_sep = '/';
		path_sep++;
		path_sep = strchr(path_sep, '/');
	}

	return 0;
}

void
read_config(void)
{
	char *config_full_path;
	char **mail_ptr;
	uid_t uid;
	struct passwd *pw;
	FILE *file;
	char *line = NULL;
	char *delim;
	char *nline;
	int val;
	int i = 0;
	size_t n = 0;

	uid = getuid();
	pw = getpwuid(uid);

	if (pw == NULL)
	{
		perror("getpwuid");

		return;
	}

	if (asprintf(&config_full_path, "%s/.config/statbar/statbar.conf", pw->pw_dir) == -1)
	{
		perror("asprintf");

		return;
	}
	if (mkdir_recursive(config_full_path) != 0)
	{
		perror("mkdir_recursive");
		free(config_full_path);

		return;
	}

	file = fopen(config_full_path, "r");
	if (file == NULL)
	{
		free(config_full_path);

		return;
	}
	free(config_full_path);

	while (getline(&line, &n, file) > 0)
	{
		i++;
		delim = strchr(line, ':');
		if (delim == NULL || *(delim + 1) == '\n' || *(delim + 1) == '\0')
			goto read_err;

		nline = strchr(delim, '\n');
		if (nline != NULL) *nline = '\0';

		if (strncmp(line, "inbox directory", strlen("inbox directory")) == 0)
		{
			mail_ptr = get_append_mail_path_ptr();
			if (mail_ptr == NULL)
			{
				(void)printf("Config error line %d: Too many mailboxes specified\n", i);

				continue;
			}
			delim++;
			while (*delim == ' ') delim++;
			if (asprintf(mail_ptr, "%s/new", delim) == -1)
				perror("asprintf");

			continue;
		}
		if (strncmp(line, "ethernet device", strlen("ethernet device")) == 0)
		{
			delim++;
			while (*delim == ' ') delim++;
			set_ethernet_device(delim);
			continue;
		}
		if (strncmp(line, "wifi device", strlen("wifi device")) == 0)
		{
			delim++;
			while (*delim == ' ') delim++;
			set_wifi_device(delim);
			continue;
		}

		read_err:
			(void)printf("Config syntax error line %d: %s\n", i, line);
	}

	free(line);
	if (ferror(file))
		perror("getline");
	(void)fclose(file);
}

static int
open_fifo(int *rdfd, int *wrfd, char **path, const char *pathstr, int wr)
{
	uid_t uid;
	struct passwd *pw;

	uid = getuid();
	pw = getpwuid(uid);

	if (pw == NULL)
	{
		perror("getpwuid");

		return -1;
	}

	if (asprintf(path, "%s%s", pw->pw_dir, pathstr) == -1)
	{
		perror("asprintf");

		return -1;
	}
	(void)printf("Creating FIFO %s\n", *path);
	if (mkfifo(*path, 0600) != 0 && errno != EEXIST)
	{
		perror("mkfifo");
		free(path);

		return -1;
	}
	*rdfd = open(*path, O_RDONLY | O_NONBLOCK);
	if (*rdfd == -1)
	{
		perror("open");
		free(*path);

		return -1;
	}
	*wrfd = open(*path, O_WRONLY);
	if (*wrfd == -1)
	{
		perror("open");
		(void)close(*rdfd);
		free(*path);

		return -1;
	}

	return wr ? *wrfd : *rdfd;
}

int
open_command_interface(void)
{
	return open_fifo(&cmd_rdfd, &cmd_wrfd, &cmdpath, "/.local/state/statbarcmd", 0);
}

int
open_output(void)
{
	return open_fifo(&out_rdfd, &out_wrfd, &outpath, "/.local/state/statbarout", 1);
}

int
open_timer(void)
{
	return open_fifo(&timer_rdfd, &timer_wrfd, &timerpath, "/.local/state/statbartimer", 0);
}

void
close_fifos(int delete)
{
	(void)close(cmd_rdfd);
	(void)close(cmd_wrfd);
	if (delete) (void)remove(cmdpath);
	free(cmdpath);
	(void)close(out_rdfd);
	(void)close(out_wrfd);
	if (delete) (void)remove(outpath);
	free(outpath);
	(void)close(timer_rdfd);
	(void)close(timer_wrfd);
	if (delete) (void)remove(timerpath);
	free(timerpath);
}

static void
signal_handler(int sig)
{
	if (sig == SIGTERM || sig == SIGINT) should_quit = 1;
}

pid_t
start_fifo_assistant(void)
{
	pid_t pid = fork();

	if (pid) return pid;

	setproctitle("fifo assistant");
	(void)puts("Started FIFO assistant");

	(void)signal(SIGTERM, signal_handler);
	(void)signal(SIGINT, signal_handler);

	if (pledge("stdio rpath cpath", NULL) == -1)
	{
		perror("pledge");

		_exit(1);
	}

	while (!should_quit) (void)pause();
	(void)puts("Closing FIFO assistant");
	close_fifos(1);

	_exit(0);
}

