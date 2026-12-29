/*
 * xterm (GTK3/VTE) - configuration handling
 * SPDX-License-Identifier: X11
 */
#include "config.h"

#include <pango/pango.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

static char *
norm(const char *s)
{
	GString *out = g_string_new(NULL);
	for (; *s; s++) {
		if (*s == '-' || *s == '_' || *s == ' ')
			continue;
		g_string_append_c(out, g_ascii_tolower(*s));
	}
	return g_string_free(out, FALSE);
}

void
xt_config_init(XtConfig *c)
{
	/* Defaults follow the VTE demo terminal ("vte-2.91") as patched by
	 * vte291-enable-debug-terminal.patch: white on black, DejaVu Sans Mono
	 * 12, VTE's built-in palette, scroll bar on the right. */
	memset(c, 0, sizeof *c);
	c->face = g_strdup("DejaVu Sans Mono");
	c->face_size = 12.0;
	c->font_from_face = TRUE;
	c->fg = g_strdup("#ffffff");
	c->bg = g_strdup("#000000");
	/* c->color[] stays NULL: use VTE's default palette */
	c->scrollback = -1;	/* negative = unlimited */
	c->scrollbar = TRUE;
	c->scrollbar_left = FALSE;
	c->cursor_blink = -1;
	c->audible_bell = FALSE;
	c->bold_is_bright = FALSE;
	c->autohide = TRUE;
	c->scroll_output = FALSE;
	c->scroll_key = TRUE;
	c->url_match = TRUE;
	c->utf8 = -1;
	c->cjk_width = 1;
	c->cursor_shape = g_strdup("block");
	c->term_name = g_strdup("xterm-256color");
	c->word_chars = g_strdup("-./?%&#:_=+@~");
}

void
xt_config_free(XtConfig *c)
{
	g_free(c->face); g_free(c->font);
	g_free(c->fg); g_free(c->bg); g_free(c->cursor);
	g_free(c->hl_bg); g_free(c->hl_fg);
	for (int i = 0; i < 16; i++)
		g_free(c->color[i]);
	g_free(c->cursor_shape); g_free(c->term_name); g_free(c->title);
	g_free(c->encoding); g_free(c->word_chars);
	memset(c, 0, sizeof *c);
}

/* ---- value parsers ---------------------------------------------------- */

static gboolean
parse_bool(const char *v, gboolean *out)
{
	if (!g_ascii_strcasecmp(v, "true") || !g_ascii_strcasecmp(v, "yes") ||
	    !g_ascii_strcasecmp(v, "on") || !strcmp(v, "1") ||
	    !g_ascii_strcasecmp(v, "always")) {
		*out = TRUE;
		return TRUE;
	}
	if (!g_ascii_strcasecmp(v, "false") || !g_ascii_strcasecmp(v, "no") ||
	    !g_ascii_strcasecmp(v, "off") || !strcmp(v, "0") ||
	    !g_ascii_strcasecmp(v, "never")) {
		*out = FALSE;
		return TRUE;
	}
	return FALSE;
}

static gboolean
parse_int(const char *v, int *out)
{
	char *end;
	long n = strtol(v, &end, 0);
	if (end == v || *end)
		return FALSE;
	*out = (int) n;
	return TRUE;
}

static gboolean
parse_hexpart(const char *s, size_t n, double *out)
{
	if (n < 1 || n > 4)
		return FALSE;
	char buf[5];
	memcpy(buf, s, n);
	buf[n] = 0;
	char *end;
	unsigned long v = strtoul(buf, &end, 16);
	if (*end)
		return FALSE;
	*out = (double) v / (double) ((1UL << (4 * n)) - 1);
	return TRUE;
}

gboolean
xt_parse_color(const char *spec, double *r, double *g, double *b)
{
	if (!spec)
		return FALSE;
	if (!strncmp(spec, "rgb:", 4)) {
		const char *p1 = strchr(spec + 4, '/');
		const char *p2 = p1 ? strchr(p1 + 1, '/') : NULL;
		if (!p1 || !p2)
			return FALSE;
		return parse_hexpart(spec + 4, p1 - (spec + 4), r) &&
		       parse_hexpart(p1 + 1, p2 - (p1 + 1), g) &&
		       parse_hexpart(p2 + 1, strlen(p2 + 1), b);
	}
	PangoColor pc;
	if (pango_color_parse(&pc, spec)) {
		*r = pc.red / 65535.0;
		*g = pc.green / 65535.0;
		*b = pc.blue / 65535.0;
		return TRUE;
	}
	return FALSE;
}

/* ---- fonts ------------------------------------------------------------ */

