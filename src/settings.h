/*
 * Live settings: ~/.config/penumbra/settings
 *
 * key=value lines, written by penumbra-settings (or by hand), e.g.
 *
 *   barpos=top
 *   barfontsize=14
 *   barmodules=tags,canvas,title,spacer,wifi,volume,status
 *   inactiveopacity=0.85
 *   tilegapsin=12
 *
 * penumbra reads it at startup and watches it (with the theme file, see
 * theme.h), so every change applies at once without a rebuild or a restart.
 * A key that is missing from the file uses the compiled-in value from the
 * config headers, so deleting a line resets that setting.
 *
 * After every load penumbra writes $XDG_RUNTIME_DIR/penumbra-settings.current
 * with the value of every key ("key=value") and its compiled-in default
 * ("key.default=value"), so tools can show what is really in effect.
 */

enum { StInt, StDbl, StFlt, StStr, StEnum, StMods, StTags, StFont };

/* what has to be redone when a setting changes */
enum {
	FxBar = 1 << 0,     /* bar relayout + redraw */
	FxFont = 1 << 1,    /* reload the bar font */
	FxPos = 1 << 2,     /* bar edge */
	FxFloat = 1 << 3,   /* bar reserves space or floats */
	FxAbove = 1 << 4,   /* bar above/below windows */
	FxShow = 1 << 5,    /* bar shown */
	FxArrange = 1 << 6, /* re-tile windows */
	FxAlpha = 1 << 7,   /* window opacity */
	FxWall = 1 << 8,    /* wallpaper mode */
	FxTouch = 1 << 9,   /* touch/app buttons */
	FxMods = 1 << 10,   /* bar module list */
	FxClock = 1 << 11,  /* clock format */
	FxTags = 1 << 12,   /* tag labels */
	FxBlur = 1 << 13,   /* backdrop blur */
	FxBorder = 1 << 14, /* focus border redraw */
	FxPara = 1 << 15,   /* parallax: wallpaper offset + dots */
};

typedef struct {
	const char *key;
	int type;
	void *ptr;
	double min, max;
	int fx;
	const char *const *names;  /* StEnum: value names, index = value */
} LSetting;

static const char *const st_pos_names[] = { "top", "bottom", "left", "right", NULL };
static const char *const st_align_names[] = { "start", "center", "end", NULL };
static const char *const st_occ_names[] = { "none", "dwm", "dot", "line", NULL };
static const char *const st_deco_names[] = { "none", "inner", "outer", "both", "border", NULL };
static const char *const st_open_names[] = { "zoom", "pop", "slide", "drop", "fade", NULL };
static const char *const st_close_names[] = { "zoom", "shrink", "slide", "fade", "pop", NULL };
static const char *const st_tagstyle_names[] = { "slide", "fade", "anim", "through", NULL };
static const char *const st_gstyle_names[] = { "eye", "globe", NULL };
static const char *const st_fit_names[] = { "cover", "contain", "stretch", NULL };
/* same order as the BarMod* enum */
static const char *const st_mod_names[] = {
	"tags", "status", "spacer", "volume", "brightness", "battery",
	"cpu", "ram", "temp", "layout", "title", "canvas", "wifi", "bluetooth", "distro",
	"launch", "kbd", "rotate", "full", "kill", NULL,
};

static char st_distro[32];
static char st_clock[256], st_septext[64], st_fontfam[256], st_fontname[300];
static char st_tagbuf[TAGCOUNT][32];
static int st_fontsize = 12;

