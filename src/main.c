/*
 * xterm-vte: GTK 3 and VTE front end with the classic xterm command line
 *
 * Terminal emulation, rendering, selection and the pty are done by the VTE
 * widget. This file provides the window, the option parsing, the shell
 * start up and the glue between them.
 *
 * The window (header bar with copy, paste and find buttons, gear menu,
 * search popover, scroll bar) follows the VTE demo terminal vte-2.91.
 * Its UI definitions are derived from src/app of vte 0.74
 * (GPL-3.0-or-later, Christian Persch). Default colours and font follow
 * vte291-enable-debug-terminal.patch.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "xterm-config.h"
#include "config.h"

#include <errno.h>
#include <locale.h>
#include <pwd.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include <gio/gio.h>
#include <gtk/gtk.h>
#include <vte/vte.h>

#ifdef HAVE_X11
#include <gdk/gdkx.h>
#include <X11/Xlib.h>
#endif

#define XT_DEFAULT_COLS 80
#define XT_DEFAULT_ROWS 24
#define MIN_COLUMNS 16
#define MIN_ROWS 2
#define RES "/net/invisible_island/xterm/ui/"

/* PCRE2 compile flags as used by the VTE demo (avoids a pcre2 header) */
#define XT_PCRE2_CASELESS     0x00000008u
#define XT_PCRE2_MULTILINE    0x00000400u
#define XT_PCRE2_UTF          0x00080000u
#define XT_PCRE2_NO_UTF_CHECK 0x40000000u


typedef struct {
	XtConfig cfg;
	char *cls, *inst;
	GPtrArray *ops;

	GtkApplication *gapp;
	GtkWidget *window, *grid, *term, *scrollbar;
	GtkWidget *find_button, *readonly_emblem;
	GtkClipboard *clipboard;

	/* search popover */
	GtkWidget *popover, *s_entry, *s_prev, *s_next, *s_reveal, *s_close,
		  *s_revealer, *s_case, *s_word, *s_regex, *s_wrap;
	gboolean s_has_regex, s_caseless;
	char *s_pattern;

	char **cmd;		/* argv from -e, or NULL for the user's shell */
	int exit_status;
	GdkWindowState win_state;
	gboolean have_match;
	int want_cols, want_rows;
	gboolean regrid;
	int old_cw, old_ch;
} XtApp;

static XtApp app;

/* ---------------------------------------------------------------------- *
 * command line
 * ---------------------------------------------------------------------- */

typedef enum { OP_SET, OP_XRM } OpKind;
typedef struct { OpKind kind; char *a, *b; } Op;

typedef enum { K_BOOL, K_BOOLINV, K_VALUE, K_IGNORE, K_IGNORE_ARG } Kind;
typedef struct { const char *opt; const char *key; Kind kind; } OptSpec;

static const OptSpec specs[] = {
	{ "sb",  "scrollbar",       K_BOOL },
	{ "ls",  "loginshell",      K_BOOL },
	{ "rv",  "reversevideo",    K_BOOL },
	{ "hold","hold",            K_BOOL },
	{ "bc",  "cursorblink",     K_BOOL },
	{ "vb",  "visualbell",      K_BOOL },
	{ "sk",  "scrollkey",       K_BOOL },
	{ "si",  "scrollttyoutput", K_BOOLINV },
	{ "u8",  "utf8",            K_BOOL },
	{ "maximized", "maximized", K_BOOL },
	{ "fullscreen","fullscreen",K_BOOL },
	{ "cjk_width", "cjkwidth",  K_BOOL },
	{ "fg",  "foreground",      K_VALUE },
	{ "bg",  "background",      K_VALUE },
	{ "cr",  "cursorcolor",     K_VALUE },
	{ "fn",  "font",            K_VALUE },
	{ "font","font",            K_VALUE },
	{ "fa",  "facename",        K_VALUE },
	{ "fs",  "facesize",        K_VALUE },
	{ "T",   "title",           K_VALUE },
	{ "title","title",          K_VALUE },
	{ "sl",  "savelines",       K_VALUE },
	{ "tn",  "termname",        K_VALUE },
	/* accepted for compatibility, no effect with VTE */
	{ "ah",NULL,K_IGNORE }, { "aw",NULL,K_IGNORE }, { "cm",NULL,K_IGNORE },
	{ "cn",NULL,K_IGNORE }, { "dc",NULL,K_IGNORE }, { "im",NULL,K_IGNORE },
	{ "j", NULL,K_IGNORE }, { "l", NULL,K_IGNORE }, { "mb",NULL,K_IGNORE },
	{ "s", NULL,K_IGNORE }, { "sf",NULL,K_IGNORE }, { "sp",NULL,K_IGNORE },
	{ "rw",NULL,K_IGNORE }, { "ai",NULL,K_IGNORE }, { "wf",NULL,K_IGNORE },
	{ "ut",NULL,K_IGNORE }, { "t", NULL,K_IGNORE }, { "mesg",NULL,K_IGNORE },
	{ "geometry",NULL,K_IGNORE_ARG }, { "geom",NULL,K_IGNORE_ARG },
	{ "bd",NULL,K_IGNORE_ARG }, { "bw",NULL,K_IGNORE_ARG },
	{ "b", NULL,K_IGNORE_ARG }, { "fb",NULL,K_IGNORE_ARG },
	{ "fi",NULL,K_IGNORE_ARG }, { "fw",NULL,K_IGNORE_ARG },
	{ "ms",NULL,K_IGNORE_ARG }, { "n", NULL,K_IGNORE_ARG },
	{ "tm",NULL,K_IGNORE_ARG }, { "ti",NULL,K_IGNORE_ARG },
	{ "lf",NULL,K_IGNORE_ARG }, { "selbg",NULL,K_IGNORE_ARG },
};

