/*
 * Focus effects and window separation.
 *
 * Focus border: the focused window gets a border line drawn around it (on the
 * existing outer_border rects, outside the window so layouts do not change).
 * Its colour fades between the unfocused and the focused colour over
 * focusduration. Needs obw == 0 (the compiled-in outer border is off).
 * Focus pop: a window that gains focus grows from 97% to 100% (c->fscale,
 * multiplied into the buffer sizes like the orbit's oscale).
 * Separation: a floating window that was moved/resized/opened is pushed away
 * from the floating windows it overlaps (or is closer to than windowgap) along
 * the axis that needs the smallest move, sliding with the tile animation.
 * Settings (config_appearance.h / config_animation.h, live via settings.h):
 * focusborder, focusborderpx, borderunfocused, animatefocus, focusduration,
 * separate, windowgap.
 */

#define FOCUS_POP_FROM 0.97
#define FOCUS_BEZIER "0.46,1.0,0.29,0.99"

/* size factor of the focus pop (1 while orbiting or when settled) */
static double
focusfx_scale(Client *c)
{
	if (c->fscale <= 1e-6 || (c->mon && orbit_busy(c->mon)))
		return 1.0;
	return c->fscale;
}

/* c gained (1) or lost (0) the focus */
static void
focusfx_start(Client *c, int gained)
{
	uint64_t now = penumbra_monotonic_ms();

	c->fon = gained;
	if (!c->mon || !client_surface(c)->mapped || !animatefocus || adur(focusduration) <= 0.0) {
		c->fm_anim = c->fs_anim = 0;
		c->fmix = gained ? 1.0 : 0.0;
		c->fscale = 1.0;
		if (c->mon && client_surface(c)->mapped)
			zoom_update_scene_client(c);
		return;
	}
	c->fm_from = c->fmix;
	c->fm_t0 = now;
	c->fm_anim = 1;
	if (gained && !orbit_busy(c->mon)) {
		c->fs_t0 = now;
		c->fs_anim = 1;
		c->fscale = FOCUS_POP_FROM;
	}
	zoom_update_scene_client(c);
	wlr_output_schedule_frame(c->mon->wlr_output);
}

/* Called every frame from rendermon. */
static void
focusfx_step(Monitor *m)
{
	Client *c;
	double t, e, to;
	int busy = 0;

	wl_list_for_each(c, &clients, link) {
		if (c->mon != m || (!c->fm_anim && !c->fs_anim))
			continue;
		if (c->fm_anim) {
			to = c->fon ? 1.0 : 0.0;
			t = aprog(c->fm_t0, focusduration);
			if (t >= 1.0) {
				c->fmix = to;
				c->fm_anim = 0;
			} else {
				c->fmix = c->fm_from + (to - c->fm_from) * bezier_ease(FOCUS_BEZIER, t);
				busy = 1;
			}
		}
		if (c->fs_anim) {
			t = aprog(c->fs_t0, focusduration);
			if (t >= 1.0) {
				c->fscale = 1.0;
				c->fs_anim = 0;
			} else {
				e = bezier_ease(FOCUS_BEZIER, t);
				c->fscale = FOCUS_POP_FROM + (1.0 - FOCUS_POP_FROM) * e;
				busy = 1;
			}
		}
		zoom_update_scene_client(c);
	}
	if (busy)
		wlr_output_schedule_frame(m->wlr_output);
}

/* Sizes, places and colours the focus border; called from
 * zoom_update_scene_client with the on-screen size gw x gh (on = 0 for
 * fullscreen windows: no border). */
