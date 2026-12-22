/*
 * Parallax: pointer tilt of the wallpaper, a faint dot layer in front of it and
 * the lag of background windows while the canvas pans. Strength and switches
 * are live settings (config_appearance.h); `parallax` scales every effect.
 * The wallpaper pan/zoom part lives in wallpaper.h.
 */

#define PARA_NDOTS 70
/* drift step: 10 Hz (20 Hz when fast, a dot only moves when its pixel changes); the timer only runs while the drift is on */
#define PARA_TICK_MS() (parallaxdrift * parallax > 12.0 ? 50 : 100)

static struct wlr_scene_tree *dots_layer;
static struct wl_event_source *dots_timer;
static struct {
	struct wlr_scene_rect *r;
	double fx, fy;  /* position in the field, 0..1 */
	int sz, px, py;  /* size and last placed position */
	float alpha;
} dots[PARA_NDOTS];
static double dots_drift;  /* px travelled upward so far */
static uint32_t dots_fg;  /* colour the rects currently have */
static int dots_made;

/* wallpaper tilt: eased against the pointer, once per frame of the monitor */
static void
para_pointer_step(Monitor *m)
{
	double tx = 0.0, ty = 0.0, dt, a;
	uint64_t now = penumbra_monotonic_ms();

	if (wallpaper_mode == 1 && parallaxpointer > 0 && parallax > 0.0 && m->m.width > 0 && m->m.height > 0) {
		tx = -MIN(1.0, MAX(-1.0, (cursor->x - (m->m.x + m->m.width / 2.0)) / (m->m.width / 2.0)));
		ty = -MIN(1.0, MAX(-1.0, (cursor->y - (m->m.y + m->m.height / 2.0)) / (m->m.height / 2.0)));
		tx *= parallaxpointer * parallax;
		ty *= parallaxpointer * parallax;
	}
	dt = m->pp_ms ? MIN(0.1, (double)(now - m->pp_ms) / 1000.0) : 0.016;
	m->pp_ms = now;
	if (fabs(tx - m->pp_x) < 0.05 && fabs(ty - m->pp_y) < 0.05) {
		if (m->pp_x == tx && m->pp_y == ty)
			return;
		m->pp_x = tx;
		m->pp_y = ty;
	} else {
		a = 1.0 - exp(-8.0 * dt);
		m->pp_x += (tx - m->pp_x) * a;
		m->pp_y += (ty - m->pp_y) * a;
		wlr_output_schedule_frame(m->wlr_output);  /* still gliding */
	}
	wallpaper_update(m);
}

/* pointer moved: wake the monitor under it so the tilt can start easing */
static void
para_pointer_kick(void)
{
	struct wlr_output *o;

	if (parallaxpointer <= 0 || parallax <= 0.0 || wallpaper_mode != 1)
		return;
	if ((o = wlr_output_layout_output_at(output_layout, cursor->x, cursor->y)))
		wlr_output_schedule_frame(o);
}