static void
usage(FILE *out)
{
	fprintf(out,
"usage: xterm [-options ...] [-e command args]\n\n"
"Options (a '+' prefix turns a boolean option off):\n"
"  -display DISPLAY   X server to contact\n"
"  -T TITLE | -title TITLE\n"
"  -fa FACE -fs SIZE  Pango/Xft style font face and point size\n"
"  -fn FONT           font (Pango description or XLFD)\n"
"  -fg COLOR -bg COLOR -cr COLOR\n"
"  -rv                reverse video\n"
"  -sb / -leftbar / -rightbar   scroll bar\n"
"  -sl LINES          lines kept in scrollback\n"
"  -ls                start the shell as a login shell\n"
"  -hold              keep the window after the command exits\n"
"  -bc                blinking cursor\n"
"  -vb                no audible bell\n"
"  -u8 / -k8          UTF-8 / KOI8-R input and output\n"
"  -maximized  -fullscreen\n"
"  -class NAME -name NAME      window class and instance names\n"
"  -tn TERMNAME       value of $TERM (default xterm-256color)\n"
"  -xrm RESOURCE      X resource string, e.g. 'XTerm*scrollBar: true'\n"
"  -e COMMAND ARGS    run COMMAND instead of the shell (must be last)\n"
"  -version, -help\n");
}

static void
print_version(void)
{
	printf("XTerm(%s) - GTK %u.%u.%u, VTE %u.%u.%u\n", XTERM_PATCHLEVEL,
	       gtk_get_major_version(), gtk_get_minor_version(),
	       gtk_get_micro_version(),
	       vte_get_major_version(), vte_get_minor_version(),
	       vte_get_micro_version());
}

static void
add_op(GPtrArray *ops, OpKind k, const char *a, const char *b)
{
	Op *o = g_new0(Op, 1);
	o->kind = k;
	o->a = g_strdup(a);
	o->b = g_strdup(b);
	g_ptr_array_add(ops, o);
}

/* Returns FALSE on error. Fills display, cls, inst, cmd and the ops list. */
static gboolean
parse_args(int argc, char **argv, GPtrArray *ops, char **display,
	   char **cls, char **inst, char ***cmd)
{
	for (int i = 1; i < argc; i++) {
		const char *a = argv[i];
		char sign = a[0];

		if (!strcmp(a, "--help") || !strcmp(a, "-help") || !strcmp(a, "-h")) {
			usage(stdout);
			exit(0);
		}
		if (!strcmp(a, "--version") || !strcmp(a, "-version") ||
		    !strcmp(a, "-v")) {
			print_version();
			exit(0);
		}
		if (!strcmp(a, "-e")) {
			if (i + 1 >= argc) {
				g_printerr("xterm: -e requires a command\n");
				return FALSE;
			}
			*cmd = g_strdupv(&argv[i + 1]);
			return TRUE;
		}
		if (sign != '-' && sign != '+') {
			g_printerr("xterm: unexpected argument \"%s\"\n", a);
			return FALSE;
		}
		const char *name = a + 1;
		if (sign == '-' && name[0] == '-')	/* accept --option too */
			name++;

		if (sign == '-' && !strcmp(name, "k8")) {
			add_op(ops, OP_SET, "encoding", "KOI8-R");
			continue;
		}
		if (sign == '-' && !strcmp(name, "leftbar")) {
			add_op(ops, OP_SET, "scrollbarleft", "true");
			continue;
		}
		if (sign == '-' && !strcmp(name, "rightbar")) {
			add_op(ops, OP_SET, "scrollbarleft", "false");
			continue;
		}
		if (sign == '-' && (!strcmp(name, "display") || !strcmp(name, "class") ||
				    !strcmp(name, "name") || !strcmp(name, "xrm") ||
				    !strcmp(name, "into") || !strcmp(name, "S"))) {
			if (!strcmp(name, "into") || !strcmp(name, "S")) {
				g_printerr("xterm: -%s is not supported by the VTE build\n", name);
				return FALSE;
			}
			if (i + 1 >= argc) {
				g_printerr("xterm: option -%s requires an argument\n", name);
				return FALSE;
			}
			const char *val = argv[++i];
			if (!strcmp(name, "display")) {
				g_free(*display);
				*display = g_strdup(val);
			} else if (!strcmp(name, "class")) {
				g_free(*cls);
				*cls = g_strdup(val);
			} else if (!strcmp(name, "name")) {
				g_free(*inst);
				*inst = g_strdup(val);
			} else {
				add_op(ops, OP_XRM, val, NULL);
			}
			continue;
		}

		const OptSpec *sp = NULL;
		for (guint k = 0; k < G_N_ELEMENTS(specs); k++)
			if (!strcmp(specs[k].opt, name)) {
				sp = &specs[k];
				break;
			}
		if (!sp) {
			g_printerr("xterm: bad command line option \"%s\"\n\n", a);
			usage(stderr);
			return FALSE;
		}
		switch (sp->kind) {
		case K_BOOL:
		case K_BOOLINV: {
			gboolean on = (sign == '-');
			if (sp->kind == K_BOOLINV)
				on = !on;
			if (!strcmp(sp->key, "cjkwidth"))
				add_op(ops, OP_SET, sp->key, (sign == '-') ? "2" : "1");
			else
				add_op(ops, OP_SET, sp->key, on ? "true" : "false");
			break;
		}
		case K_VALUE:
			if (i + 1 >= argc) {
				g_printerr("xterm: option %s requires an argument\n", a);
				return FALSE;
			}
			add_op(ops, OP_SET, sp->key, argv[++i]);
			break;
		case K_IGNORE_ARG:
			i++;
			/* fall through */
		case K_IGNORE:
			g_printerr("xterm: option %s has no effect in the VTE build\n", a);
			break;
		}
	}
	return TRUE;
}

/* ---------------------------------------------------------------------- *
 * appearance
 * ---------------------------------------------------------------------- */

static gboolean
to_rgba(const char *spec, GdkRGBA *out)
{
	double r, g, b;
	if (!xt_parse_color(spec, &r, &g, &b))
		return FALSE;
	out->red = r; out->green = g; out->blue = b; out->alpha = 1.0;
	return TRUE;
}

