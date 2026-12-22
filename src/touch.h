/*
 * Touchscreen support.
 *
 * What a finger does depends on where it lands:
 *   - on a window that understands touch (GTK, Qt, Firefox, ...): real
 *     multi-touch events are sent to it
 *   - on a window that doesn't: the touch is turned into mouse clicks/drags
 *   - on a window border: drags the window (with snapping and inertia)
 *   - on the empty canvas: one finger pans the canvas (with inertia),
 *     two fingers pinch to zoom and pan together
 *   - on the bar: taps the tags, drags the volume/brightness sliders
 */

#define TOUCH_MAXPTS 10

enum { TouchFree, TouchClient, TouchEmu, TouchPan, TouchMove, TouchSlider, TouchIgnore };

typedef struct {
	int32_t id;
	int mode;
	double lx, ly;  /* current layout position */
	double lx0, ly0, sx0, sy0, k;  /* down position, surface-local down position, scale */
} TouchPt;

typedef struct {
	struct wlr_input_device *dev;
	struct wl_listener destroy;
	struct wl_list link;
} TouchDev;

static TouchPt touchpts[TOUCH_MAXPTS];
static struct wl_list touchdevs = { &touchdevs, &touchdevs };
static Client *touch_movec;
static double touch_moveox, touch_moveoy;
static Monitor *touch_panmon;
static double touch_pan_ax, touch_pan_ay;  /* sub-pixel pan remainder */
static double touch_cx, touch_cy;  /* last centroid of the panning fingers */
static double touch_pinch_d0, touch_pinch_s0;
static int touch_pinching;
static struct wl_event_source *touch_hold_src;  /* long-press timer */
static int32_t touch_hold_id = -1;  /* finger that may become a long-press */
static Client *touch_hold_c;

static void touchdown(struct wl_listener *listener, void *data);
static void touchup(struct wl_listener *listener, void *data);
static void touchmotion(struct wl_listener *listener, void *data);
static void touchcancel(struct wl_listener *listener, void *data);
static void touchframe(struct wl_listener *listener, void *data);
static struct wl_listener touch_down = {.notify = touchdown};
static struct wl_listener touch_up = {.notify = touchup};
static struct wl_listener touch_motion = {.notify = touchmotion};
static struct wl_listener touch_cancel = {.notify = touchcancel};
static struct wl_listener touch_frame = {.notify = touchframe};
static int touch_hold_fire(void *data);

static void
touch_setup(void)
{
	wl_signal_add(&cursor->events.touch_down, &touch_down);
	wl_signal_add(&cursor->events.touch_up, &touch_up);
	wl_signal_add(&cursor->events.touch_motion, &touch_motion);
	wl_signal_add(&cursor->events.touch_cancel, &touch_cancel);
	wl_signal_add(&cursor->events.touch_frame, &touch_frame);
	touch_hold_src = wl_event_loop_add_timer(event_loop, touch_hold_fire, NULL);
}

static void
touch_cleanup(void)
{
	wl_list_remove(&touch_down.link);
	wl_list_remove(&touch_up.link);
	wl_list_remove(&touch_motion.link);
	wl_list_remove(&touch_cancel.link);
	wl_list_remove(&touch_frame.link);
	if (touch_hold_src)
		wl_event_source_remove(touch_hold_src);
	touch_hold_src = NULL;
}

/* Maps a touchscreen to its own display: the output the kernel names for it,
 * else the one matching touchoutput (the built-in panel), else the first.
 * Without this the touch area would stretch over all monitors. */
static void
touch_map(struct wlr_input_device *dev, Monitor *exclude)
{
	struct wlr_touch *t = wlr_touch_from_input_device(dev);
	Monitor *m, *best = NULL;

	wl_list_for_each(m, &mons, link) {
		if (m == exclude || !m->wlr_output->enabled)
			continue;
		if (t->output_name && !strcmp(t->output_name, m->wlr_output->name)) {
			best = m;
			break;
		}
		if (!best || (touchoutput[0] && !strncmp(m->wlr_output->name, touchoutput,
				strlen(touchoutput)) && strncmp(best->wlr_output->name, touchoutput,
				strlen(touchoutput))))
			best = m;
	}
	wlr_cursor_map_input_to_output(cursor, dev, best ? best->wlr_output : NULL);
}

