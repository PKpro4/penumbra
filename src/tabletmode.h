/*
 * Tablet mode, on-screen keyboard and screen rotation.
 *
 *   - Apps report focused text fields over text-input-v3. When one gets
 *     focus, penumbra shows the on-screen keyboard (oskcmd, e.g. wvkbd) and
 *     hides it again when the field loses focus. Launchers like fuzzel that
 *     grab the keyboard get it too.
 *   - Like GNOME, the keyboard pops up by itself only in tablet mode or right
 *     after the screen was touched (oskmode); typing on the real keyboard or
 *     moving the mouse turns that off again.
 *   - Tablet mode comes from the hinge switch (SW_TABLET_MODE).
 *   - The built-in panel follows the accelerometer (iio-sensor-proxy's
 *     monitor-sensor) in tablet mode (autorotate). Touch input follows the
 *     rotation by itself, since touchscreens are mapped to their output.
 */

typedef struct {
	struct wlr_text_input_v3 *ti;
	struct wl_listener enable, commit, disable, destroy;
	struct wl_list link;
} TextInput;

typedef struct {
	struct wl_listener toggle, destroy;
} SwitchDev;

static struct wlr_text_input_manager_v3 *text_input_mgr;
static struct wl_list textinputs = { &textinputs, &textinputs };
static pid_t osk_pid = -1;
static int osk_manual;  /* shown with the kbd button / keybinding: stays until toggled off */
static int osk_suppress;  /* hidden by hand: stays hidden until the next text field */
static struct wl_event_source *osk_hide_src;

static pid_t rot_pid = -1;
static int rot_fd = -1;
static struct wl_event_source *rot_src;
static char rot_buf[512];
static size_t rot_len;
static int rot_have;  /* the sensor reported an orientation */
static enum wl_output_transform rot_sensor = WL_OUTPUT_TRANSFORM_NORMAL;

static void textinput_new(struct wl_listener *listener, void *data);
static void textinput_focus(struct wl_listener *listener, void *data);
static struct wl_listener new_text_input = {.notify = textinput_new};
static struct wl_listener kb_focus_change = {.notify = textinput_focus};

/* ---------- on-screen keyboard ---------- */

static int
osk_alive(void)
{
	return osk_pid > 0 && kill(osk_pid, 0) == 0;
}

static void
osk_start(void)
{
	pid_t pid = fork();

	if (pid == 0) {
		setsid();
		prctl(PR_SET_PDEATHSIG, SIGTERM);  /* don't outlive a crashed penumbra */
		execvp(oskcmd[0], (char *const *)oskcmd);
		fprintf(stderr, "penumbra: execvp %s failed: %s\n", oskcmd[0], strerror(errno));
		_exit(127);
	}
	osk_pid = pid;
}

static void
osk_set(int show)
{
	if (osk_hide_src)
		wl_event_source_timer_update(osk_hide_src, 0);
	if (show == osk_shown && (!show || osk_alive()))
		return;
	if (show) {
		if (!osk_alive())
			osk_start();  /* a fresh keyboard starts out visible */
		else
			kill(osk_pid, SIGUSR2);
	} else if (osk_alive()) {
		kill(osk_pid, SIGUSR1);
	}
	osk_shown = show;
	bar_touch_update();
}

/* Pops up by itself in tablet mode or while the screen is being used by touch. */
static int
osk_auto(void)
{
	return oskmode == 2 || (oskmode == 1 && (tabletmode || touchused));
}

static int
osk_wanted(void)
{
	struct wlr_surface *focus = seat->keyboard_state.focused_surface;
	LayerSurface *l = NULL;
	Client *c = NULL;
	TextInput *t;

	if (osk_manual)
		return 1;
	if (osk_suppress || !osk_auto() || !focus || locked)
		return 0;
	wl_list_for_each(t, &textinputs, link)
		if (t->ti->current_enabled && t->ti->focused_surface == focus)
			return 1;
	/* launchers and menus (fuzzel, wmenu, ...) grab the keyboard */
	return toplevel_from_wlr_surface(focus, &c, &l) == LayerShell
		&& l->layer_surface->current.keyboard_interactive
			== ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE;
}

static int
osk_hide_tick(void *data)
{
	if (!osk_wanted())
		osk_set(0);
	return 0;
}

/* Shows right away; hides a little later, so jumping from one text field
 * to the next doesn't make the keyboard flicker. */
static void
osk_update(void)
{
	if (osk_wanted())
		osk_set(1);
	else if (osk_shown && osk_hide_src)
		wl_event_source_timer_update(osk_hide_src, 150);
	else if (osk_shown)
		osk_set(0);
}

void
toggleosk(const Arg *arg)
{
	if (osk_shown) {
		osk_manual = 0;
		osk_suppress = 1;
		osk_set(0);
	} else {
		osk_manual = 1;
		osk_suppress = 0;
		osk_set(1);
	}
}

/* Called on every input: touch = 1 for a finger or pen, 0 for the real
 * keyboard or mouse. */