static void
apply_colors(XtApp *a)
{
	static const char *const xterm_pal[16] = {
		"#000000", "#cd0000", "#00cd00", "#cdcd00",
		"#0000ee", "#cd00cd", "#00cdcd", "#e5e5e5",
		"#7f7f7f", "#ff0000", "#00ff00", "#ffff00",
		"#5c5cff", "#ff00ff", "#00ffff", "#ffffff"
	};
	XtConfig *c = &a->cfg;
	GdkRGBA fg, bg, pal[16], tmp;
	gboolean custom = FALSE;

	if (!to_rgba(c->fg, &fg)) to_rgba("#ffffff", &fg);
	if (!to_rgba(c->bg, &bg)) to_rgba("#000000", &bg);
	for (int i = 0; i < 16; i++) {
		const char *spec = c->color[i];
		if (spec)
			custom = TRUE;
		if (!spec || !to_rgba(spec, &pal[i]))
			to_rgba(xterm_pal[i], &pal[i]);
	}
	if (c->reverse) {
		tmp = fg; fg = bg; bg = tmp;
	}
	VteTerminal *t = VTE_TERMINAL(a->term);
	/* No palette: keep VTE's built-in one, as the demo terminal does. */
	vte_terminal_set_colors(t, &fg, &bg, custom ? pal : NULL, custom ? 16 : 0);

	if (c->cursor && to_rgba(c->cursor, &tmp))
		vte_terminal_set_color_cursor(t, &tmp);
	if (c->hl_bg && to_rgba(c->hl_bg, &tmp))
		vte_terminal_set_color_highlight(t, &tmp);
	if (c->hl_fg && to_rgba(c->hl_fg, &tmp))
		vte_terminal_set_color_highlight_foreground(t, &tmp);
}

static void
apply_font(XtApp *a)
{
	XtConfig *c = &a->cfg;
	char *desc;
	if (c->font_from_face)
		desc = g_strdup_printf("%s %g", c->face, c->face_size);
	else
		desc = xt_font_to_pango(c->font);
	PangoFontDescription *fd = pango_font_description_from_string(desc);
	vte_terminal_set_font(VTE_TERMINAL(a->term), fd);
	pango_font_description_free(fd);
	g_free(desc);
}

G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static void
apply_encoding(XtApp *a)
{
	XtConfig *c = &a->cfg;
	const char *enc = NULL;
	const char *locale_cs = NULL;

	if (c->encoding && *c->encoding)
		enc = c->encoding;
	else if (c->utf8 == 1)
		enc = "UTF-8";
	else if (c->utf8 != 1 && !g_get_charset(&locale_cs) &&
		 g_ascii_strcasecmp(locale_cs, "ANSI_X3.4-1968"))
		enc = locale_cs;	/* for example ISO-8859-1, the plain C locale stays UTF-8 */

	if (enc && g_ascii_strcasecmp(enc, "UTF-8") && g_ascii_strcasecmp(enc, "UTF8")) {
		GError *err = NULL;
		if (!vte_terminal_set_encoding(VTE_TERMINAL(a->term), enc, &err)) {
			g_printerr("xterm: cannot use encoding %s: %s\n", enc,
				   err ? err->message : "unknown error");
			g_clear_error(&err);
		}
	}
}
G_GNUC_END_IGNORE_DEPRECATIONS

static void
apply_behaviour(XtApp *a)
{
	XtConfig *c = &a->cfg;
	VteTerminal *t = VTE_TERMINAL(a->term);
	VteCursorShape shape = VTE_CURSOR_SHAPE_BLOCK;

	if (!g_ascii_strcasecmp(c->cursor_shape, "underline"))
		shape = VTE_CURSOR_SHAPE_UNDERLINE;
	else if (!g_ascii_strcasecmp(c->cursor_shape, "ibeam") ||
		 !g_ascii_strcasecmp(c->cursor_shape, "bar"))
		shape = VTE_CURSOR_SHAPE_IBEAM;

	vte_terminal_set_cursor_shape(t, shape);
	vte_terminal_set_cursor_blink_mode(t, c->cursor_blink < 0 ? VTE_CURSOR_BLINK_SYSTEM :
		c->cursor_blink ? VTE_CURSOR_BLINK_ON : VTE_CURSOR_BLINK_OFF);
	vte_terminal_set_scrollback_lines(t, c->scrollback);
	vte_terminal_set_audible_bell(t, c->audible_bell);
	vte_terminal_set_bold_is_bright(t, c->bold_is_bright);
	vte_terminal_set_mouse_autohide(t, c->autohide);
	vte_terminal_set_scroll_on_output(t, c->scroll_output);
	vte_terminal_set_scroll_on_keystroke(t, c->scroll_key);
	vte_terminal_set_cjk_ambiguous_width(t, c->cjk_width);
	vte_terminal_set_word_char_exceptions(t, c->word_chars);
	vte_terminal_set_allow_hyperlink(t, TRUE);
	vte_terminal_set_rewrap_on_resize(t, TRUE);
	if (c->sixel && vte_get_features() && strstr(vte_get_features(), "+SIXEL"))
		vte_terminal_set_enable_sixel(t, TRUE);
	apply_encoding(a);
}


/* ---------------------------------------------------------------------- *
 * window geometry (aware of the client-side decorated header bar)
 * ---------------------------------------------------------------------- */

static void
update_geometry(XtApp *a)
{
	VteTerminal *t = VTE_TERMINAL(a->term);
	int cols = vte_terminal_get_column_count(t);
	int rows = vte_terminal_get_row_count(t);
	int cw = vte_terminal_get_char_width(t);
	int ch = vte_terminal_get_char_height(t);
	GtkRequisition contents;
	GdkGeometry h;

	/* Hints before the first map would use a base size without header bar and
	 * shadow, and GTK would then round the initial height down to whole
	 * cells, silently dropping a row.  So wait until the window is mapped. */
	if (cw <= 0 || ch <= 0 || !gtk_widget_get_mapped(a->window))
		return;

	/* Same method as the VTE demo (vteapp_window_update_geometry in app.cc).
	 * chrome is the natural size of the content grid minus the cells.
	 * csd is the toplevel allocation minus the content allocation, that is
	 * the header bar and the shadow. It is only known once the window is
	 * mapped, which is why the hints are not set earlier. */
	gtk_widget_get_preferred_size(a->grid, NULL, &contents);
	int chrome_w = contents.width - cw * cols;
	int chrome_h = contents.height - ch * rows;
	int csd_w = 0, csd_h = 0;

	if (gtk_widget_get_mapped(a->window)) {
		GtkAllocation top, inner;
		gtk_widget_get_allocation(a->window, &top);
		gtk_widget_get_allocation(a->grid, &inner);
		csd_w = MAX(top.width - inner.width, 0);
		csd_h = MAX(top.height - inner.height, 0);
	}
	h.base_width  = csd_w + chrome_w;
	h.base_height = csd_h + chrome_h;
	h.width_inc   = cw;
	h.height_inc  = ch;
	h.min_width   = h.base_width  + cw * MIN_COLUMNS;
	h.min_height  = h.base_height + ch * MIN_ROWS;
	gtk_window_set_geometry_hints(GTK_WINDOW(a->window), NULL, &h,
				      GDK_HINT_RESIZE_INC | GDK_HINT_BASE_SIZE |
				      GDK_HINT_MIN_SIZE);
}

