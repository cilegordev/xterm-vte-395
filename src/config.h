/*
 * xterm (GTK3/VTE) - configuration handling
 * SPDX-License-Identifier: X11
 */
#ifndef XT_CONFIG_H
#define XT_CONFIG_H

#include <glib.h>

typedef struct {
	/* font: either a face+size pair or a (possibly XLFD) font string */
	char *face;
	double face_size;
	char *font;
	gboolean font_from_face;

	char *fg, *bg, *cursor, *hl_bg, *hl_fg;
	char *color[16];

	int scrollback;		/* lines, negative = unlimited */
	gboolean scrollbar;
	gboolean scrollbar_left;

	gboolean login_shell;
	gboolean hold;
	gboolean reverse;
	int cursor_blink;	/* -1 = system, 0 = off, 1 = on */
	gboolean audible_bell;
	gboolean bold_is_bright;
	gboolean autohide;
	gboolean scroll_output;
	gboolean scroll_key;
	gboolean url_match;
	gboolean sixel;
	gboolean maximized;
	gboolean fullscreen;

	int utf8;		/* -1 = from locale, 0 = no, 1 = yes */
	int cjk_width;		/* 1 or 2 */

	char *cursor_shape;	/* block | ibeam | underline */
	char *term_name;
	char *title;
	char *encoding;
	char *word_chars;
} XtConfig;

void xt_config_init(XtConfig *cfg);
void xt_config_free(XtConfig *cfg);

/* Set one option by (resource or config-file) name.  Returns FALSE when the
 * name is unknown or the value is invalid. */
gboolean xt_config_set(XtConfig *cfg, const char *name, const char *value);

/* Load an INI style file (all groups are merged). */
void xt_config_load_file(XtConfig *cfg, const char *path);

/* Parse one X resource line ("XTerm*foreground: red").  Lines that do not
 * match the given class/instance names are ignored. */
void xt_config_load_xrm_line(XtConfig *cfg, const char *line,
			     const char *cls, const char *inst);

/* Parse a whole RESOURCE_MANAGER blob (newline separated). */
void xt_config_load_xrm_text(XtConfig *cfg, const char *text,
			     const char *cls, const char *inst);

/* Convert an XLFD or legacy font name to a Pango font description string. */
char *xt_font_to_pango(const char *font);

/* Parse "red", "#rrggbb" or "rgb:rr/gg/bb". */
gboolean xt_parse_color(const char *spec, double *r, double *g, double *b);

#endif
