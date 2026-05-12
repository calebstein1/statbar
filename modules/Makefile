LIB=	statbar_modules
SRCS=	clock.c battery.c volume.c cputemp.c fanspeed.c weather.c mail.c network.c
MAN=

CFLAGS += -I../include -I/usr/local/include
LDFLAGS += -L/usr/local/lib -lsndio -lpthread -lcurl

.include <bsd.lib.mk>