static void
touch_remap_all(Monitor *exclude)
{
	TouchDev *td;
	wl_list_for_each(td, &touchdevs, link)
		touch_map(td->dev, exclude);
}

static void
touch_devdestroy(struct wl_listener *listener, void *data)
{
	TouchDev *td = wl_container_of(listener, td, destroy);
	wl_list_remove(&td->destroy.link);
	wl_list_remove(&td->link);
	free(td);
}

static void
createtouch(struct wlr_input_device *dev)
{
	TouchDev *td = ecalloc(1, sizeof(*td));

	td->dev = dev;
	td->destroy.notify = touch_devdestroy;
	wl_signal_add(&dev->events.destroy, &td->destroy);
	wl_list_insert(&touchdevs, &td->link);
	wlr_cursor_attach_input_device(cursor, dev);
	touch_map(dev, NULL);
}

static TouchPt *
touch_find(int32_t id)
{
	int i;
	for (i = 0; i < TOUCH_MAXPTS; i++)
		if (touchpts[i].mode != TouchFree && touchpts[i].id == id)
			return &touchpts[i];
	return NULL;
}

static int
touch_count(int mode)
{
	int i, n = 0;
	for (i = 0; i < TOUCH_MAXPTS; i++)
		if (touchpts[i].mode == mode)
			n++;
	return n;
}

/* Sends a fake mouse button so apps without touch support still work. */
static void
touch_emu_button(uint32_t time, enum wl_pointer_button_state state)
{
	struct wlr_pointer_button_event ev = {
		.pointer = NULL,
		.time_msec = time,
		.button = BTN_LEFT,
		.state = state,
	};
	buttonpress(NULL, &ev);
}

static void
touch_emu_move(uint32_t time, double lx, double ly)
{
	wlr_cursor_warp_closest(cursor, NULL, lx, ly);
	motionnotify(time, NULL, 0, 0, 0, 0);
}

static int
touch_client_alive(Client *c)
{
	Client *it;
	wl_list_for_each(it, &clients, link)
		if (it == c)
			return 1;
	return 0;
}

/* Pans the canvas by (dx, dy) screen pixels, like dragging it with the mouse. */
static void
touch_pan_by(Monitor *m, double dx, double dy)
{
	int tagidx, pdx, pdy;
	double s = fabs(m->zoom_scale) > 1e-9 ? m->zoom_scale : 1.0;

	touch_pan_ax += dx / s;
	touch_pan_ay += dy / s;
	pdx = (int)touch_pan_ax;
	pdy = (int)touch_pan_ay;
	touch_pan_ax -= pdx;
	touch_pan_ay -= pdy;
	if (!pdx && !pdy)
		return;
	tagidx = getcurrenttag(m);
	canvas_translate(m, pdx, pdy);
	inertia_sample(m->canvas[tagidx].cx, m->canvas[tagidx].cy);
	zoom_apply(m);
}

/* Zooms to scale ns, keeping the screen point (fx, fy) where it is. */
static void
touch_zoom_to(Monitor *m, double ns, double fx, double fy)
{
	double os = m->zoom_scale;

	if (ns < ZOOMMIN) ns = ZOOMMIN;
	if (ns > ZOOMMAX) ns = ZOOMMAX;
	if (fabs(ns - os) < 1e-4)
		return;
	m->zoom_anchor_fx = fx;
	m->zoom_anchor_fy = fy;
	m->zoom_anchor_lx = (fx - m->zoom_pan_x) / os;
	m->zoom_anchor_ly = (fy - m->zoom_pan_y) / os;
	m->zoom_target = ns;
	m->zoom_scale = ns;
	m->zoom_pan_x = fx - m->zoom_anchor_lx * ns;
	m->zoom_pan_y = fy - m->zoom_anchor_ly * ns;
	m->zoom_anim_t = 1.0;
	m->zoom_popups_dirty = 1;
	zoom_apply(m);
}