static void
zoom(XtApp *a, double factor, gboolean reset)
{
	VteTerminal *t = VTE_TERMINAL(a->term);
	double old = vte_terminal_get_font_scale(t);
	double s = CLAMP(reset ? 1.0 : old * factor, 0.25, 4.0);

	if (s == old)
		return;
	/* Keep the grid: on char-size-changed the window is resized by
	 * cells * (new cell size - old cell size). */
	a->want_cols = vte_terminal_get_column_count(t);
	a->want_rows = vte_terminal_get_row_count(t);
	a->old_cw = vte_terminal_get_char_width(t);
	a->old_ch = vte_terminal_get_char_height(t);
	a->regrid = TRUE;
	vte_terminal_set_font_scale(t, s);
}

/* ---------------------------------------------------------------------- *
 * VTE signals
 * ---------------------------------------------------------------------- */

static void
on_char_size_changed(VteTerminal *t, guint w, guint h, gpointer data)
{
	XtApp *a = data;
	(void) t;
	update_geometry(a);
	if (a->regrid) {
		a->regrid = FALSE;
		if (!(a->win_state & (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_FULLSCREEN |
				      GDK_WINDOW_STATE_TILED))) {
			int ww, wh;
			gtk_window_get_size(GTK_WINDOW(a->window), &ww, &wh);
			gtk_window_resize(GTK_WINDOW(a->window),
				ww + a->want_cols * ((int) w - a->old_cw),
				wh + a->want_rows * ((int) h - a->old_ch));
		}
	}
}

static void on_increase_font(VteTerminal *t, gpointer d) { (void) t; zoom(d, 1.2, FALSE); }
static void on_decrease_font(VteTerminal *t, gpointer d) { (void) t; zoom(d, 1.0 / 1.2, FALSE); }

static void
on_title_changed(VteTerminal *t, gpointer data)
{
	XtApp *a = data;
	const char *title = vte_terminal_get_window_title(t);
	if (title && *title)
		gtk_window_set_title(GTK_WINDOW(a->window), title);
	else if (a->cfg.title)
		gtk_window_set_title(GTK_WINDOW(a->window), a->cfg.title);
	else
		gtk_window_set_title(GTK_WINDOW(a->window), "xterm");
}

static void
on_child_exited(VteTerminal *t, int status, gpointer data)
{
	XtApp *a = data;
	(void) t;
	if (WIFEXITED(status))
		a->exit_status = WEXITSTATUS(status);
	else if (WIFSIGNALED(status))
		a->exit_status = 128 + WTERMSIG(status);
	if (!a->cfg.hold)
		gtk_widget_destroy(a->window);	/* last window: application quits */
}

static void
on_spawn_done(VteTerminal *t, GPid pid, GError *err, gpointer data)
{
	XtApp *a = data;
	(void) t;
	if (err || pid < 0) {
		g_printerr("xterm: cannot run %s: %s\n",
			   a->cmd ? a->cmd[0] : "shell", err ? err->message : "failed");
		a->exit_status = 1;
		gtk_widget_destroy(a->window);
	}
}

static void
on_selection_changed(VteTerminal *t, gpointer data)
{
	XtApp *a = data;
	GAction *act = g_action_map_lookup_action(G_ACTION_MAP(a->window), "copy");
	g_simple_action_set_enabled(G_SIMPLE_ACTION(act), vte_terminal_get_has_selection(t));
}

static void
update_paste_sensitivity(XtApp *a)
{
	gboolean can_paste = FALSE;
	GdkAtom *targets;
	int n;
	if (gtk_clipboard_wait_for_targets(a->clipboard, &targets, &n)) {
		can_paste = gtk_targets_include_text(targets, n);
		g_free(targets);
	}
	GAction *act = g_action_map_lookup_action(G_ACTION_MAP(a->window), "paste");
	g_simple_action_set_enabled(G_SIMPLE_ACTION(act), can_paste);
}

static void
on_clipboard_owner_change(GtkClipboard *c, GdkEvent *ev, gpointer data)
{
	(void) c; (void) ev;
	update_paste_sensitivity(data);
}

static gboolean
on_window_state(GtkWidget *w, GdkEventWindowState *ev, gpointer data)
{
	XtApp *a = data;
	(void) w;
	a->win_state = ev->new_window_state;
	if (ev->changed_mask & GDK_WINDOW_STATE_FULLSCREEN) {
		GAction *act = g_action_map_lookup_action(G_ACTION_MAP(a->window), "fullscreen");
		g_simple_action_set_state(G_SIMPLE_ACTION(act), g_variant_new_boolean(
			!!(ev->new_window_state & GDK_WINDOW_STATE_FULLSCREEN)));
	}
	return FALSE;
}

/* ---------------------------------------------------------------------- *
 * actions
 * ---------------------------------------------------------------------- */

static void
act_copy(GSimpleAction *act, GVariant *p, gpointer d)
{
	XtApp *a = d;
	const char *f = g_variant_get_string(p, NULL);
	(void) act;
	vte_terminal_copy_clipboard_format(VTE_TERMINAL(a->term),
		g_str_equal(f, "html") ? VTE_FORMAT_HTML : VTE_FORMAT_TEXT);
}

