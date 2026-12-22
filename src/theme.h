/*
 * Live theme: ~/.config/penumbra/theme
 *
 * A small key=value file written by penumbra-theme (or by hand):
 *
 *   wallpaper=~/Pictures/clouds.png
 *   background=#241b12
 *   foreground=#c8c6c3
 *   accent=#baa688
 *   accent2=#baa27c
 *   urgent=#aa926e
 *   dim=#746a5f
 *
 * penumbra reads it at startup and watches it with inotify, so saving the file
 * changes the wallpaper and the colors of the bar and the canvas at once,
 * without rebuilding or restarting. Missing keys keep their current value.
 *
 * The compiled-in palette (wal_colors.h) is the starting point; every color
 * in the bar that came from it is swapped for the matching new one.
 */

#include <sys/inotify.h>

enum { ThBg, ThFg, ThAccent, ThAccent2, ThUrgent, ThDim, ThCount };
static const char *th_keys[ThCount] = {
	"background", "foreground", "accent", "accent2", "urgent", "dim",
};
/* current palette as 0xRRGGBBff, starting from the compiled-in one */
static uint32_t th_cur[ThCount] = {
	WALR_BG, WALR_FG, WALR_ACCENT, WALR_ACCENT2, WALR_URGENT, WALR_DIM,
};
static char th_dir[PATH_MAX - 16], th_file[PATH_MAX], th_wallpaper[PATH_MAX];
static int th_fd = -1;
static struct wl_event_source *th_src;

static int
th_parse_hex(const char *s, uint32_t *out)
{
	char *end;
	unsigned long v;

	while (*s == ' ' || *s == '\t')
		s++;
	if (*s == '#')
		s++;
	v = strtoul(s, &end, 16);
	if (end - s != 6)
		return 0;
	*out = ((uint32_t)v << 8) | 0xff;
	return 1;
}

/* old palette color -> new one, keeping the alpha of the original use */
static uint32_t
th_remap(uint32_t v, const uint32_t *from, const uint32_t *to)
{
	int i;

	if (!v)
		return v;
	for (i = 0; i < ThCount; i++)
		if ((v >> 8) == (from[i] >> 8))
			return (to[i] & 0xffffff00u) | (v & 0xffu);
	return v;
}

static void
th_tofloat(uint32_t v, float out[4])
{
	out[0] = (float)((v >> 24) & 0xff) / 255.0f;
	out[1] = (float)((v >> 16) & 0xff) / 255.0f;
	out[2] = (float)((v >> 8) & 0xff) / 255.0f;
	out[3] = 1.0f;
}

static void
th_set_wallpaper(const char *path)
{
	Monitor *m;

	if (!path || !strcmp(path, wp_path ? wp_path : ""))
		return;
	if (*path && access(path, R_OK) != 0) {
		fprintf(stderr, "penumbra: theme: can't read wallpaper %s\n", path);
		return;
	}
	snprintf(th_wallpaper, sizeof(th_wallpaper), "%s", path);
	wallpaper_cleanup();
	wp_path = th_wallpaper;
	if (*wp_path)
		wp_image = wp_load(wp_path);
	wl_list_for_each(m, &mons, link) {
		wallpaper_mon_create(m);
		m->wp_valid = 0;
		m->wp_warned = 0;
		wallpaper_update(m);
	}
}