/* Centroid and spread of all fingers that are panning the canvas. */
static int
touch_pan_points(double *cx, double *cy, double *d)
{
	int i, n = 0;
	TouchPt *a = NULL, *b = NULL;

	*cx = *cy = 0;
	for (i = 0; i < TOUCH_MAXPTS; i++) {
		if (touchpts[i].mode != TouchPan)
			continue;
		*cx += touchpts[i].lx;
		*cy += touchpts[i].ly;
		if (!a) a = &touchpts[i]; else if (!b) b = &touchpts[i];
		n++;
	}
	if (!n)
		return 0;
	*cx /= n;
	*cy /= n;
	*d = (a && b) ? hypot(a->lx - b->lx, a->ly - b->ly) : 0;
	return n;
}

/* Called whenever the set of panning fingers changes. */
static void
touch_pan_reset(void)
{
	double d;
	int n = touch_pan_points(&touch_cx, &touch_cy, &d);

	touch_pinching = n >= 2 && touch_panmon && d > 1;
	if (touch_pinching) {
		touch_pinch_d0 = d;
		touch_pinch_s0 = touch_panmon->zoom_scale;
	}
}

static void
touch_hold_arm(TouchPt *p, Client *c)
{
	if (!touch_hold_src || touchholdms <= 0 || !c || c->isfullscreen || client_is_unmanaged(c))
		return;
	touch_hold_id = p->id;
	touch_hold_c = c;
	wl_event_source_timer_update(touch_hold_src, touchholdms);
}

static void
touch_hold_disarm(void)
{
	touch_hold_id = -1;
	touch_hold_c = NULL;
	if (touch_hold_src)
		wl_event_source_timer_update(touch_hold_src, 0);
}

/* Starts dragging c with the finger p (window under it follows the finger). */
static void
touch_move_begin(TouchPt *p, Client *c)
{
	double s = c->mon ? c->mon->zoom_scale : 1.0;

	focusclient(c, 1);
	touch_movec = c;
	touch_moveox = p->lx - (c->geom.x * s + (c->mon ? c->mon->zoom_pan_x : 0.0));
	touch_moveoy = p->ly - (c->geom.y * s + (c->mon ? c->mon->zoom_pan_y : 0.0));
	inertia_grab_begin(c);
	p->mode = TouchMove;
	/* "picked up" look while it is being carried */
	c->alpha = touchliftopacity;
	client_apply_alpha(c);
}

/* The finger stayed still long enough on a window: take it away from the
 * app and start moving the window instead. */
static int
touch_hold_fire(void *data)
{
	TouchPt *p = touch_find(touch_hold_id);
	Client *c = touch_hold_c;
	struct wlr_touch_point *tp;

	touch_hold_id = -1;
	touch_hold_c = NULL;
	if (!p || !c || !touch_client_alive(c) || touch_movec)
		return 0;
	if (p->mode == TouchClient) {
		if ((tp = wlr_seat_touch_get_point(seat, p->id)) && tp->client)
			wlr_seat_touch_notify_cancel(seat, tp->client);
	} else if (p->mode == TouchEmu) {
		touch_emu_button(penumbra_monotonic_ms() & 0xffffffff, WL_POINTER_BUTTON_STATE_RELEASED);
	} else {
		return 0;
	}
	touch_move_begin(p, c);
	return 0;
}