static void
act_paste(GSimpleAction *act, GVariant *p, gpointer d)
{
	(void) act; (void) p;
	vte_terminal_paste_clipboard(VTE_TERMINAL(((XtApp *) d)->term));
}

static void
act_reset(GSimpleAction *act, GVariant *p, gpointer d)
{
	(void) act;
	vte_terminal_reset(VTE_TERMINAL(((XtApp *) d)->term), TRUE, g_variant_get_boolean(p));
}

static void
act_find(GSimpleAction *act, GVariant *p, gpointer d)
{
	(void) act; (void) p;
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(((XtApp *) d)->find_button), TRUE);
}

static void
act_fullscreen_state(GSimpleAction *act, GVariant *state, gpointer d)
{
	XtApp *a = d;
	(void) act;
	if (!gtk_widget_get_realized(a->window))
		return;
	if (g_variant_get_boolean(state))
		gtk_window_fullscreen(GTK_WINDOW(a->window));
	else
		gtk_window_unfullscreen(GTK_WINDOW(a->window));
	/* the window-state handler updates the action's real state */
}

static void
act_new(GSimpleAction *act, GVariant *p, gpointer d)
{
	GError *err = NULL;
	char *self = g_file_read_link("/proc/self/exe", NULL);
	char *argv[] = { self ? self : (char *) "xterm", NULL };
	(void) act; (void) p; (void) d;
	if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD |
			   G_SPAWN_STDOUT_TO_DEV_NULL, NULL, NULL, NULL, &err)) {
		g_printerr("xterm: cannot start a new terminal: %s\n", err->message);
		g_clear_error(&err);
	}
	g_free(self);
}

static void
on_input_enabled_state(GAction *action, GParamSpec *ps, gpointer d)
{
	XtApp *a = d;
	GVariant *st = g_action_get_state(action);
	(void) ps;
	gtk_widget_set_visible(a->readonly_emblem, !g_variant_get_boolean(st));
	g_variant_unref(st);
}

static void
open_uri(XtApp *a, const char *uri)
{
	GError *err = NULL;
	if (!gtk_show_uri_on_window(GTK_WINDOW(a->window), uri,
				    gtk_get_current_event_time(), &err)) {
		g_printerr("xterm: cannot open %s: %s\n", uri, err->message);
		g_clear_error(&err);
	}
}

/* ---------------------------------------------------------------------- *
 * search popover (logic of the VTE demo's VteappSearchPopover)
 * ---------------------------------------------------------------------- */

static void
search_update_sensitivity(XtApp *a)
{
	gtk_widget_set_sensitive(a->s_next, a->s_has_regex);
	gtk_widget_set_sensitive(a->s_prev, a->s_has_regex);
}

static void
search_update_regex(XtApp *a)
{
	const char *text = gtk_entry_get_text(GTK_ENTRY(a->s_entry));
	gboolean caseless = !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->s_case));
	char *pattern;

	if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->s_regex)))
		pattern = g_strdup(text);
	else
		pattern = g_regex_escape_string(text, -1);
	if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->s_word))) {
		char *tmp = g_strdup_printf("\\b%s\\b", pattern);
		g_free(pattern);
		pattern = tmp;
	}

	if (caseless == a->s_caseless && !g_strcmp0(pattern, a->s_pattern)) {
		g_free(pattern);
		return;
	}
	a->s_caseless = caseless;
	g_free(a->s_pattern);
	a->s_pattern = g_strdup(pattern);
	a->s_has_regex = FALSE;

	if (text[0]) {
		GError *err = NULL;
		guint32 flags = XT_PCRE2_UTF | XT_PCRE2_NO_UTF_CHECK | XT_PCRE2_MULTILINE;
		if (caseless)
			flags |= XT_PCRE2_CASELESS;
		VteRegex *re = vte_regex_new_for_search(pattern, -1, flags, &err);
		vte_terminal_search_set_regex(VTE_TERMINAL(a->term), re, 0);
		if (re) {
			a->s_has_regex = TRUE;
			gtk_widget_set_tooltip_text(a->s_entry, NULL);
			vte_regex_unref(re);
		} else {
			gtk_widget_set_tooltip_text(a->s_entry, err->message);
			g_clear_error(&err);
		}
	} else {
		vte_terminal_search_set_regex(VTE_TERMINAL(a->term), NULL, 0);
		gtk_widget_set_tooltip_text(a->s_entry, NULL);
	}
	g_free(pattern);
	search_update_sensitivity(a);
}

static void s_forward(gpointer d)  { vte_terminal_search_find_next(VTE_TERMINAL(((XtApp *) d)->term)); }
static void s_backward(gpointer d) { vte_terminal_search_find_previous(VTE_TERMINAL(((XtApp *) d)->term)); }
static void s_changed(gpointer d)  { search_update_regex(d); }
static void s_hide(gpointer d)     { gtk_widget_hide(((XtApp *) d)->popover); }

static void
s_wrap_toggled(GtkToggleButton *b, gpointer d)
{
	vte_terminal_search_set_wrap_around(VTE_TERMINAL(((XtApp *) d)->term),
					    gtk_toggle_button_get_active(b));
}

static void
s_popover_closed(GtkPopover *p, gpointer d)
{
	XtApp *a = d;
	(void) p;
	if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->find_button)))
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->find_button), FALSE);
}

static void
find_button_toggled(GtkToggleButton *b, gpointer d)
{
	XtApp *a = d;
	gboolean on = gtk_toggle_button_get_active(b);
	if (gtk_widget_get_visible(a->popover) != on)
		gtk_widget_set_visible(a->popover, on);
}

