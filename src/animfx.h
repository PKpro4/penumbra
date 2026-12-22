/*
 * Extra animations: urgent wiggle and click ripple. (The open / close styles,
 * the fullscreen grow and the "zoom through" tag style live in the close/open
 * animation code of penumbra.c; adur() there applies the global animspeed.)
 *
 * Urgent wiggle: a window that becomes urgent shakes sideways (c->ugx, added
 * to its scene position in zoom_update_scene_client) and pulses its border
 * (c->ugp, read by focusfx_border) for half a second; if it is still urgent
 * and unfocused after 4 s it does it again, three repeats at most. The
 * repeat uses one lazily created timer, so nothing runs while idle.
 * Click ripple: one scene rect with rounded corners (a disc) in &scene->tree,
 * which xytonode never walks, grows and fades where a button or finger went
 * down. Both are stepped from rendermon before the idle-redraw guard and ask
 * for frames only while they run.
 * Settings: animateurgent, clickripple, animations, animspeed.
 */

#define URGENT_SECS 0.5
#define URGENT_REPEAT_SECS 4.0
#define URGENT_REPEATS 3
#define RIPPLE_SECS 0.35

static struct wl_event_source *ug_timer;
static struct wlr_scene_rect *rp_rect;
static uint64_t rp_t0;
static int rp_on;
static Monitor *rp_mon;
static double rp_x, rp_y;

static void
urgentfx_begin(Client *c)
{
	if (!animateurgent || adur(URGENT_SECS) <= 0.0 || !c->mon
			|| !client_surface(c)->mapped || orbit_busy(c->mon))
		return;
	c->ug_t0 = penumbra_monotonic_ms();
	c->ug_anim = 1;
	wlr_output_schedule_frame(c->mon->wlr_output);
}

/* c just became urgent */
static void
urgentfx_start(Client *c)
{
	c->ug_rep = 0;
	c->ug_wait = 0;
	urgentfx_begin(c);
}

/* arms the repeat timer for the earliest waiting window (or disarms it) */
static void
urgentfx_arm(void)
{
	Client *c;
	uint64_t now = penumbra_monotonic_ms(), first = 0;
	int any = 0;

	if (!ug_timer)
		return;
	wl_list_for_each(c, &clients, link)
		if (c->ug_wait && (!any || c->ug_next < first)) {
			first = c->ug_next;
			any = 1;
		}
	wl_event_source_timer_update(ug_timer, any ? (first > now ? (int)(first - now) + 1 : 1) : 0);
}

static int
urgentfx_timer(void *data)
{
	Client *c;
	uint64_t now = penumbra_monotonic_ms();

	(void)data;
	wl_list_for_each(c, &clients, link) {
		if (!c->ug_wait || now < c->ug_next)
			continue;
		c->ug_wait = 0;
		if (c->isurgent && c->mon && c != focustop(c->mon) && c->ug_rep < URGENT_REPEATS) {
			c->ug_rep++;
			urgentfx_begin(c);
		}
	}
	urgentfx_arm();
	return 0;
}

/* Called every frame from rendermon. */
static void
urgentfx_step(Monitor *m)
{
	Client *c;
	double t;
	int busy = 0;

	wl_list_for_each(c, &clients, link) {
		if (!c->ug_anim || c->mon != m)
			continue;
		t = aprog(c->ug_t0, URGENT_SECS);
		if (t >= 1.0 || orbit_busy(m)) {
			c->ug_anim = 0;
			c->ugx = c->ugp = 0.0;
			if (t >= 1.0 && c->isurgent && c->ug_rep < URGENT_REPEATS && animateurgent) {
				if (!ug_timer)
					ug_timer = wl_event_loop_add_timer(event_loop, urgentfx_timer, NULL);
				c->ug_wait = 1;
				c->ug_next = penumbra_monotonic_ms() + (uint64_t)(adur(URGENT_REPEAT_SECS) * 1000.0);
				urgentfx_arm();
			}
		} else {
			c->ugx = 8.0 * (1.0 - t) * sin(t * 6.0 * 3.14159265358979);  /* three swings, decaying */
			c->ugp = sin(t * 3.14159265358979);
			busy = 1;
		}
		zoom_update_scene_client(c);
	}
	if (busy)
		wlr_output_schedule_frame(m->wlr_output);
}

/* a button / finger went down at layout position x, y */
static void
ripple_start(double x, double y)
{
	static const float none[4] = {0};
	Monitor *m;

	if (!clickripple || locked || adur(RIPPLE_SECS) <= 0.0 || !(m = xytomon(x, y)))
		return;
	if (!rp_rect && !(rp_rect = wlr_scene_rect_create(&scene->tree, 8, 8, none)))
		return;
	rp_x = x;
	rp_y = y;
	rp_mon = m;
	rp_t0 = penumbra_monotonic_ms();
	rp_on = 1;
	wlr_scene_node_raise_to_top(&rp_rect->node);
	wlr_scene_node_set_enabled(&rp_rect->node, 1);
	wlr_output_schedule_frame(m->wlr_output);
}

/* Called every frame from rendermon. */
static void
ripple_step(Monitor *m)
{
	float col[4];
	double t, e, a;
	int sz;

	if (!rp_on || rp_mon != m)
		return;
	t = aprog(rp_t0, RIPPLE_SECS);
	if (t >= 1.0 || locked) {
		rp_on = 0;
		wlr_scene_node_set_enabled(&rp_rect->node, 0);
		return;
	}
	e = 1.0 - (1.0 - t) * (1.0 - t);
	sz = (int)llround(8.0 + 62.0 * e);
	a = 0.28 * (1.0 - t);
	th_tofloat(th_cur[ThAccent], col);
	col[0] *= (float)a;  /* scene rect colours are premultiplied */
	col[1] *= (float)a;
	col[2] *= (float)a;
	col[3] = (float)a;
	wlr_scene_rect_set_size(rp_rect, sz, sz);
	wlr_scene_rect_set_color(rp_rect, col);
	wlr_scene_rect_set_corner_radius(rp_rect, sz / 2, CORNER_LOCATION_ALL);
	wlr_scene_node_set_position(&rp_rect->node, (int)llround(rp_x) - sz / 2, (int)llround(rp_y) - sz / 2);
	wlr_output_schedule_frame(m->wlr_output);
}
