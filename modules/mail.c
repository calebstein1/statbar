#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dirent.h>

#include "statbar.h"

#define MAX_MAILDIRS 8

char mail_string[7];

static char *mail_path[MAX_MAILDIRS];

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

void
get_mail(void)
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
	
	(void)snprintf(mail_string, 7, "%s  ", new_mail ? MAIL : "");
}

void
close_mail(void)
{
	int i = 0;

	while (mail_path[i])
	{
		free(mail_path[i]);

		if (++i == MAX_MAILDIRS) break;
	}
}