static void
build_search_popover(XtApp *a)
{
	GtkBuilder *b = gtk_builder_new_from_resource(RES "search-popover.ui");
#define W(n) GTK_WIDGET(gtk_builder_get_object(b, n))
	a->popover  = W("search_popover");
	a->s_entry  = W("search_entry");
	a->s_prev   = W("search_prev_button");
	a->s_next   = W("search_next_button");
	a->s_reveal = W("reveal_button");
	a->s_close  = W("close_button");
	a->s_revealer = W("revealer");
	a->s_case   = W("match_case_checkbutton");
	a->s_word   = W("entire_word_checkbutton");
	a->s_regex  = W("regex_checkbutton");
	a->s_wrap   = W("wrap_around_checkbutton");
#undef W
	g_object_ref_sink(a->popover);
	g_object_unref(b);
	gtk_popover_set_relative_to(GTK_POPOVER(a->popover), a->find_button);

	g_signal_connect_swapped(a->s_close, "clicked", G_CALLBACK(s_hide), a);
	g_object_bind_property(a->s_reveal, "active", a->s_revealer, "reveal-child",
			       G_BINDING_DEFAULT | G_BINDING_SYNC_CREATE);
	g_signal_connect_swapped(a->s_entry, "next-match", G_CALLBACK(s_forward), a);
	g_signal_connect_swapped(a->s_entry, "previous-match", G_CALLBACK(s_backward), a);
	g_signal_connect_swapped(a->s_entry, "search-changed", G_CALLBACK(s_changed), a);
	g_signal_connect_swapped(a->s_next, "clicked", G_CALLBACK(s_forward), a);
	g_signal_connect_swapped(a->s_prev, "clicked", G_CALLBACK(s_backward), a);
	g_signal_connect_swapped(a->s_case, "toggled", G_CALLBACK(s_changed), a);
	g_signal_connect_swapped(a->s_word, "toggled", G_CALLBACK(s_changed), a);
	g_signal_connect_swapped(a->s_regex, "toggled", G_CALLBACK(s_changed), a);
	g_signal_connect(a->s_wrap, "toggled", G_CALLBACK(s_wrap_toggled), a);
	g_signal_connect(a->popover, "closed", G_CALLBACK(s_popover_closed), a);
	g_signal_connect(a->find_button, "toggled", G_CALLBACK(find_button_toggled), a);
	search_update_sensitivity(a);
}

/* ---------------------------------------------------------------------- *
 * input: shortcuts and links (no context menu, as in classic xterm)
 * ---------------------------------------------------------------------- */

static char *
link_at_event(XtApp *a, GdkEvent *ev)
{
	VteTerminal *t = VTE_TERMINAL(a->term);
	char *l = vte_terminal_hyperlink_check_event(t, ev);
	if (!l && a->have_match)
		l = vte_terminal_match_check_event(t, ev, NULL);
	return l;
}

static gboolean
on_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data)
{
	XtApp *a = data;
	VteTerminal *t = VTE_TERMINAL(a->term);
	guint mods = ev->state & gtk_accelerator_get_default_mod_mask();
	guint kv = gdk_keyval_to_lower(ev->keyval);
	(void) w;

	if (mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
		switch (kv) {
		case GDK_KEY_c:
			vte_terminal_copy_clipboard_format(t, VTE_FORMAT_TEXT);
			return TRUE;
		case GDK_KEY_v:
			vte_terminal_paste_clipboard(t);
			return TRUE;
		case GDK_KEY_a:
			vte_terminal_select_all(t);
			return TRUE;
		case GDK_KEY_f:
			gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->find_button), TRUE);
			return TRUE;
		/* The keypad plus and minus are handled by VTE itself. */
		case GDK_KEY_plus: case GDK_KEY_equal:
			zoom(a, 1.2, FALSE);
			return TRUE;
		case GDK_KEY_minus: case GDK_KEY_underscore:
			zoom(a, 1.0 / 1.2, FALSE);
			return TRUE;
		case GDK_KEY_0: case GDK_KEY_parenright: case GDK_KEY_KP_0:
			zoom(a, 1.0, TRUE);
			return TRUE;
		}
	} else if (mods == GDK_SHIFT_MASK && ev->keyval == GDK_KEY_Insert) {
		vte_terminal_paste_primary(t);
		return TRUE;
	} else if (mods == GDK_CONTROL_MASK && ev->keyval == GDK_KEY_Insert) {
		vte_terminal_copy_clipboard_format(t, VTE_FORMAT_TEXT);
		return TRUE;
	}
	return FALSE;
}

static gboolean
on_button_press(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
	XtApp *a = data;
	guint mods = ev->state & gtk_accelerator_get_default_mod_mask();
	(void) w;

	/* No context menu: classic xterm has none (its menus are Ctrl+click).
	 * Ctrl+left click opens the link under the pointer. */
	if (ev->type == GDK_BUTTON_PRESS && ev->button == GDK_BUTTON_PRIMARY &&
	    mods == GDK_CONTROL_MASK) {
		char *l = link_at_event(a, (GdkEvent *) ev);
		if (l) {
			open_uri(a, l);
			g_free(l);
			return TRUE;
		}
	}
	return FALSE;
}

/* ---------------------------------------------------------------------- *
 * child process
 * ---------------------------------------------------------------------- */

static const char *
find_shell(void)
{
	const char *sh = g_getenv("SHELL");
	if (sh && *sh)
		return sh;
	struct passwd *pw = getpwuid(getuid());
	if (pw && pw->pw_shell && *pw->pw_shell)
		return pw->pw_shell;
	return "/bin/sh";
}

static void
spawn_child(XtApp *a)
{
	XtConfig *c = &a->cfg;
	char **argv;
	GSpawnFlags flags = G_SPAWN_SEARCH_PATH;
	const char *shell = find_shell();

	char **env = g_get_environ();
	env = g_environ_setenv(env, "TERM", c->term_name, TRUE);
	env = g_environ_setenv(env, "COLORTERM", "truecolor", TRUE);
	env = g_environ_setenv(env, "XTERM_VERSION", "XTerm(" XTERM_PATCHLEVEL ")", TRUE);
	env = g_environ_setenv(env, "XTERM_SHELL", shell, TRUE);
	const char *loc = setlocale(LC_CTYPE, NULL);
	if (loc)
		env = g_environ_setenv(env, "XTERM_LOCALE", loc, TRUE);
	env = g_environ_unsetenv(env, "COLUMNS");
	env = g_environ_unsetenv(env, "LINES");
	env = g_environ_unsetenv(env, "TERMCAP");
#ifdef HAVE_X11
	GdkWindow *gw = gtk_widget_get_window(a->window);
	if (gw && GDK_IS_X11_WINDOW(gw)) {
		char *id = g_strdup_printf("%lu", (unsigned long) GDK_WINDOW_XID(gw));
		env = g_environ_setenv(env, "WINDOWID", id, TRUE);
		g_free(id);
	}
#endif

	if (a->cmd) {
		argv = a->cmd;
	} else if (c->login_shell) {
		char *base = g_path_get_basename(shell);
		char *arg0 = g_strconcat("-", base, NULL);
		argv = g_new0(char *, 3);
		argv[0] = g_strdup(shell);
		argv[1] = arg0;
		g_free(base);
		flags |= G_SPAWN_FILE_AND_ARGV_ZERO;
	} else {
		argv = g_new0(char *, 2);
		argv[0] = g_strdup(shell);
	}

	vte_terminal_spawn_async(VTE_TERMINAL(a->term), VTE_PTY_DEFAULT, NULL,
				 argv, env, flags, NULL, NULL, NULL, -1, NULL,
				 on_spawn_done, a);
	g_strfreev(env);
}

