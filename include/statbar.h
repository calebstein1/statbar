#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

#include <poll.h>
#include <unistd.h>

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
#define TIMER "\uf520"
#define WIFI "\uf1eb"
#define ETHERNET "\uef09"

/* FS */
extern void read_config(void);
extern int open_command_interface(void);
extern int open_output(void);
extern int open_timer(void);
extern void close_fifos(int delete);
extern pid_t start_fifo_assistant(void);

/* Clock */
#define CLOCK_STRING_SIZE 23

extern pid_t start_clock_process(int *pipe_fd);

/* Battery */
#define BATTERY_STRING_SIZE 12

extern pid_t start_privileged_battery_process(int *pipe_fd);

/* Volume */
#define VOLUME_STRING_SIZE 12

extern pid_t start_volume_process(int *pipe_fd);

/* Timer */
#define TIMER_STRING_SIZE 12

extern pid_t start_timer_process(int *pipe_fd, int timerval_fd);

/* Mail */
#define MAIL_STRING_SIZE 8

extern pid_t start_mail_process(int *pipe_fd);
extern char **get_append_mail_path_ptr(void);

/* Network */
#define NETWORK_STRING_SIZE 8

extern pid_t start_network_process(int *pipe_fd);
extern void set_ethernet_device(char *dev);
extern void set_wifi_device(char *dev);