static LSetting st_tab[] = {
	/* bar */
	{ "showbar",          StInt,  &showbar,          0, 1,    FxShow | FxBar, NULL },
	{ "barpos",           StEnum, &barpos,           0, 3,    FxPos | FxBar, st_pos_names },
	{ "barreserve",       StInt,  &barreserve,       0, 1,    FxFloat | FxBar | FxArrange, NULL },
	{ "barabovewindows",  StInt,  &barabovewindows,  0, 1,    FxAbove, NULL },
	{ "barfont",          StFont, st_fontfam,        0, 0,    FxFont | FxBar | FxArrange, NULL },
	{ "barfontsize",      StInt,  &st_fontsize,      5, 48,   FxFont | FxBar | FxArrange, NULL },
	{ "barvpad",          StInt,  &barvpad,          0, 60,   FxBar | FxArrange, NULL },
	{ "barlrpad",         StInt,  &barlrpad,         0, 80,   FxTags | FxBar, NULL },
	{ "barmodulegap",     StInt,  &barmodulegap,     0, 80,   FxBar, NULL },
	{ "barlengthpct",     StInt,  &barlengthpct,     0, 100,  FxBar | FxArrange, NULL },
	{ "baralign",         StEnum, &baralign,         0, 2,    FxBar | FxArrange, st_align_names },
	{ "barmodules",       StMods, NULL,              0, 0,    FxMods | FxBar, NULL },
	{ "barclockfmt",      StStr,  st_clock,          0, 0,    FxClock | FxBar, NULL },
	{ "barseptext",       StStr,  st_septext,        0, 0,    FxBar, NULL },
	{ "bardistro",        StStr,  st_distro,         0, 0,    FxBar, NULL },
	{ "bartags",          StTags, NULL,              0, 0,    FxTags | FxBar, NULL },
	{ "bartaghideempty",  StInt,  &bartaghideempty,  0, 1,    FxBar, NULL },
	{ "bartagalwaysshow", StInt,  &bartagalwaysshow, 0, TAGCOUNT, FxBar, NULL },
	{ "baroccstyle",      StEnum, &baroccstyle,      0, 3,    FxBar, st_occ_names },
	{ "bartagdeco",       StEnum, &bartagdeco,       0, 4,    FxBar, st_deco_names },
	{ "baranimtag",       StInt,  &baranimtag,       0, 1,    0, NULL },
	{ "barslider",        StInt,  &barslider,        0, 1,    FxBar, NULL },
	{ "barsliderw",       StInt,  &barsliderw,       10, 400, FxBar, NULL },
	{ "bartouchbtns",     StInt,  &bartouchbtns,     0, 2,    FxTouch | FxBar, NULL },
	{ "barlaunchalways",  StInt,  &barlaunchalways,  0, 1,    FxTouch | FxBar, NULL },
	{ "barkbdalways",     StInt,  &barkbdalways,     0, 1,    FxTouch | FxBar, NULL },
	{ "bartitlemax",      StInt,  &bartitlemax,      0, 400,  FxBar, NULL },
	/* windows */
	{ "activeopacity",    StFlt,  &activeopacity,    0.1, 1,  FxAlpha, NULL },
	{ "inactiveopacity",  StFlt,  &inactiveopacity,  0.1, 1,  FxAlpha, NULL },
	{ "sloppyfocus",      StInt,  &sloppyfocus,      0, 1,    0, NULL },
	{ "tilegapsin",       StInt,  &tilegapsin,       0, 200,  FxArrange, NULL },
	{ "tilegapsout",      StInt,  &tilegapsout,      0, 200,  FxArrange, NULL },
	{ "tilesplit",        StDbl,  &tilesplit,        0.1, 0.9, FxArrange, NULL },
	{ "tilelayout",       StEnum, &tilelayout,       0, LayCount - 1, FxArrange, tile_names },
	{ "focusborder",      StInt,  &focusborder,      0, 1,    FxBorder, NULL },
	{ "focusborderpx",    StInt,  &focusborderpx,    0, 12,   FxBorder, NULL },
	{ "borderunfocused",  StInt,  &borderunfocused,  0, 1,    FxBorder, NULL },
	{ "unfocusedborderpx", StInt, &unfocusedborderpx, 0, 6,   FxBorder, NULL },
	{ "frameguard",       StInt,  &frameguard,       0, 1,    0, NULL },
	{ "separate",         StInt,  &separate,         0, 1,    0, NULL },
	{ "windowgap",        StInt,  &windowgap,        0, 40,   0, NULL },
	/* blur */
	{ "blur",             StInt,  &blur,             0, 1,    FxBlur, NULL },
	{ "blurstrength",     StInt,  &blurstrength,     1, 10,   FxBlur, NULL },
	{ "bluradaptive",     StInt,  &bluradaptive,     0, 1,    FxBlur, NULL },
	/* wallpaper */
	{ "wallpaper_mode",   StInt,  &wallpaper_mode,   0, 1,    FxWall, NULL },
	{ "wallpaper_fit",    StEnum, &wallpaper_fit,    0, 2,    FxWall, st_fit_names },
	{ "wallpaper_zoom_strength", StDbl, &wallpaper_zoom_strength, 0, 1, FxWall, NULL },
	{ "wallpaper_pan_factor",    StDbl, &wallpaper_pan_factor,    0, 1, FxPara, NULL },
	{ "wallpaper_zoom_factor",   StDbl, &wallpaper_zoom_factor,   0, 1, FxPara, NULL },
	/* parallax */
	{ "parallax",         StDbl,  &parallax,         0, 2,    FxPara, NULL },
	{ "parallaxpointer",  StInt,  &parallaxpointer,  0, 80,   FxPara, NULL },
	{ "parallaxdots",     StInt,  &parallaxdots,     0, 1,    FxPara, NULL },
	{ "parallaxdrift",    StDbl,  &parallaxdrift,    0, 60,   FxPara, NULL },
	{ "windowparallax",   StDbl,  &windowparallax,   0, 0.3,  FxPara, NULL },
	/* animations */
	{ "animations",       StInt,  &animations,       0, 1,    0, NULL },
	{ "animspeed",        StDbl,  &animspeed,        0.25, 3, 0, NULL },
	{ "openstyle",        StEnum, &openstyle,        0, 4,    0, st_open_names },
	{ "closestyle",       StEnum, &closestyle,       0, 4,    0, st_close_names },
	{ "tagstyle",         StEnum, &tagstyle,         0, 3,    0, st_tagstyle_names },
	{ "animatefullscreen", StInt, &animatefullscreen, 0, 1,   0, NULL },
	{ "fullscreenduration", StDbl, &fullscreenduration, 0.05, 3, 0, NULL },
	{ "animateurgent",    StInt,  &animateurgent,    0, 1,    0, NULL },
	{ "clickripple",      StInt,  &clickripple,      0, 1,    0, NULL },
	{ "animatetag",       StInt,  &animatetag,       0, 1,    0, NULL },
	{ "tagduration",      StDbl,  &tagduration,      0.05, 3, 0, NULL },
	{ "animatecanvas",    StInt,  &animatecanvas,    0, 1,    0, NULL },
	{ "canvasduration",   StDbl,  &canvasduration,   0.05, 3, 0, NULL },
	{ "animateopen",      StInt,  &animateopen,      0, 1,    0, NULL },
	{ "openduration",     StDbl,  &openduration,     0.05, 3, 0, NULL },
	{ "animateclose",     StInt,  &animateclose,     0, 1,    0, NULL },
	{ "closeduration",    StDbl,  &closeduration,    0.05, 3, 0, NULL },
	{ "animatezoom",      StDbl,  &animatezoom,      0, 1,    0, NULL },
	{ "zoomduration",     StDbl,  &zoomduration,     0.05, 3, 0, NULL },
	{ "animatetile",      StInt,  &animatetile,      0, 1,    0, NULL },
	{ "tileduration",     StDbl,  &tileduration,     0.05, 3, 0, NULL },
	{ "animatefocus",     StInt,  &animatefocus,     0, 1,    0, NULL },
	{ "focusduration",    StDbl,  &focusduration,    0.05, 3, 0, NULL },
	{ "animateinertia",   StInt,  &animateinertia,   0, 1,    0, NULL },
	/* orbit mode (orbit.h); read every frame, nothing to redo */
	{ "orbitenable",      StInt,  &orbitenable,      0, 1,    0, NULL },
	{ "orbitspeed",       StDbl,  &orbitspeed,       -60, 60, 0, NULL },
	{ "orbitgap",         StInt,  &orbitgap,         0, 200,  0, NULL },
	{ "orbitrings",       StInt,  &orbitrings,       0, 1,    0, NULL },
	{ "orbitringalpha",   StDbl,  &orbitringalpha,   0, 1,    0, NULL },
	{ "orbitpitch",       StDbl,  &orbitpitch,       6, 89,   0, NULL },
	{ "orbit3d",          StInt,  &orbit3d,          0, 1,    0, NULL },
	/* globe mode (globe.h); read every frame, nothing to redo */
	{ "globeenable",      StInt,  &globeenable,      0, 1,    0, NULL },
	{ "globeradius",      StInt,  &globeradius,      400, 4000, 0, NULL },
	{ "globefov",         StDbl,  &globefov,         0.4, 2.5, 0, NULL },
	{ "globespin",        StDbl,  &globespin,        -30, 30, 0, NULL },
	{ "globegrid",        StInt,  &globegrid,        0, 1,    0, NULL },
	{ "globeghosts",      StInt,  &globeghosts,      0, 1,    0, NULL },
	{ "globeinspectmax",  StDbl,  &globeinspectmax,  1, 4,    0, NULL },
	{ "globeanimate",     StInt,  &globeanimate,     0, 1,    0, NULL },
	{ "globeeye",         StInt,  &globeeye,         0, 1,    0, NULL },
	{ "globeeyestrength", StInt,  &globeeyestrength, 0, 100,  0, NULL },
	{ "globeiris",        StInt,  &globeiris,        0, 1,    0, NULL },
	{ "globestyle",       StEnum, &globestyle,       0, 1,    0, st_gstyle_names },
	{ "eyesize",          StInt,  &eyesize,          20, 80,  0, NULL },
	{ "eyegaze",          StInt,  &eyegaze,          0, 1,    0, NULL },
	{ "eyeblink",         StInt,  &eyeblink,         0, 1,    0, NULL },
};
#define ST_N ((int)LENGTH(st_tab))

