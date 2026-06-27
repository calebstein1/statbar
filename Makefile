SUBDIR=	modules src
PROG=	statbar
MAN=

CFLAGS += -I/usr/X11R6/include -I/usr/local/include
LDFLAGS += -lsndio

.include <bsd.subdir.mk>

