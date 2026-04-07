#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

#include <poll.h>

#define logerr(msg) \
	do \
	{ \
		if (logfile_open) \
			(void)fprintf(logfile, "%s: %s\n", msg, strerror(errno)); \
		else \
			perror(msg); \
	} while (0)

extern FILE *logfile;
extern bool logfile_open;

/* Glyphs */
extern char mail_glyph[5];
extern char volume_glyph[5];
extern char volume_low_glyph[5];
extern char volume_off_glyph[5];
extern char battery_glyph[5];
extern char battery_mid_glyph[5];
extern char plug_glyph[5];
extern char battery_low_glyph[5];
extern char unknown_glyph[5];
extern char cpu_glyph[5];
extern char fan_glyph[5];

extern void init_glyphs(void);

/* Clock */
extern char clock_string[26];

extern void get_clock(void);
extern void normalize_clock_interval(const struct timespec *now, struct timespec *next);

/* Battery */
extern char battery_string[11];

extern bool init_battery(void);
extern void get_battery(void);
extern void close_battery(void);

/* Volume */
extern char volume_string[11];

extern bool init_volume(int *nfds);
extern void fill_sndio_pfds(struct pollfd *pfd);
extern void process_volume_events(struct pollfd *pfd, bool *hdl_open);
extern void close_volume(void);

/* CPU Temp */
extern char cputemp_string[14];

extern void get_cputemp(void);

/* Fan Speed */
extern char fanspeed_string[16];

extern void get_fanspeed(void);

/* Weather */
extern char weather_string[48];
extern int weather_pipe[2];

extern void get_weather(void);
extern char **get_weather_location_ptr(void);
extern void close_weather(void);

/* Mail */
extern char mail_string[5];

extern bool get_mail(void);
extern char **get_mail_path_ptr(void);
extern void close_mail(void);