static char st_def[LENGTH(st_tab)][300], st_cur[LENGTH(st_tab)][300];
static char st_file[PATH_MAX];
static int st_ready;

static double
st_clamp(double v, const LSetting *s)
{
	if (!isfinite(v))  /* nan / inf from a hand-edited file would index out of bounds */
		v = s->min;
	if (s->max > s->min) {
		if (!(v >= s->min))
			v = s->min;
		if (v > s->max)
			v = s->max;
	}
	return v;
}

/* current value of a setting as text */
static void
st_get(const LSetting *s, char *out, size_t n)
{
	int i;
	size_t o = 0;

	out[0] = '\0';
	switch (s->type) {
	case StInt:
		snprintf(out, n, "%d", *(int *)s->ptr);
		break;
	case StDbl:
		snprintf(out, n, "%g", *(double *)s->ptr);
		break;
	case StFlt:
		snprintf(out, n, "%g", (double)*(float *)s->ptr);
		break;
	case StStr:
	case StFont:
		snprintf(out, n, "%s", (const char *)s->ptr);
		break;
	case StEnum:
		i = *(int *)s->ptr;
		snprintf(out, n, "%s", i >= 0 && i <= (int)s->max ? s->names[i] : "?");
		break;
	case StMods:
		for (i = 0; i < bar_ordern && o + 1 < n; i++)
			if (bar_order[i] >= 0 && bar_order[i] < BarModCount)
				o += (size_t)snprintf(out + o, n - o, "%s%s", o ? "," : "",
						st_mod_names[bar_order[i]]);
		break;
	case StTags:
		for (i = 0; i < TAGCOUNT && o + 1 < n; i++)
			o += (size_t)snprintf(out + o, n - o, "%s%s", i ? "," : "",
					bartags[i] ? bartags[i] : "");
		break;
	}
}