static void
touch_note(int touch)
{
	if (touchused == touch)
		return;
	touchused = touch;
	bar_touch_update();
	if (!touch)
		osk_update();
}

/* ---------- text-input-v3 ---------- */

static void
ti_sync_focus(TextInput *t, struct wlr_surface *s)
{
	if (t->ti->focused_surface == s)
		return;
	if (t->ti->focused_surface)
		wlr_text_input_v3_send_leave(t->ti);
	if (s && t->ti->seat == seat && wl_resource_get_client(t->ti->resource)
			== wl_resource_get_client(s->resource))
		wlr_text_input_v3_send_enter(t->ti, s);
}

static void
ti_enable(struct wl_listener *listener, void *data)
{
	osk_suppress = 0;  /* a new text field: the keyboard may pop up again */
	osk_update();
}

static void
ti_commit(struct wl_listener *listener, void *data)
{
	osk_update();
}

static void
ti_disable(struct wl_listener *listener, void *data)
{
	osk_update();
}

static void
ti_destroy(struct wl_listener *listener, void *data)
{
	TextInput *t = wl_container_of(listener, t, destroy);

	wl_list_remove(&t->enable.link);
	wl_list_remove(&t->commit.link);
	wl_list_remove(&t->disable.link);
	wl_list_remove(&t->destroy.link);
	wl_list_remove(&t->link);
	free(t);
	osk_update();
}

void
textinput_new(struct wl_listener *listener, void *data)
{
	struct wlr_text_input_v3 *ti = data;
	TextInput *t = ecalloc(1, sizeof(*t));

	t->ti = ti;
	LISTEN(&ti->events.enable, &t->enable, ti_enable);
	LISTEN(&ti->events.commit, &t->commit, ti_commit);
	LISTEN(&ti->events.disable, &t->disable, ti_disable);
	LISTEN(&ti->events.destroy, &t->destroy, ti_destroy);
	wl_list_insert(&textinputs, &t->link);
	ti_sync_focus(t, seat->keyboard_state.focused_surface);
}

void
textinput_focus(struct wl_listener *listener, void *data)
{
	struct wlr_seat_keyboard_focus_change_event *ev = data;
	TextInput *t;

	wl_list_for_each(t, &textinputs, link)
		ti_sync_focus(t, ev->new_surface);
	osk_update();
}

/* ---------- screen rotation ---------- */

/* The built-in panel: the output named like touchoutput, else the first one. */
static Monitor *
rot_mon(void)
{
	Monitor *m, *first = NULL;

	wl_list_for_each(m, &mons, link) {
		if (!m->wlr_output->enabled)
			continue;
		if (touchoutput[0] && !strncmp(m->wlr_output->name, touchoutput, strlen(touchoutput)))
			return m;
		if (!first)
			first = m;
	}
	return first;
}

static void
rot_set(enum wl_output_transform t)
{
	Monitor *m = rot_mon();
	struct wlr_output_state state;

	if (!m || m->wlr_output->transform == t)
		return;
	wlr_output_state_init(&state);
	wlr_output_state_set_transform(&state, t);
	/* the output layout notices the new size and calls updatemons() */
	if (!wlr_output_commit_state(m->wlr_output, &state))
		fprintf(stderr, "penumbra: couldn't rotate %s\n", m->wlr_output->name);
	wlr_output_state_finish(&state);
}

/* Applies what the sensor says, or goes back upright when leaving tablet mode. */
static void
rot_apply(void)
{
	int follow = autorotate == 2 || (autorotate == 1 && tabletmode);

	if (rotlock)
		return;
	if (follow && rot_have)
		rot_set(rot_sensor);
	else if (!follow && autorotate == 1)
		rot_set(WL_OUTPUT_TRANSFORM_NORMAL);
}

void
togglerotlock(const Arg *arg)
{
	rotlock = !rotlock;
	rot_apply();
	bar_touch_update();
}

/* Turns the built-in panel by arg->i quarter turns (1 = clockwise) and locks
 * the rotation, so the sensor doesn't turn it back. */
void
rotatescreen(const Arg *arg)
{
	Monitor *m = rot_mon();
	int t;

	if (!m)
		return;
	t = ((m->wlr_output->transform & 3) + arg->i % 4 + 4) % 4;
	rotlock = 1;
	rot_set((m->wlr_output->transform & ~3) | t);
	bar_touch_update();
}

/* One line of monitor-sensor output, e.g.
 * "    Accelerometer orientation changed: left-up" or
 * "=== Has accelerometer (orientation: normal, tilt: ...)". */