void
touchdown(struct wl_listener *listener, void *data)
{
	struct wlr_touch_down_event *ev = data;
	struct wlr_surface *surface = NULL;
	Client *c = NULL;
	LayerSurface *l = NULL;
	TouchPt *p = NULL;
	double lx, ly, sx = 0, sy = 0;
	int i;

	/* palm rejection: the hand resting on the screen while the pen is near */
	if (pen_inprox && touchpalmreject)
		return;
	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	touch_note(1);
	wlr_cursor_absolute_to_layout_coords(cursor, &ev->touch->base, ev->x, ev->y, &lx, &ly);
	ripple_start(lx, ly);

	for (i = 0; i < TOUCH_MAXPTS; i++)
		if (touchpts[i].mode == TouchFree) {
			p = &touchpts[i];
			break;
		}
	if (!p)
		return;
	memset(p, 0, sizeof(*p));
	p->id = ev->touch_id;
	p->lx = p->lx0 = lx;
	p->ly = p->ly0 = ly;
	p->k = 1.0;
	p->mode = TouchIgnore;

	/* a second finger joins a canvas pan: becomes a pinch */
	if (touch_count(TouchPan) > 0) {
		p->mode = TouchPan;
		touch_pan_reset();
		return;
	}
	/* only one finger can drive the emulated mouse / a window drag / a slider */
	if (touch_count(TouchEmu) || touch_count(TouchMove) || touch_count(TouchSlider))
		return;

	xytonode(lx, ly, &surface, &c, &l, &sx, &sy);
	selmon = xytomon(lx, ly);

	/* a new window waits for its region: the finger draws it like the mouse does */
	if (spawnregion_active && !locked) {
		p->mode = TouchEmu;
		touch_emu_move(ev->time_msec, lx, ly);
		touch_emu_button(ev->time_msec, WL_POINTER_BUTTON_STATE_PRESSED);
		return;
	}

	if (bar_hover && !locked) {
		Monitor *bm = bar_hover;
		if (bar_slider_begin(bm, lx, ly, touchsliderpad)) {
			p->mode = TouchSlider;
		} else {
			/* the bar works with the mouse code: tap = left click */
			wlr_cursor_warp_closest(cursor, NULL, lx, ly);
			bar_click(bm, lx, ly, BTN_LEFT, 0);
		}
		return;
	}

	if (surface) {
		if (!locked && wlr_surface_accepts_touch(surface, seat)) {
			if (c && (!client_is_unmanaged(c) || client_wants_focus(c)))
				focusclient(c, 1);
			if (c && !c->isfullscreen && c->mon && fabs(c->mon->zoom_scale - 1.0) >= 1e-9)
				p->k = 1.0 / c->mon->zoom_scale;
			p->sx0 = sx;
			p->sy0 = sy;
			p->mode = TouchClient;
			wlr_seat_touch_notify_down(seat, surface, ev->time_msec, ev->touch_id, sx, sy);
		} else {
			p->mode = TouchEmu;
			touch_emu_move(ev->time_msec, lx, ly);
			touch_emu_button(ev->time_msec, WL_POINTER_BUTTON_STATE_PRESSED);
		}
		if (!locked && touch_count(TouchClient) + touch_count(TouchEmu) == 1)
			touch_hold_arm(p, c);
		else
			touch_hold_disarm();
		return;
	}

	if (locked)
		return;

	if (c && !c->isfullscreen) {
		/* window border (when borders are on): drag the window right away */
		touch_move_begin(p, c);
		return;
	}

	if (!c && !l && selmon && !istiling(selmon)) {
		/* empty canvas: pan / pinch */
		touch_panmon = selmon;
		touch_pan_ax = touch_pan_ay = 0;
		canvas_inertia_grab_begin();
		p->mode = TouchPan;
		touch_pan_reset();
	}
}