/* sets a setting from text; bad values are ignored */
static void
st_set(const LSetting *s, const char *v)
{
	char *end, buf[300], *tok, *save = NULL;
	double d;
	int i, n;

	switch (s->type) {
	case StInt:
		d = strtod(v, &end);
		if (end != v)
			*(int *)s->ptr = (int)st_clamp(d, s);
		break;
	case StDbl:
		d = strtod(v, &end);
		if (end != v)
			*(double *)s->ptr = st_clamp(d, s);
		break;
	case StFlt:
		d = strtod(v, &end);
		if (end != v)
			*(float *)s->ptr = (float)st_clamp(d, s);
		break;
	case StStr:
		snprintf((char *)s->ptr, s->ptr == (void *)st_clock ? sizeof(st_clock)
				: s->ptr == (void *)st_distro ? sizeof(st_distro)
				: sizeof(st_septext), "%s", v);
		break;
	case StFont:
		if (*v)
			snprintf(st_fontfam, sizeof(st_fontfam), "%s", v);
		break;
	case StEnum:
		for (i = 0; s->names[i]; i++)
			if (!strcmp(v, s->names[i])) {
				*(int *)s->ptr = i;
				return;
			}
		d = strtod(v, &end);
		if (end != v)
			*(int *)s->ptr = (int)st_clamp(d, s);
		break;
	case StMods:
		snprintf(buf, sizeof(buf), "%s", v);
		n = 0;
		for (tok = strtok_r(buf, ", ", &save); tok && n < BAR_MAXSLOTS;
				tok = strtok_r(NULL, ", ", &save))
			for (i = 0; st_mod_names[i]; i++)
				if (!strcmp(tok, st_mod_names[i])) {
					bar_order[n++] = i;
					break;
				}
		bar_ordern = n;
		break;
	case StTags:
		snprintf(buf, sizeof(buf), "%s", v);
		/* empty fields are kept (",,"), so no strtok here */
		tok = buf;
		for (i = 0; i < TAGCOUNT; i++) {
			end = tok ? strchr(tok, ',') : NULL;
			if (end)
				*end = '\0';
			snprintf(st_tagbuf[i], sizeof(st_tagbuf[i]), "%s", tok ? tok : "");
			bartags[i] = st_tagbuf[i];
			tok = end ? end + 1 : NULL;
		}
		break;
	}
}