static void
focusfx_border(Client *c, int on, int gw, int gh)
{
	static const float none[4] = {0, 0, 0, 0};
	const float *fc, *uc;
	float col[4];
	int i, fb, vis;

	if (c->obw || c->ibw)  /* the compiled-in borders are in use */
		return;
	/* the border width glides between the unfocused outline and the focused border with the colour fade */
	fb = 0;
	if (on) {
		int ub = borderunfocused ? unfocusedborderpx : 0, fo = focusborder ? focusborderpx : 0;
		fb = (int)llround((double)ub + (double)(fo - ub) * c->fmix);
	}
	if (on && c->ugp > 0.0)  /* urgent pulse */
		fb = MAX(fb, 2) + (int)(c->ugp * 4.0);
	if (fb > 0) {
		fb = MAX(1, (int)llround((double)fb * (double)gw / (double)MAX(1, c->geom.width)));
		fc = c->isurgent ? urgent_outer_border_color : focused_outer_border_color;
		uc = c->isurgent ? urgent_outer_border_color
				: borderunfocused ? unfocused_outer_border_color : none;
		for (i = 0; i < 4; i++)
			col[i] = uc[i] + (fc[i] - uc[i]) * (float)c->fmix;
		vis = col[3] > 0.002f;
		for (i = 0; i < 4; i++) {
			wlr_scene_rect_set_color(c->outer_border[i], col);
			wlr_scene_node_set_enabled(&c->outer_border[i]->node, vis);
		}
		wlr_scene_rect_set_size(c->outer_border[0], gw + 2 * fb, fb);
		wlr_scene_node_set_position(&c->outer_border[0]->node, -fb, -fb);
		wlr_scene_rect_set_size(c->outer_border[1], gw + 2 * fb, fb);
		wlr_scene_node_set_position(&c->outer_border[1]->node, -fb, gh);
		wlr_scene_rect_set_size(c->outer_border[2], fb, gh);
		wlr_scene_node_set_position(&c->outer_border[2]->node, -fb, 0);
		wlr_scene_rect_set_size(c->outer_border[3], fb, gh);
		wlr_scene_node_set_position(&c->outer_border[3]->node, gw, 0);
	} else {
		for (i = 0; i < 4; i++)
			wlr_scene_node_set_enabled(&c->outer_border[i]->node, 0);
	}
}

/* Is c a free-floating window that takes part in separation? */
static int
sep_ok(Client *c, Monitor *m)
{
	return c->mon == m && VISIBLEON(c, m) && !c->isfullscreen && !c->oin
		&& !client_is_unmanaged(c) && c != waiting_geo_client && !c->opening
		&& client_surface(c)->mapped && !client_get_parent(c)
		&& !(istiling(m) && tile_managed(c, m));
}

/* Slides c away from the floating windows it touches (see top of file). */
static void
separate_client(Client *c)
{
	Monitor *m = c ? c->mon : NULL;
	Client *o;
	struct wlr_box b, ob;
	int pass, moved = 0, g = windowgap, hit, l, r, u, d;

	if (!separate || !m || orbit_busy(m) || !sep_ok(c, m))
		return;
	b = c->tanim ? c->ta_to : c->geom;
	for (pass = 0; pass < 4; pass++) {
		hit = 0;
		wl_list_for_each(o, &clients, link) {
			if (o == c || !sep_ok(o, m))
				continue;
			ob = o->tanim ? o->ta_to : o->geom;
			if (b.x >= ob.x + ob.width + g || ob.x >= b.x + b.width + g
					|| b.y >= ob.y + ob.height + g || ob.y >= b.y + b.height + g)
				continue;
			/* moves that clear o on each side; take the smallest */
			l = (ob.x - g - b.width) - b.x;
			r = (ob.x + ob.width + g) - b.x;
			u = (ob.y - g - b.height) - b.y;
			d = (ob.y + ob.height + g) - b.y;
			if (abs(r) < abs(l)) l = r;  /* best horizontal move */
			if (abs(d) < abs(u)) u = d;  /* best vertical move */
			if (abs(l) <= abs(u))
				b.x += l;
			else
				b.y += u;
			hit = moved = 1;
		}
		if (!hit)
			break;
	}
	if (moved) {
		c->inertia = 0;
		tile_place(c, b, 1);
	}
}