void
touchmotion(struct wl_listener *listener, void *data)
{
	struct wlr_touch_motion_event *ev = data;
	TouchPt *p = touch_find(ev->touch_id);
	double lx, ly;

	if (!p)
		return;
	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	wlr_cursor_absolute_to_layout_coords(cursor, &ev->touch->base, ev->x, ev->y, &lx, &ly);
	p->lx = lx;
	p->ly = ly;
	/* moved too far: it's a scroll/drag in the app, not a long-press */
	if (p->id == touch_hold_id && hypot(lx - p->lx0, ly - p->ly0) > touchholdslop)
		touch_hold_disarm();

	switch (p->mode) {
	case TouchClient:
		wlr_seat_touch_notify_motion(seat, ev->time_msec, ev->touch_id,
				p->sx0 + (lx - p->lx0) * p->k, p->sy0 + (ly - p->ly0) * p->k);
		break;
	case TouchEmu:
		touch_emu_move(ev->time_msec, lx, ly);
		break;
	case TouchSlider:
		bar_slider_drag(lx, ly);
		break;
	case TouchMove: {
		Client *c = touch_movec;
		double s;
		int nx, ny;

		if (!c || !touch_client_alive(c) || !c->mon) {
			touch_movec = NULL;
			p->mode = TouchIgnore;
			break;
		}
		s = fabs(c->mon->zoom_scale) > 1e-9 ? c->mon->zoom_scale : 1.0;
		nx = (int)llround((lx - touch_moveox - c->mon->zoom_pan_x) / s);
		ny = (int)llround((ly - touch_moveoy - c->mon->zoom_pan_y) / s);
		inertia_sample(nx, ny);
		snap_edges(c, c->mon, &nx, &ny);
		canvas_move_window(c, nx, ny);
		break;
	}
	case TouchPan: {
		double cx, cy, d;
		Monitor *m = touch_panmon;

		if (!m || !touch_pan_points(&cx, &cy, &d))
			break;
		if (touch_pinching && touch_pinch_d0 > 1 && d > 1)
			touch_zoom_to(m, touch_pinch_s0 * d / touch_pinch_d0, cx, cy);
		touch_pan_by(m, cx - touch_cx, cy - touch_cy);
		touch_cx = cx;
		touch_cy = cy;
		break;
	}
	default:
		break;
	}
}

static void
touch_release(TouchPt *p, uint32_t time)
{
	int mode = p->mode;

	p->mode = TouchFree;
	if (p->id == touch_hold_id)
		touch_hold_disarm();
	switch (mode) {
	case TouchClient:
		wlr_seat_touch_notify_up(seat, time, p->id);
		break;
	case TouchEmu:
		touch_emu_button(time, WL_POINTER_BUTTON_STATE_RELEASED);
		break;
	case TouchSlider:
		bar_slider_end();
		break;
	case TouchMove: {
		Client *c = touch_movec;
		touch_movec = NULL;
		if (c && touch_client_alive(c)) {
			c->alpha = activeopacity;  /* it is focused */
			client_apply_alpha(c);
		}
		if (c && touch_client_alive(c) && c->mon) {
			int tagidx = getcurrenttag(c->mon);
			c->home_cx = c->mon->canvas[tagidx].cx;
			c->home_cy = c->mon->canvas[tagidx].cy;
			setmon(c, xytomon(p->lx, p->ly), 0);
			if (!tile_drop(c, p->lx, p->ly))
				inertia_release(c);
		}
		break;
	}
	case TouchPan:
		if (touch_count(TouchPan) == 0) {
			/* last finger lifted: fling the canvas unless it was a pinch */
			if (!touch_pinching && touch_panmon)
				canvas_inertia_release(touch_panmon);
			touch_pinching = 0;
			touch_panmon = NULL;
		} else {
			touch_pan_reset();
			canvas_inertia_grab_begin();
		}
		break;
	default:
		break;
	}
}

void
touchup(struct wl_listener *listener, void *data)
{
	struct wlr_touch_up_event *ev = data;
	TouchPt *p = touch_find(ev->touch_id);

	if (p)
		touch_release(p, ev->time_msec);
}

void
touchcancel(struct wl_listener *listener, void *data)
{
	struct wlr_touch_cancel_event *ev = data;
	TouchPt *p = touch_find(ev->touch_id);

	if (p) {
		touch_pinching = 0;  /* no fling on cancel */
		touch_release(p, ev->time_msec);
	}
}

void
touchframe(struct wl_listener *listener, void *data)
{
	wlr_seat_touch_notify_frame(seat);
}
