#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

#include <poll.h>

/* Glyphs */
#define MAIL "\ueb1c"
#define VOL "\uf028"
#define VOLLOW "\uf027"
#define VOLMUTE "\uf026"
#define BATT "\uf241"
#define BATTMID "\uf242"
#define BATTLOW "\uf243"
#define BATTAC "\uf492"
#define UNKNOWN "\ueb32"
#define CPUTEMP "\uf4bc"
#define FANSPEED "\uefa7"
#define WIFI "\uf1eb"
#define ETHERNET "\uef09"

/* FS */
extern bool weather_loc_valid;
extern bool mail_path_valid;

extern void read_config(struct timespec *clock_interval,
		struct timespec *battery_interval,
		struct timespec *cputemp_interval,
		struct timespec *fanspeed_interval);
extern int open_command_interface(void);
extern void close_command_interface(void);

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

extern void get_weather(int fd);
extern void read_weather(int fd);
extern char **get_weather_location_ptr(void);
extern void close_weather(void);

/* Mail */
extern char mail_string[7];

extern bool get_mail(void);
extern char **get_mail_path_ptr(void);
extern void close_mail(void);

/* Network */
extern char network_string[7];

extern bool init_network_socket(int *fd);
extern void read_network_socket(int fd);
extern void get_initial_network_state(void);
extern void set_ethernet_device(char *dev);
extern void set_wifi_device(char *dev);