char *
xt_font_to_pango(const char *font)
{
	if (!font || !*font)
		return g_strdup("Monospace 10");

	if (font[0] != '-') {
		/* legacy aliases such as "fixed" or "9x15" -> use Monospace */
		int w, h;
		if (!g_ascii_strncasecmp(font, "fixed", 5) ||
		    !g_ascii_strncasecmp(font, "nil2", 4))
			return g_strdup("Monospace 10");
		if (sscanf(font, "%dx%d", &w, &h) == 2 && h > 0)
			return g_strdup_printf("Monospace %dpx", h);
		return g_strdup(font);	/* already a Pango description */
	}

	/* XLFD: -foundry-family-weight-slant-setwidth-addstyle-pixel-point-... */
	char **p = g_strsplit(font, "-", 16);
	guint n = g_strv_length(p);
	char *result;
	if (n < 9) {
		result = g_strdup("Monospace 10");
	} else {
		const char *family = p[2];
		if (!*family || !strcmp(family, "*") ||
		    !g_ascii_strcasecmp(family, "fixed") ||
		    !g_ascii_strcasecmp(family, "clean") ||
		    !g_ascii_strcasecmp(family, "terminal"))
			family = "Monospace";
		GString *s = g_string_new(family);
		if (!g_ascii_strcasecmp(p[3], "bold") ||
		    !g_ascii_strcasecmp(p[3], "demibold"))
			g_string_append(s, " Bold");
		if (p[4][0] == 'i' || p[4][0] == 'o' ||
		    p[4][0] == 'I' || p[4][0] == 'O')
			g_string_append(s, " Italic");
		int px = atoi(p[7]), pt = atoi(p[8]);
		if (pt > 0)
			g_string_append_printf(s, " %g", pt / 10.0);
		else if (px > 0)
			g_string_append_printf(s, " %dpx", px);
		else
			g_string_append(s, " 10");
		result = g_string_free(s, FALSE);
	}
	g_strfreev(p);
	return result;
}

/* ---- option table ----------------------------------------------------- */

typedef enum { T_STR, T_BOOL, T_BOOLINV, T_INT } Type;

typedef struct {
	const char *names;	/* '|' separated, already normalised */
	Type type;
	size_t off;
} Entry;

#define E(n, t, f) { n, t, offsetof(XtConfig, f) }
static const Entry table[] = {
	E("foreground|fg",                         T_STR,  fg),
	E("background|bg",                         T_STR,  bg),
	E("cursorcolor|cursor|cr",                 T_STR,  cursor),
	E("highlightcolor|selectionbackground",    T_STR,  hl_bg),
	E("highlighttextcolor|selectionforeground",T_STR,  hl_fg),
	E("savelines|scrollback|sl",               T_INT,  scrollback),
	E("scrollbar|sb",                          T_BOOL, scrollbar),
	E("scrollbarleft|leftbar",                 T_BOOL, scrollbar_left),
	E("rightscrollbar|rightbar",               T_BOOLINV, scrollbar_left),
	E("loginshell|ls",                         T_BOOL, login_shell),
	E("hold",                                  T_BOOL, hold),
	E("reversevideo|rv",                       T_BOOL, reverse),
	E("audiblebell",                           T_BOOL, audible_bell),
	E("visualbell|vb",                         T_BOOLINV, audible_bell),
	E("boldcolors|boldisbright",               T_BOOL, bold_is_bright),
	E("mouseautohide",                         T_BOOL, autohide),
	E("scrollttyoutput|scrollonoutput",        T_BOOL, scroll_output),
	E("scrollkey|sk|scrollttykeypress|scrollonkeystroke", T_BOOL, scroll_key),
	E("urlmatching",                           T_BOOL, url_match),
	E("sixelgraphics|sixel",                   T_BOOL, sixel),
	E("maximized",                             T_BOOL, maximized),
	E("fullscreen",                            T_BOOL, fullscreen),
	E("cursorshape",                           T_STR,  cursor_shape),
	E("termname|tn",                           T_STR,  term_name),
	E("title",                                 T_STR,  title),
	E("encoding",                              T_STR,  encoding),
	E("wordchars",                             T_STR,  word_chars),
};
#undef E

static gboolean
name_in_list(const char *list, const char *name)
{
	gboolean hit = FALSE;
	char **v = g_strsplit(list, "|", -1);
	for (int i = 0; v[i]; i++)
		if (!strcmp(v[i], name)) {
			hit = TRUE;
			break;
		}
	g_strfreev(v);
	return hit;
}

