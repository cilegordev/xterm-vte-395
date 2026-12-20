/*
 * resize - print or set the terminal size (companion of xterm, VTE build)
 *
 * Asks the terminal for its size with the xterm window operation CSI 18 t
 * (supported by VTE) and falls back to TIOCGWINSZ.  Output is a shell
 * snippet that exports COLUMNS and LINES.
 *
 * SPDX-License-Identifier: X11
 */
#include "xterm-config.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

static void
usage(FILE *out)
{
	fprintf(out,
		"usage: resize [-c | -u] [-s [rows cols]] [-v]\n"
		"  -c        print C shell commands\n"
		"  -u        print Bourne shell commands\n"
		"  -s [r c]  ask the terminal to resize itself to r rows, c columns\n"
		"  -v        print version\n");
}

static int
read_reply(int fd, int *rows, int *cols)
{
	/* Expects the reply ESC [ 8 rows cols t with semicolon separators. */
	char buf[64];
	size_t n = 0;
	for (;;) {
		fd_set rfds;
		struct timeval tv = { 1, 0 };
		FD_ZERO(&rfds);
		FD_SET(fd, &rfds);
		if (select(fd + 1, &rfds, NULL, NULL, &tv) <= 0)
			return -1;
		char ch;
		if (read(fd, &ch, 1) != 1)
			return -1;
		if (n < sizeof buf - 1)
			buf[n++] = ch;
		if (ch == 't')
			break;
	}
	buf[n] = 0;
	char *p = strstr(buf, "\033[8;");
	if (!p)
		return -1;
	return sscanf(p, "\033[8;%d;%dt", rows, cols) == 2 ? 0 : -1;
}

static int
query_size(int fd, int *rows, int *cols)
{
	struct termios old, raw;
	int rc = -1;

	if (tcgetattr(fd, &old) == 0) {
		raw = old;
		cfmakeraw(&raw);
		raw.c_cc[VMIN] = 0;
		raw.c_cc[VTIME] = 0;
		tcsetattr(fd, TCSANOW, &raw);
		tcflush(fd, TCIFLUSH);
		if (write(fd, "\033[18t", 5) == 5)
			rc = read_reply(fd, rows, cols);
		tcsetattr(fd, TCSANOW, &old);
	}
	if (rc != 0) {
		struct winsize ws;
		if (ioctl(fd, TIOCGWINSZ, &ws) == 0 && ws.ws_row && ws.ws_col) {
			*rows = ws.ws_row;
			*cols = ws.ws_col;
			rc = 0;
		}
	}
	return rc;
}

int
main(int argc, char **argv)
{
	int csh = -1, set = 0, rows = 0, cols = 0;
	const char *sh = getenv("SHELL");

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-c")) csh = 1;
		else if (!strcmp(argv[i], "-u")) csh = 0;
		else if (!strcmp(argv[i], "-v") || !strcmp(argv[i], "--version")) {
			puts("resize (XTerm " XTERM_PATCHLEVEL ", VTE build)");
			return 0;
		} else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
			usage(stdout);
			return 0;
		} else if (!strcmp(argv[i], "-s")) {
			set = 1;
			if (i + 2 < argc && atoi(argv[i + 1]) > 0 && atoi(argv[i + 2]) > 0) {
				rows = atoi(argv[i + 1]);
				cols = atoi(argv[i + 2]);
				i += 2;
			}
		} else {
			usage(stderr);
			return 1;
		}
	}
	if (csh < 0)
		csh = (sh && strstr(sh, "csh")) ? 1 : 0;

	int fd = open("/dev/tty", O_RDWR);
	if (fd < 0) {
		fprintf(stderr, "resize: cannot open /dev/tty: %s\n", strerror(errno));
		return 1;
	}
	if (set && rows > 0 && cols > 0) {
		char seq[48];
		int n = snprintf(seq, sizeof seq, "\033[8;%d;%dt", rows, cols);
		if (write(fd, seq, n) != n)
			perror("resize");
		usleep(100000);	/* let the terminal act before we query */
	}
	if (query_size(fd, &rows, &cols) != 0) {
		fprintf(stderr, "resize: cannot determine terminal size\n");
		close(fd);
		return 1;
	}
	close(fd);

	if (csh)
		printf("set noglob;\nsetenv COLUMNS '%d';\nsetenv LINES '%d';\nunset noglob;\n",
		       cols, rows);
	else
		printf("COLUMNS=%d;\nLINES=%d;\nexport COLUMNS LINES;\n", cols, rows);
	return 0;
}