/* ---------------------------------------------------------------------- *
 * configuration loading
 * ---------------------------------------------------------------------- */

static void
load_all_config(XtApp *a, GPtrArray *ops)
{
	XtConfig *c = &a->cfg;
	const char *over = g_getenv("XTERM_CONFIG");

	if (over) {
		xt_config_load_file(c, over);
	} else {
		char *sys = g_build_filename(XTERM_SYSCONFDIR, "xterm.conf", NULL);
		char *usr = g_build_filename(g_get_user_config_dir(), "xterm", "xterm.conf", NULL);
		xt_config_load_file(c, sys);
		xt_config_load_file(c, usr);
		g_free(sys);
		g_free(usr);
	}

#ifdef HAVE_X11
	GdkDisplay *gd = gdk_display_get_default();
	if (gd && GDK_IS_X11_DISPLAY(gd)) {
		const char *rm = XResourceManagerString(GDK_DISPLAY_XDISPLAY(gd));
		xt_config_load_xrm_text(c, rm, a->cls, a->inst);
	}
#endif

	for (guint i = 0; i < ops->len; i++) {
		Op *o = g_ptr_array_index(ops, i);
		if (o->kind == OP_XRM)
			xt_config_load_xrm_line(c, o->a, a->cls, a->inst);
		else if (!xt_config_set(c, o->a, o->b))
			g_printerr("xterm: invalid value \"%s\" for %s\n", o->b, o->a);
	}
}

/* ---------------------------------------------------------------------- *
 * application
 * ---------------------------------------------------------------------- */

static void
add_dingus(XtApp *a)
{
	static const char *const dingus[] = {
		"(((gopher|news|telnet|nntp|file|http|ftp|https)://)|(www|ftp)[-A-Za-z0-9]*\\.)[-A-Za-z0-9\\.]+(:[0-9]*)?",
		"(((gopher|news|telnet|nntp|file|http|ftp|https)://)|(www|ftp)[-A-Za-z0-9]*\\.)[-A-Za-z0-9\\.]+(:[0-9]*)?/[-A-Za-z0-9_\\$\\.\\+\\!\\*\\(\\),;:@&=\\?/~\\#\\%]*[^]'\\.}>\\) ,\\\"]",
		NULL
	};
	const guint32 flags = XT_PCRE2_UTF | XT_PCRE2_NO_UTF_CHECK |
			      XT_PCRE2_MULTILINE | XT_PCRE2_CASELESS;

	for (int i = 0; dingus[i]; i++) {
		GError *err = NULL;
		VteRegex *re = vte_regex_new_for_match(dingus[i], -1, flags, &err);
		if (!re) {
			g_printerr("xterm: URL matching: %s\n", err->message);
			g_clear_error(&err);
			continue;
		}
		int tag = vte_terminal_match_add_regex(VTE_TERMINAL(a->term), re, 0);
		vte_terminal_match_set_cursor_name(VTE_TERMINAL(a->term), tag, "pointer");
		vte_regex_unref(re);
		a->have_match = TRUE;
	}
}


/* First map: the real decoration size is known now, set the size hints. */
static gboolean
on_map(GtkWidget *w, GdkEvent *ev, gpointer data)
{
	(void) w; (void) ev;
	update_geometry(data);
	return FALSE;
}