gboolean
xt_config_set(XtConfig *c, const char *name, const char *value)
{
	gboolean ok = FALSE;
	char *n = norm(name);

	/* special cases */
	if (!strcmp(n, "facename") || !strcmp(n, "fa")) {
		g_free(c->face);
		c->face = g_strdup(value);
		c->font_from_face = TRUE;
		ok = TRUE;
	} else if (!strcmp(n, "facesize") || !strcmp(n, "fs")) {
		double d = g_ascii_strtod(value, NULL);
		if (d > 0) {
			c->face_size = d;
			ok = TRUE;
		}
	} else if (!strcmp(n, "font") || !strcmp(n, "fn")) {
		g_free(c->font);
		c->font = g_strdup(value);
		c->font_from_face = FALSE;
		ok = TRUE;
	} else if (!strcmp(n, "utf8") || !strcmp(n, "u8")) {
		gboolean b;
		if (!g_ascii_strcasecmp(value, "default") || !strcmp(value, "2")) {
			c->utf8 = -1;
			ok = TRUE;
		} else if (parse_bool(value, &b)) {
			c->utf8 = b;
			ok = TRUE;
		}
	} else if (!strcmp(n, "cjkwidth")) {
		int v;
		if (parse_int(value, &v)) {
			c->cjk_width = (v >= 2) ? 2 : 1;
			ok = TRUE;
		}
	} else if (!strcmp(n, "cursorblink") || !strcmp(n, "bc")) {
		gboolean b;
		if (!g_ascii_strcasecmp(value, "system") || !g_ascii_strcasecmp(value, "default")) {
			c->cursor_blink = -1;
			ok = TRUE;
		} else if (parse_bool(value, &b)) {
			c->cursor_blink = b;
			ok = TRUE;
		}
	} else if (!strcmp(n, "pointermode")) {
		int v;
		if (parse_int(value, &v)) {
			c->autohide = (v >= 1);
			ok = TRUE;
		}
	} else if (!strcmp(n, "cursorunderline")) {
		gboolean b;
		if (parse_bool(value, &b)) {
			g_free(c->cursor_shape);
			c->cursor_shape = g_strdup(b ? "underline" : "block");
			ok = TRUE;
		}
	} else if (!strncmp(n, "color", 5) && g_ascii_isdigit(n[5])) {
		int i = atoi(n + 5);
		if (i >= 0 && i < 16) {
			g_free(c->color[i]);
			c->color[i] = g_strdup(value);
			ok = TRUE;
		}
	} else {
		for (guint i = 0; i < G_N_ELEMENTS(table); i++) {
			const Entry *e = &table[i];
			if (!name_in_list(e->names, n))
				continue;
			void *field = (char *) c + e->off;
			if (e->type == T_STR) {
				char **s = field;
				g_free(*s);
				*s = g_strdup(value);
				ok = TRUE;
			} else if (e->type == T_INT) {
				ok = parse_int(value, field);
			} else {
				gboolean b;
				ok = parse_bool(value, &b);
				if (ok)
					*(gboolean *) field = (e->type == T_BOOL) ? b : !b;
			}
			break;
		}
	}
	g_free(n);
	return ok;
}

/* ---- files and X resources ------------------------------------------- */

void
xt_config_load_file(XtConfig *c, const char *path)
{
	GKeyFile *kf = g_key_file_new();
	GError *err = NULL;

	if (!g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, &err)) {
		if (!g_error_matches(err, G_FILE_ERROR, G_FILE_ERROR_NOENT))
			g_printerr("xterm: %s: %s\n", path, err->message);
		g_clear_error(&err);
		g_key_file_free(kf);
		return;
	}
	gsize ng;
	char **groups = g_key_file_get_groups(kf, &ng);
	for (gsize g = 0; g < ng; g++) {
		gsize nk;
		char **keys = g_key_file_get_keys(kf, groups[g], &nk, NULL);
		for (gsize k = 0; keys && k < nk; k++) {
			char *val = g_key_file_get_value(kf, groups[g], keys[k], NULL);
			if (val) {
				g_strstrip(val);
				if (!xt_config_set(c, keys[k], val))
					g_printerr("xterm: %s: ignoring \"%s = %s\"\n",
						   path, keys[k], val);
			}
			g_free(val);
		}
		g_strfreev(keys);
	}
	g_strfreev(groups);
	g_key_file_free(kf);
}

void
xt_config_load_xrm_line(XtConfig *c, const char *line,
			const char *cls, const char *inst)
{
	while (g_ascii_isspace(*line))
		line++;
	if (!*line || *line == '!' || *line == '#')
		return;
	const char *colon = strchr(line, ':');
	if (!colon)
		return;

	char *key = g_strndup(line, colon - line);
	g_strstrip(key);
	char *val = g_strdup(colon + 1);
	g_strstrip(val);

	gboolean match = TRUE;
	if (key[0] != '*' && key[0] != '.') {
		size_t len = strcspn(key, "*.");
		char *first = g_strndup(key, len);
		match = (cls && !strcmp(first, cls)) || (inst && !strcmp(first, inst));
		g_free(first);
	}
	if (match) {
		char *low = g_ascii_strdown(key, -1);
		if (strstr(low, "tek"))
			match = FALSE;	/* Tektronix resources do not apply */
		g_free(low);
	}
	if (match) {
		const char *last = key;
		for (const char *p = key; *p; p++)
			if (*p == '*' || *p == '.')
				last = p + 1;
		xt_config_set(c, last, val);	/* unknown resources are ignored */
	}
	g_free(key);
	g_free(val);
}

void
xt_config_load_xrm_text(XtConfig *c, const char *text,
			const char *cls, const char *inst)
{
	if (!text)
		return;
	char **lines = g_strsplit(text, "\n", -1);
	for (int i = 0; lines[i]; i++)
		xt_config_load_xrm_line(c, lines[i], cls, inst);
	g_strfreev(lines);
}