/* position of the dots for the current canvas pan + drift; only moves rects whose pixel changed */
static void
dots_update(void)
{
	struct wlr_box box;
	Monitor *m = selmon;
	double panx = 0.0, pany = 0.0, z, fx, fy;
	float col[4], a;
	int i, x, y, on = parallaxdots && parallax > 0.0;

	if (!dots_layer)
		return;
	wlr_scene_node_set_enabled(&dots_layer->node, on);
	if (!on || !m)
		return;
	if (!dots_made) {  /* made on first use: nothing allocated while the layer is off */
		for (i = 0; i < PARA_NDOTS; i++) {
			unsigned int h = (unsigned int)(i + 1) * 2654435761u;
			dots[i].fx = (double)((h >> 8) & 0xffff) / 65536.0;
			dots[i].fy = (double)(((h * 40503u) >> 8) & 0xffff) / 65536.0;
			dots[i].sz = 2 + ((h >> 5) & 1);
			dots[i].alpha = 0.10f + 0.08f * (float)((h >> 13) & 0xff) / 255.0f;
			dots[i].px = dots[i].py = -100000;
			dots[i].r = wlr_scene_rect_create(dots_layer, dots[i].sz, dots[i].sz, (float[4]){0});
		}
		dots_made = 1;
		dots_fg = 0;
	}
	if (dots_fg != th_cur[ThFg]) {
		dots_fg = th_cur[ThFg];
		th_tofloat(dots_fg, col);
		for (i = 0; i < PARA_NDOTS; i++) {
			a = dots[i].alpha;
			wlr_scene_rect_set_color(dots[i].r, (float[4]){col[0] * a, col[1] * a, col[2] * a, a});
		}
	}
	if (m->canvas && !orbit_busy(m)) {
		z = m->zoom_scale;
		fx = m->w.x + m->w.width / 2.0;
		fy = m->w.y + m->w.height / 2.0;
		panx = 1.4 * parallax * ((m->canvas[getcurrenttag(m)].cx + m->pan_off_x) * z + (m->zoom_pan_x - fx * (1.0 - z)));
		pany = 1.4 * parallax * ((m->canvas[getcurrenttag(m)].cy + m->pan_off_y) * z + (m->zoom_pan_y - fy * (1.0 - z)));
	}
	wlr_output_layout_get_box(output_layout, NULL, &box);
	if (box.width <= 0 || box.height <= 0)
		return;
	for (i = 0; i < PARA_NDOTS; i++) {
		x = (int)floor(fmod(dots[i].fx * box.width + panx, box.width) + 0.5);
		y = (int)floor(fmod(dots[i].fy * box.height + pany - dots_drift, box.height) + 0.5);
		if (x < 0) x += box.width;
		if (y < 0) y += box.height;
		if (x == dots[i].px && y == dots[i].py)
			continue;
		dots[i].px = x;
		dots[i].py = y;
		wlr_scene_node_set_position(&dots[i].r->node, box.x + x, box.y + y);
	}
}

static int
dots_tick(void *data)
{
	Monitor *m;
	Client *fc;
	int live = 0;

	dots_drift += parallaxdrift * parallax * PARA_TICK_MS() / 1000.0;
	/* nothing to see while locked, asleep, covered by a fullscreen window or in orbit/globe */
	if (!locked)
		wl_list_for_each(m, &mons, link)
			if (m->wlr_output->enabled && !m->asleep && !orbit_busy(m)
					&& !((fc = focustop(m)) && fc->isfullscreen))
				live = 1;
	if (live)
		dots_update();
	if (dots_timer)
		wl_event_source_timer_update(dots_timer, PARA_TICK_MS());
	return 0;
}

/* (re)start or stop the dots after a setting changed; the timer only runs while they drift */
static void
dots_sync(void)
{
	if (!dots_layer)
		return;
	if (!dots_timer)
		dots_timer = wl_event_loop_add_timer(event_loop, dots_tick, NULL);
	dots_update();
	wl_event_source_timer_update(dots_timer,
			parallaxdots && parallax > 0.0 && parallaxdrift > 0.0 ? PARA_TICK_MS() : 0);
}

/* extra offset (layout px, before zoom) of a window behind the focused one while the canvas pan animates:
 * a bump that is zero at the start and at the end, so the picture matches c->geom at rest */
static void
para_window_off(Client *c, Monitor *m, double *ox, double *oy)
{
	Client *t;
	int rank = 0;
	double u, k;

	*ox = *oy = 0.0;
	if (!m->pan_anim || windowparallax <= 0.0 || parallax <= 0.0 || orbit_busy(m))
		return;
	wl_list_for_each(t, &fstack, flink) {
		if (!VISIBLEON(t, m))
			continue;
		if (t == c)
			break;
		rank++;
	}
	if (!rank)
		return;
	k = windowparallax * parallax * MIN(rank, 3);
	if (m->pan_from_x != 0.0) {
		u = m->pan_off_x / m->pan_from_x;
		*ox = k * 4.0 * u * (1.0 - u) * m->pan_from_x;
	}
	if (m->pan_from_y != 0.0) {
		u = m->pan_off_y / m->pan_from_y;
		*oy = k * 4.0 * u * (1.0 - u) * m->pan_from_y;
	}
}