static void
on_activate(GApplication *gapp, gpointer data)
{
	XtApp *a = data;
	XtConfig *c = &a->cfg;

	/* ----- window from the VTE demo's UI definition ----- */
	GtkBuilder *b = gtk_builder_new();
	gtk_builder_set_application(b, GTK_APPLICATION(gapp));
	GError *err = NULL;
	if (!gtk_builder_add_from_resource(b, RES "window.ui", &err)) {
		g_printerr("xterm: cannot load UI: %s\n", err->message);
		a->exit_status = 1;
		return;
	}
	a->window = GTK_WIDGET(gtk_builder_get_object(b, "window"));
	a->grid = GTK_WIDGET(gtk_builder_get_object(b, "window_grid"));
	a->scrollbar = GTK_WIDGET(gtk_builder_get_object(b, "scrollbar"));
	a->find_button = GTK_WIDGET(gtk_builder_get_object(b, "find_button"));
	a->readonly_emblem = GTK_WIDGET(gtk_builder_get_object(b, "readonly_emblem"));
	g_object_unref(b);
	/* keeps the application (and process) alive while the window exists */
	if (!gtk_window_get_application(GTK_WINDOW(a->window)))
		gtk_application_add_window(GTK_APPLICATION(gapp), GTK_WINDOW(a->window));

	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	gtk_window_set_wmclass(GTK_WINDOW(a->window), a->inst, a->cls);
	G_GNUC_END_IGNORE_DEPRECATIONS

	/* ----- terminal ----- */
	a->term = vte_terminal_new();
	gtk_widget_set_hexpand(a->term, TRUE);
	gtk_widget_set_vexpand(a->term, TRUE);
	gtk_range_set_adjustment(GTK_RANGE(a->scrollbar),
		gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(a->term)));
	if (c->scrollbar_left) {
		gtk_container_child_set(GTK_CONTAINER(a->grid), a->scrollbar, "left-attach", 0, NULL);
		gtk_grid_attach(GTK_GRID(a->grid), a->term, 1, 0, 1, 1);
	} else {
		gtk_grid_attach(GTK_GRID(a->grid), a->term, 0, 0, 1, 1);
	}
	gtk_widget_set_halign(a->term, GTK_ALIGN_FILL);
	gtk_widget_set_valign(a->term, GTK_ALIGN_FILL);
	gtk_widget_show(a->term);
	gtk_widget_set_visible(a->scrollbar, c->scrollbar);

	apply_colors(a);
	apply_font(a);
	apply_behaviour(a);
	add_dingus(a);
	if (!c->url_match) {
		vte_terminal_match_remove_all(VTE_TERMINAL(a->term));
		a->have_match = FALSE;
	}

	/* ----- actions ----- */
	static const GActionEntry win_entries[] = {
		{ "copy",       act_copy,       "s",  NULL,    NULL },
		{ "paste",      act_paste,      NULL, NULL,    NULL },
		{ "reset",      act_reset,      "b",  NULL,    NULL },
		{ "find",       act_find,       NULL, NULL,    NULL },
		{ "fullscreen", NULL,           NULL, "false", act_fullscreen_state },
	};
	static const GActionEntry app_entries[] = {
		{ "new", act_new, NULL, NULL, NULL },
	};
	g_action_map_add_action_entries(G_ACTION_MAP(a->window), win_entries,
					G_N_ELEMENTS(win_entries), a);
	g_action_map_add_action_entries(G_ACTION_MAP(gapp), app_entries,
					G_N_ELEMENTS(app_entries), a);
	GSimpleAction *input = (GSimpleAction *) g_property_action_new("input-enabled",
		a->term, "input-enabled");
	g_action_map_add_action(G_ACTION_MAP(a->window), G_ACTION(input));
	g_signal_connect(input, "notify::state", G_CALLBACK(on_input_enabled_state), a);
	g_object_unref(input);

	a->clipboard = gtk_widget_get_clipboard(a->window, GDK_SELECTION_CLIPBOARD);
	g_signal_connect(a->clipboard, "owner-change", G_CALLBACK(on_clipboard_owner_change), a);
	build_search_popover(a);
	update_paste_sensitivity(a);
	on_selection_changed(VTE_TERMINAL(a->term), a);

	/* ----- signals ----- */
	g_signal_connect(a->term, "char-size-changed", G_CALLBACK(on_char_size_changed), a);
	g_signal_connect(a->term, "window-title-changed", G_CALLBACK(on_title_changed), a);
	g_signal_connect(a->term, "child-exited", G_CALLBACK(on_child_exited), a);
	g_signal_connect(a->term, "selection-changed", G_CALLBACK(on_selection_changed), a);
	g_signal_connect(a->term, "increase-font-size", G_CALLBACK(on_increase_font), a);
	g_signal_connect(a->term, "decrease-font-size", G_CALLBACK(on_decrease_font), a);
	g_signal_connect(a->term, "button-press-event", G_CALLBACK(on_button_press), a);
	g_signal_connect(a->window, "key-press-event", G_CALLBACK(on_key_press), a);
	g_signal_connect(a->window, "window-state-event", G_CALLBACK(on_window_state), a);
	g_signal_connect(a->window, "map-event", G_CALLBACK(on_map), a);

	/* ----- title ----- */
	if (c->title)
		gtk_window_set_title(GTK_WINDOW(a->window), c->title);
	else if (a->cmd) {
		char *bn = g_path_get_basename(a->cmd[0]);
		gtk_window_set_title(GTK_WINDOW(a->window), bn);
		g_free(bn);
	} else
		gtk_window_set_title(GTK_WINDOW(a->window), "xterm");

	/* Size and placement: 80x24 cells at the natural size, mapped once.
	 * There is no geometry handling and no position or size fix up. The
	 * window manager decides where the window goes. */
	vte_terminal_set_size(VTE_TERMINAL(a->term), XT_DEFAULT_COLS, XT_DEFAULT_ROWS);

	if (c->maximized)
		gtk_window_maximize(GTK_WINDOW(a->window));
	if (c->fullscreen)
		gtk_window_fullscreen(GTK_WINDOW(a->window));

	gtk_window_present(GTK_WINDOW(a->window));
	gtk_widget_grab_focus(a->term);
	spawn_child(a);		/* after the window exists: $WINDOWID needs it */
}

int
main(int argc, char **argv)
{
	XtApp *a = &app;
	char *display = NULL;

	setlocale(LC_ALL, "");
	memset(a, 0, sizeof *a);
	a->ops = g_ptr_array_new();
	a->cls = g_strdup("XTerm");
	a->inst = g_path_get_basename(argv[0]);
	if (!strcmp(a->inst, "uxterm") || !strcmp(a->inst, "koi8rxterm"))
		a->inst[0] = 'x';	/* wrappers exec us under the real name */

	if (!parse_args(argc, argv, a->ops, &display, &a->cls, &a->inst, &a->cmd))
		return 1;

	g_set_prgname(a->inst);
	gdk_set_program_class(a->cls);

	char *gtk_argv_store[4];
	char **gtk_argv = gtk_argv_store;
	int gtk_argc = 1;
	gtk_argv[0] = argv[0];
	if (display) {
		gtk_argv[gtk_argc++] = "--display";
		gtk_argv[gtk_argc++] = display;
	}
	gtk_argv[gtk_argc] = NULL;
	if (!gtk_init_check(&gtk_argc, &gtk_argv)) {
		g_printerr("xterm: cannot open display%s%s\n",
			   display ? ": " : "", display ? display : "");
		return 1;
	}

	xt_config_init(&a->cfg);
	load_all_config(a, a->ops);

	/* One process per window, like classic xterm: never forward to a
	 * running instance. */
	a->gapp = gtk_application_new("net.invisible_island.xterm", G_APPLICATION_NON_UNIQUE);
	g_signal_connect(a->gapp, "activate", G_CALLBACK(on_activate), a);
	char *run_argv[] = { argv[0], NULL };
	g_application_run(G_APPLICATION(a->gapp), 1, run_argv);
	g_object_unref(a->gapp);

	xt_config_free(&a->cfg);
	return a->exit_status;
}
