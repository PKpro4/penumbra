/*
 * Pen (stylus) support for screens with a built-in digitizer, like the
 * ThinkPad X380 Yoga's Wacom pen.
 *
 *  - the pen is mapped to its own screen (the built-in panel), 1:1 under the
 *    tip, and follows the screen rotation (wlroots rotates absolute input
 *    with the output transform)
 *  - apps that speak tablet-v2 (Krita, GIMP, Inkscape, Rnote, Xournal++,
 *    MyPaint, XWayland apps, ...) get the real pen: pressure, tilt, eraser,
 *    barrel buttons; no duplicate mouse events
 *  - a stroke stays on the window it started in, even when the pen crosses
 *    its edge or a popup
 *  - everywhere else (bar, canvas, apps without pen support) the pen acts as
 *    a mouse: tip = left click, lower barrel button = right click, upper
 *    barrel button = middle click
 *  - palm rejection: touches are ignored while the pen hovers over the screen
 *  - the pen tip focuses the window it touches
 */

#ifndef BTN_STYLUS
#define BTN_STYLUS 0x14b
#endif
#ifndef BTN_STYLUS2
#define BTN_STYLUS2 0x14c
#endif

static void tabletapplymap(double x, double y, struct wlr_input_device *dev);

/* one per physical tool: the pen tip and the eraser end are separate tools */
typedef struct {
	struct wlr_tablet_v2_tablet_tool *v2;
	struct wl_listener destroy;
	struct wl_listener set_cursor;
} PenTool;

/* Maps the pen to its screen: the built-in panel (touchoutput, "eDP"),
 * else the first output. */
static void
pen_map(struct wlr_input_device *dev, Monitor *exclude)
{
	Monitor *m, *best = NULL;

	wl_list_for_each(m, &mons, link) {
		if (m == exclude || !m->wlr_output->enabled)
			continue;
		if (!best || (touchoutput[0] && !strncmp(m->wlr_output->name, touchoutput,
				strlen(touchoutput)) && strncmp(best->wlr_output->name, touchoutput,
				strlen(touchoutput))))
			best = m;
	}
	wlr_cursor_map_input_to_region(cursor, dev, NULL);
	wlr_cursor_map_input_to_output(cursor, dev, best ? best->wlr_output : NULL);
}

static void
pen_remap_all(Monitor *exclude)
{
	if (tablet)
		pen_map(tablet->wlr_device, exclude);
}

static void
pen_tool_destroy(struct wl_listener *listener, void *data)
{
	PenTool *pt = wl_container_of(listener, pt, destroy);

	if (tablet_tool == pt->v2) {
		destroytabletsurfacenotify(NULL, NULL);
		tablet_tool = NULL;
		pen_down = 0;
		pen_inprox = 0;
	}
	wl_list_remove(&pt->destroy.link);
	wl_list_remove(&pt->set_cursor.link);
	free(pt);
}

/* an app sets the cursor image for the pen */
static void
pen_tool_set_cursor(struct wl_listener *listener, void *data)
{
	struct wlr_tablet_v2_event_cursor *ev = data;

	if (spawnregion_active || (cursor_mode != CurNormal && cursor_mode != CurPressed))
		return;
	if (tablet_curr_surface && ev->seat_client
			&& ev->seat_client->client == wl_resource_get_client(tablet_curr_surface->resource))
		wlr_cursor_set_surface(cursor, ev->surface, ev->hotspot_x, ev->hotspot_y);
}

static struct wlr_tablet_v2_tablet_tool *
pen_tool_get(struct wlr_tablet_tool *tool)
{
	PenTool *pt = tool->data;

	if (pt)
		return pt->v2;
	pt = ecalloc(1, sizeof(*pt));
	pt->v2 = wlr_tablet_tool_create(tablet_mgr, seat, tool);
	pt->destroy.notify = pen_tool_destroy;
	wl_signal_add(&tool->events.destroy, &pt->destroy);
	pt->set_cursor.notify = pen_tool_set_cursor;
	wl_signal_add(&pt->v2->events.set_cursor, &pt->set_cursor);
	tool->data = pt;
	return pt->v2;
}