static void
st_reload_wallpaper(void)
{
	Monitor *m;

	wallpaper_cleanup();
	if (wp_path && *wp_path)
		wp_image = wp_load(wp_path);
	wl_list_for_each(m, &mons, link) {
		wallpaper_mon_create(m);
		m->wp_valid = 0;
		m->wp_warned = 0;
		wallpaper_update(m);
	}
}

/* redo whatever the changed settings affect (only once penumbra is running) */
static void
st_apply(int fx)
{
	Monitor *m;
	Client *c, *sel;

	if (fx & FxFont) {
		snprintf(st_fontname, sizeof(st_fontname), "%s:size=%d", st_fontfam, st_fontsize);
		barfonts[0] = st_fontname;
		bar_set_font(st_fontname);  /* no-op before bar_init */
	}
	if (!bar_font)  /* startup: the values are read by bar_init etc. */
		return;
	if (fx & FxTags)
		bar_metrics();
	if (fx & FxMods)
		bar_modules_start();
	if ((fx & FxClock) && barclockfmt && barclockfmt[0] && !bar_status_stdin) {
		if (!bar_clock_src)
			bar_clock_src = wl_event_loop_add_timer(event_loop, bar_clock_tick, NULL);
		bar_clock_tick(NULL);
	}
	if (fx & FxTouch)
		bar_touch_update();
	wl_list_for_each(m, &mons, link) {
		if (fx & FxPos)
			m->bar_pos = barpos;
		if (fx & FxFloat)
			m->bar_float = !barreserve;
		if ((fx & FxAbove) && m->bar_scene) {
			m->bar_above = barabovewindows;
			wlr_scene_node_reparent(&m->bar_scene->node,
					layers[m->bar_above ? LyrTop : LyrBottom]);
		}
		if ((fx & FxShow) && m->showbar != showbar) {
			m->showbar = showbar;
			bar_hanim_start(m);
		}
		if (fx & FxBar)
			bar_relayout(m);
		if (fx & FxArrange)
			arrange(m);
	}
	if (fx & FxAlpha) {
		sel = focustop(selmon);
		wl_list_for_each(c, &clients, link) {
			c->alpha = c == sel ? activeopacity : inactiveopacity;
			client_apply_alpha(c);
		}
	}
	if (fx & FxBlur) {
		blur_update(blur_last_busy);
		wl_list_for_each(m, &mons, link)
			if (m->bar_scene)
				wlr_scene_buffer_set_backdrop_blur(m->bar_scene, blur);
		if (!(fx & FxAlpha))  /* re-flag every window buffer */
			wl_list_for_each(c, &clients, link)
				client_apply_alpha(c);
	}
	if (fx & FxBorder)
		wl_list_for_each(c, &clients, link)
			if (c->mon && client_surface(c)->mapped)
				zoom_update_scene_client(c);
	if (fx & FxWall)
		st_reload_wallpaper();
	if (fx & FxPara) {
		wl_list_for_each(m, &mons, link) {
			m->wp_valid = 0;
			zoom_apply(m);
		}
		dots_sync();
	}
	bar_draw_all();
}