static void
theme_load(void)
{
	FILE *f = fopen(th_file, "r");
	char line[PATH_MAX + 32], wall[PATH_MAX] = "", *eq, *nl;
	uint32_t next[ThCount], old[ThCount];
	int i, j, havewall = 0, changed = 0;
	Monitor *m;

	if (!f)
		return;
	memcpy(next, th_cur, sizeof(next));
	while (fgets(line, sizeof(line), f)) {
		if (line[0] == '#' || !(eq = strchr(line, '=')))
			continue;
		*eq++ = '\0';
		if ((nl = strchr(eq, '\n')))
			*nl = '\0';
		if (!strcmp(line, "wallpaper")) {
			snprintf(wall, sizeof(wall), "%s", eq);
			havewall = 1;
			continue;
		}
		for (i = 0; i < ThCount; i++)
			if (!strcmp(line, th_keys[i]))
				th_parse_hex(eq, &next[i]);
	}
	fclose(f);

	memcpy(old, th_cur, sizeof(old));
	for (i = 0; i < ThCount; i++)
		changed |= next[i] != old[i];
	if (changed) {
		for (i = 0; i < SchemeCount; i++)
			for (j = 0; j < 3; j++)
				barcolors[i][j] = th_remap(barcolors[i][j], old, next);
		memcpy(th_cur, next, sizeof(th_cur));
		th_tofloat(th_cur[ThBg], wp_bgcolor);
		if (root_bg)
			wlr_scene_rect_set_color(root_bg, wp_bgcolor);
		wl_list_for_each(m, &mons, link)
			if (m->wp_bg)
				wlr_scene_rect_set_color(m->wp_bg, wp_bgcolor);
		bar_draw_all();
	}
	if (havewall)
		th_set_wallpaper(wall);
}

static int
theme_inotify_cb(int fd, uint32_t mask, void *data)
{
	char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
	const struct inotify_event *ev;
	ssize_t n;
	int hit = 0, sethit = 0;
	char *p;

	while ((n = read(fd, buf, sizeof(buf))) > 0)
		for (p = buf; p < buf + n; p += sizeof(*ev) + ev->len) {
			ev = (const struct inotify_event *)p;
			if (ev->len && !strcmp(ev->name, "theme"))
				hit = 1;
			if (ev->len && !strcmp(ev->name, "settings"))
				sethit = 1;
		}
	if (hit)
		theme_load();
	if (sethit)
		settings_load();  /* src/settings.h */
	return 0;
}

/* Call before wallpaper_init(): the theme may pick another wallpaper. */
static void
theme_init(void)
{
	const char *cfg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");

	if (cfg && *cfg)
		snprintf(th_dir, sizeof(th_dir), "%s/penumbra", cfg);
	else if (home)
		snprintf(th_dir, sizeof(th_dir), "%s/.config/penumbra", home);
	else
		return;
	snprintf(th_file, sizeof(th_file), "%s/theme", th_dir);
	mkdir(th_dir, 0755);
	settings_init(th_dir);  /* ~/.config/penumbra/settings (src/settings.h) */

	/* startup: only remember the wallpaper; wallpaper_init loads it */
	{
		FILE *f = fopen(th_file, "r");
		char line[PATH_MAX], *nl;
		if (f) {
			while (fgets(line, sizeof(line), f)) {
				if (strncmp(line, "wallpaper=", 10))
					continue;
				if ((nl = strchr(line, '\n')))
					*nl = '\0';
				if (!line[10] || access(line + 10, R_OK) == 0) {
					memcpy(th_wallpaper, line + 10, strlen(line + 10) + 1);
					wp_path = th_wallpaper;
				}
			}
			fclose(f);
		}
	}
	memcpy(wp_bgcolor, wallpaper_bgcolor, sizeof(wp_bgcolor));
	theme_load();  /* colors (wallpaper already matches, so not reloaded) */

	if ((th_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC)) < 0)
		return;
	if (inotify_add_watch(th_fd, th_dir, IN_CLOSE_WRITE | IN_MOVED_TO) < 0) {
		close(th_fd);
		th_fd = -1;
		return;
	}
	th_src = wl_event_loop_add_fd(event_loop, th_fd, WL_EVENT_READABLE,
			theme_inotify_cb, NULL);
}

static void
theme_cleanup(void)
{
	if (th_src)
		wl_event_source_remove(th_src);
	if (th_fd >= 0)
		close(th_fd);
	th_src = NULL;
	th_fd = -1;
}