static void
rot_line(const char *s)
{
	static const struct { const char *name; enum wl_output_transform t; } map[] = {
		{ "normal",    WL_OUTPUT_TRANSFORM_NORMAL },
		{ "left-up",   WL_OUTPUT_TRANSFORM_90 },
		{ "bottom-up", WL_OUTPUT_TRANSFORM_180 },
		{ "right-up",  WL_OUTPUT_TRANSFORM_270 },
	};
	const char *p;
	size_t i;

	if ((p = strstr(s, "orientation changed: ")))
		p += strlen("orientation changed: ");
	else if ((p = strstr(s, "(orientation: ")))
		p += strlen("(orientation: ");
	else
		return;
	for (i = 0; i < LENGTH(map); i++) {
		if (!strncmp(p, map[i].name, strlen(map[i].name))) {
			rot_have = 1;
			rot_sensor = map[i].t;
			rot_apply();
			return;
		}
	}
}

static void
rot_stop(void)
{
	if (rot_src)
		wl_event_source_remove(rot_src);
	rot_src = NULL;
	if (rot_fd >= 0)
		close(rot_fd);
	rot_fd = -1;
	if (rot_pid > 0)
		kill(rot_pid, SIGTERM);
	rot_pid = -1;
}

static int
rot_read(int fd, uint32_t mask, void *data)
{
	ssize_t n;
	char *nl;

	n = read(fd, rot_buf + rot_len, sizeof(rot_buf) - 1 - rot_len);
	if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
		rot_stop();  /* monitor-sensor exited (no sensor, no iio-sensor-proxy) */
		return 0;
	}
	if (n < 0)
		return 0;
	rot_len += n;
	rot_buf[rot_len] = '\0';
	while ((nl = strchr(rot_buf, '\n'))) {
		*nl = '\0';
		rot_line(rot_buf);
		rot_len -= nl + 1 - rot_buf;
		memmove(rot_buf, nl + 1, rot_len + 1);
	}
	if (rot_len >= sizeof(rot_buf) - 1)
		rot_len = 0;  /* overlong line: drop it */
	return 0;
}

static void
rot_start(void)
{
	int fds[2];
	pid_t pid;

	if (!autorotate || !rotsensorcmd[0] || pipe(fds) < 0)
		return;
	if ((pid = fork()) == 0) {
		dup2(fds[1], STDOUT_FILENO);
		close(fds[0]);
		close(fds[1]);
		setsid();
		prctl(PR_SET_PDEATHSIG, SIGTERM);
		execvp(rotsensorcmd[0], (char *const *)rotsensorcmd);
		_exit(127);
	}
	close(fds[1]);
	if (pid < 0) {
		close(fds[0]);
		return;
	}
	rot_pid = pid;
	rot_fd = fds[0];
	fd_set_nonblock(rot_fd);
	rot_src = wl_event_loop_add_fd(event_loop, rot_fd,
			WL_EVENT_READABLE, rot_read, NULL);
}

/* ---------- tablet mode switch ---------- */

static void
settabletmode(int on)
{
	if (tabletmode == on)
		return;
	tabletmode = on;
	touchused = on;
	osk_suppress = 0;
	rot_apply();
	osk_update();
	bar_touch_update();
}

static void
switch_toggle(struct wl_listener *listener, void *data)
{
	struct wlr_switch_toggle_event *ev = data;

	if (ev->switch_type == WLR_SWITCH_TYPE_TABLET_MODE)
		settabletmode(ev->switch_state == WLR_SWITCH_STATE_ON);
}

static void
switch_destroy(struct wl_listener *listener, void *data)
{
	SwitchDev *s = wl_container_of(listener, s, destroy);

	wl_list_remove(&s->toggle.link);
	wl_list_remove(&s->destroy.link);
	free(s);
}

static void
createswitch(struct wlr_input_device *device)
{
	struct wlr_switch *sw = wlr_switch_from_input_device(device);
	SwitchDev *s = ecalloc(1, sizeof(*s));

	LISTEN(&sw->events.toggle, &s->toggle, switch_toggle);
	LISTEN(&device->events.destroy, &s->destroy, switch_destroy);
}

/* ---------- bar buttons ---------- */

void
touchbutton(int mod)
{
	switch (mod) {
	case BarModLaunch:
		spawn(&(const Arg){.v = touchlaunchcmd});
		break;
	case BarModKbd:
		toggleosk(NULL);
		break;
	case BarModRotate:
		togglerotlock(NULL);
		break;
	case BarModFull:
		togglefullscreen(NULL);
		break;
	case BarModKill:
		killclient(NULL);
		break;
	}
}

/* ---------- setup ---------- */

static void
tabletmode_setup(void)
{
	text_input_mgr = wlr_text_input_manager_v3_create(dpy);
	wl_signal_add(&text_input_mgr->events.text_input, &new_text_input);
	wl_signal_add(&seat->keyboard_state.events.focus_change, &kb_focus_change);
	osk_hide_src = wl_event_loop_add_timer(event_loop, osk_hide_tick, NULL);
	rot_start();
	bar_touch_update();
}

static void
tabletmode_cleanup(void)
{
	wl_list_remove(&new_text_input.link);
	wl_list_remove(&kb_focus_change.link);
	if (osk_hide_src)
		wl_event_source_remove(osk_hide_src);
	osk_hide_src = NULL;
	if (osk_alive())
		kill(osk_pid, SIGTERM);
	rot_stop();
}