static void
st_dump(void)
{
	const char *rt = getenv("XDG_RUNTIME_DIR");
	char path[PATH_MAX], tmp[PATH_MAX + 8];
	FILE *f;
	int i;

	if (!rt || !*rt)
		return;
	snprintf(path, sizeof(path), "%s/penumbra-settings.current", rt);
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	if (!(f = fopen(tmp, "w")))
		return;
	for (i = 0; i < ST_N; i++)
		fprintf(f, "%s=%s\n%s.default=%s\n", st_tab[i].key, st_cur[i],
				st_tab[i].key, st_def[i]);
	fclose(f);
	rename(tmp, path);
}

/* Remembers the compiled-in values; call once before the first load. */
static void
st_defaults(void)
{
	const char *p;
	int i;

	snprintf(st_clock, sizeof(st_clock), "%s", barclockfmt ? barclockfmt : "");
	barclockfmt = st_clock;
	snprintf(st_septext, sizeof(st_septext), "%s", barseptext ? barseptext : "");
	barseptext = st_septext;
	snprintf(st_distro, sizeof(st_distro), "%s", bardistro ? bardistro : "auto");
	bardistro = st_distro;
	/* "family:size=N" -> family + size */
	snprintf(st_fontfam, sizeof(st_fontfam), "%s", barfonts[0]);
	if ((p = strstr(barfonts[0], ":size=")) || (p = strstr(barfonts[0], ":pixelsize="))) {
		st_fontfam[p - barfonts[0]] = '\0';
		st_fontsize = atoi(strchr(p, '=') + 1);
	}
	bar_order_default();
	for (i = 0; i < ST_N; i++) {
		st_get(&st_tab[i], st_def[i], sizeof(st_def[i]));
		memcpy(st_cur[i], st_def[i], sizeof(st_cur[i]));
	}
	st_ready = 1;
}

static void
settings_load(void)
{
	FILE *f;
	char line[600], *eq, *nl, want[LENGTH(st_tab)][300];
	int i, fx = 0;

	if (!st_ready)
		st_defaults();
	for (i = 0; i < ST_N; i++)
		memcpy(want[i], st_def[i], sizeof(want[i]));
	if ((f = fopen(st_file, "r"))) {
		while (fgets(line, sizeof(line), f)) {
			if (line[0] == '#' || !(eq = strchr(line, '=')))
				continue;
			*eq++ = '\0';
			if ((nl = strchr(eq, '\n')))
				*nl = '\0';
			for (i = 0; i < ST_N; i++)
				if (!strcmp(line, st_tab[i].key))
					snprintf(want[i], sizeof(want[i]), "%s", eq);
		}
		fclose(f);
	}
	for (i = 0; i < ST_N; i++) {
		if (!strcmp(want[i], st_cur[i]))
			continue;
		st_set(&st_tab[i], want[i]);
		st_get(&st_tab[i], st_cur[i], sizeof(st_cur[i]));  /* normalized */
		fx |= st_tab[i].fx;
	}
	if (fx)
		st_apply(fx);
	st_dump();
}

/* dir = ~/.config/penumbra (from theme_init) */
static void
settings_init(const char *dir)
{
	snprintf(st_file, sizeof(st_file), "%s/settings", dir);
	settings_load();
}