/* surface units per layout pixel for a surface of client c (canvas zoom) */
static double
pen_scale(Client *c)
{
	if (c && c->mon && !c->isfullscreen && c->mon->zoom_scale > 1e-9)
		return 1.0 / c->mon->zoom_scale;
	return 1.0;
}

/* Which surface the pen is over (hovering): sends proximity in/out and the
 * position. Apps without tablet support get mouse events instead. */
static void
pen_hover(uint32_t time)
{
	struct wlr_surface *surface = NULL;
	double sx = 0, sy = 0;

	xytonode(cursor->x, cursor->y, &surface, NULL, NULL, &sx, &sy);
	if (surface && (!tablet || !wlr_surface_accepts_tablet_v2(surface, tablet)))
		surface = NULL;

	if (surface != tablet_curr_surface) {
		if (tablet_curr_surface) {
			wlr_tablet_v2_tablet_tool_notify_proximity_out(tablet_tool);
			if (tablet_pad)
				wlr_tablet_v2_tablet_pad_notify_leave(tablet_pad, tablet_curr_surface);
			wl_list_remove(&destroy_tablet_surface_listener.link);
		}
		if (surface) {
			/* the app follows the pen now, not the mouse */
			wlr_seat_pointer_notify_clear_focus(seat);
			if (tablet_pad)
				wlr_tablet_v2_tablet_pad_notify_enter(tablet_pad, tablet, surface);
			wlr_tablet_v2_tablet_tool_notify_proximity_in(tablet_tool, tablet, surface);
			wl_signal_add(&surface->events.destroy, &destroy_tablet_surface_listener);
		}
		tablet_curr_surface = surface;
	}

	if (surface)
		wlr_tablet_v2_tablet_tool_notify_motion(tablet_tool, sx, sy);
	else
		motionnotify(time, NULL, 0, 0, 0, 0);  /* mouse emulation: bar, canvas, plain apps */
}

/* the pen moved (x, y are 0..1 over its screen) */
static void
pen_motion(bool change_x, bool change_y, double x, double y, double dx, double dy, uint32_t time)
{
	double aw = tablet_area[2] > 0 ? tablet_area[2] : 1.0;
	double ah = tablet_area[3] > 0 ? tablet_area[3] : 1.0;

	if (!tablet_tool || !tablet || (!change_x && !change_y))
		return;
	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	if (tabletmaptosurface)
		tabletapplymap(x, y, tablet->wlr_device);

	x = (MAX(tablet_area[0], MIN(tablet_area[0] + aw, x)) - tablet_area[0]) / aw;
	y = (MAX(tablet_area[1], MIN(tablet_area[1] + ah, y)) - tablet_area[1]) / ah;
	switch (tablet_tool->wlr_tool->type) {
	case WLR_TABLET_TOOL_TYPE_LENS:
	case WLR_TABLET_TOOL_TYPE_MOUSE:
		wlr_cursor_move(cursor, tablet->wlr_device, dx, dy);
		break;
	default:
		wlr_cursor_warp_absolute(cursor, tablet->wlr_device,
				change_x ? x : NAN, change_y ? y : NAN);
		break;
	}

	if (pen_down == 1 && tablet_curr_surface) {
		/* drawing: keep sending to the window the stroke started in */
		wlr_tablet_v2_tablet_tool_notify_motion(tablet_tool,
				pen_sx0 + (cursor->x - pen_cx0) * pen_k,
				pen_sy0 + (cursor->y - pen_cy0) * pen_k);
		return;
	}
	if (pen_down == 2) {
		motionnotify(time, NULL, 0, 0, 0, 0);  /* emulated mouse drag */
		return;
	}
	pen_hover(time);
}

/* a fake mouse button from the pen (apps without tablet support) */
static void
pen_fake_button(uint32_t button, int pressed, uint32_t time)
{
	struct wlr_pointer_button_event ev = {
		.button = button,
		.state = pressed ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED,
		.time_msec = time,
	};
	buttonpress(NULL, &ev);
}
