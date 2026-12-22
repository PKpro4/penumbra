/*
 * Orbit mode (Super+Shift+O), modelled on the "Orbital" layout of
 * nszmak35/progressive: the focused window becomes the sun in the middle of
 * the screen and every other window of the tag circles it on one shared ring.
 * Super+Shift+S tilts the ring into a perspective view (far windows smaller
 * and behind the sun, near ones bigger and in front).
 *
 * Only scene nodes move: positions are written to c->geom every frame (as
 * the tile slide does) and the 3D size goes through c->oscale, which
 * zoom_update_scene_client() multiplies into the buffer sizes, so apps never
 * get a configure event while orbiting. The view is eased with the factor
 * 1 - exp(-5 dt), so entering, leaving and changing the ring all glide.
 * Settings (config_animation.h, live via settings.h): orbitenable,
 * orbitspeed, orbitgap, orbitrings, orbitringalpha, orbitpitch, orbit3d.
 */

#define ORBIT_PI 3.14159265358979323846  /* M_PI needs more than POSIX feature macros */
#define ORBIT_MAX 64
#define ORBIT_DOTS 96
#define ORBIT_CAM 1400.0  /* camera distance of the 3D view */

typedef struct OrbitMon {
	int on;  /* orbiting */
	int glide;  /* windows are still flying back after leaving */
	int view3d;
	uint32_t tagset;  /* tags shown when it started */
	uint64_t last_ms;
	double a0, w;  /* ring angle (deg) and its current speed (deg/s) */
	double R;  /* ring radius drawn right now */
	double cx, cy;  /* ring centre (canvas coords) */
	double e, e_from, e_target;  /* camera elevation: 90 = looking straight down (2D) */
	uint64_t e_t0;
	int eanim;
	double fade;  /* ring dots opacity factor 0..1 */
	struct wlr_scene_tree *tree;
	struct wlr_scene_rect *dot[ORBIT_DOTS];
} OrbitMon;

static OrbitMon *
orbit_get(Monitor *m)
{
	if (!m->orbit)
		m->orbit = ecalloc(1, sizeof(OrbitMon));
	return m->orbit;
}

static int
orbit_busy(Monitor *m)
{
	return (m && m->orbit && (m->orbit->on || m->orbit->glide)) || globe_busy(m);  /* the globe counts too: same hooks */
}

static int
orbit_eligible(Client *c, Monitor *m)
{
	return c->mon == m && VISIBLEON(c, m) && !c->isfullscreen && !c->opening
		&& !client_is_unmanaged(c) && c != waiting_geo_client
		&& client_surface(c)->mapped && !client_get_parent(c);
}

/* Puts c back where it was before orbiting, at once. */
static void
orbit_release(Client *c)
{
	c->oin = 0;
	c->oscale = 1.0;
	if (!c->isfullscreen)
		resize(c, c->osave, 0);
	else
		zoom_update_scene_client(c);
}

/* Leaves orbit mode without any animation (tag switch, mouse drag, tiling). */
static void
orbit_stop_now(Monitor *m)
{
	Client *c;
	OrbitMon *o = m ? m->orbit : NULL;

	globe_stop_now(m);
	if (!o || (!o->on && !o->glide))
		return;
	o->on = o->glide = 0;
	wl_list_for_each(c, &clients, link)
		if (c->oin && c->mon == m)
			orbit_release(c);
	if (istiling(m))
		tile_arrange(m, 1);
}

static void
orbit_dots_create(OrbitMon *o)
{
	static const float col[4] = WAL_ACCENT;
	int i;

	o->tree = wlr_scene_tree_create(layers[LyrTile]);
	wlr_scene_node_lower_to_bottom(&o->tree->node);  /* above the wallpaper, below windows */
	for (i = 0; i < ORBIT_DOTS; i++)
		o->dot[i] = wlr_scene_rect_create(o->tree, 3, 3, col);
	wlr_scene_node_set_enabled(&o->tree->node, 0);
}

static void
orbit_dots_update(Monitor *m, OrbitMon *o)
{
	static const float col[4] = WAL_ACCENT;
	double zs = m->zoom_scale, ce = cos(o->e * ORBIT_PI / 180.0), se = sin(o->e * ORBIT_PI / 180.0);
	double w3 = fmin(1.0, fmax(0.0, (90.0 - o->e) / (90.0 - orbitpitch)));
	double a, x, z, k, near, al, c[4];
	int i, j;

	if (!o->tree)
		orbit_dots_create(o);
	wlr_scene_node_set_enabled(&o->tree->node, o->fade > 0.0);
	if (o->fade <= 0.0)
		return;
	for (i = 0; i < ORBIT_DOTS; i++) {
		a = 2.0 * ORBIT_PI * i / ORBIT_DOTS;
		x = o->R * cos(a);
		z = o->R * sin(a);
		k = fmax(ORBIT_CAM, 2.2 * o->R) / (fmax(ORBIT_CAM, 2.2 * o->R) - z * ce);  /* camera stays outside big rings */
		near = 1.0 - w3 + w3 * (sin(a) + 1.0) / 2.0;
		al = fmin(1.0, orbitringalpha * o->fade * (0.4 + 0.6 * near));
		for (j = 0; j < 3; j++)
			c[j] = col[j] * al;
		c[3] = al;
		wlr_scene_node_set_position(&o->dot[i]->node,
			(int)llround((o->cx + x * k + m->pan_off_x) * zs + m->zoom_pan_x + m->tag_off_x - 1.0),
			(int)llround((o->cy + z * se * k + m->pan_off_y) * zs + m->zoom_pan_y - 1.0));
		wlr_scene_rect_set_color(o->dot[i], (float[4]){ (float)c[0], (float)c[1], (float)c[2], (float)c[3] });
	}
}

/* Called every frame from rendermon. */
static void
orbit_step(Monitor *m)
{
	OrbitMon *o = m->orbit;
	Client *c, *sun = NULL, *all[ORBIT_MAX], *sat[ORBIT_MAX];
	double zr[ORBIT_MAX];  /* depth (ring z) of each satellite */
	uint64_t now;
	double dt, k, s, tcx, tcy, rs, maxext = 8.0, R = 0.0, n = 1.0, e_t, ce, se, a, dx, dy, r, os;
	double tx, ty, tos, hw, hh, z, ang;
	int i, j, na = 0, ns = 0, moving = 0;

	if (!o || (!o->on && !o->glide && o->fade <= 0.0))
		return;
	now = penumbra_monotonic_ms();
	dt = o->last_ms ? (double)(now - o->last_ms) / 1000.0 : 0.0;
	o->last_ms = now;
	dt = fmin(dt, 0.1);
	k = 1.0 - exp(-5.0 * dt);

	if (o->on && (!orbitenable || m->tagset[m->seltags] != o->tagset)) {
		if (!orbitenable)
			o->on = 0, o->glide = 1;
		else {
			orbit_stop_now(m);
			return;
		}
	}

	/* who takes part: windows that left (other tag, fullscreen) go back at once */
	wl_list_for_each_reverse(c, &clients, link) {
		if (c->mon != m || !c->oin)
			continue;
		if (!orbit_eligible(c, m)) {
			orbit_release(c);
			continue;
		}
	}
	wl_list_for_each_reverse(c, &clients, link)
		if (orbit_eligible(c, m) && na < ORBIT_MAX) {
			if (o->on && !c->oin) {  /* joins: remember where it was, fly from there */
				c->oin = 1;
				c->inertia = 0;
				c->osave = c->tanim ? c->ta_to : c->geom;
				c->tanim = 0;
				c->oscale = 1.0;
				c->ocx = c->geom.x + c->geom.width / 2.0;
				c->ocy = c->geom.y + c->geom.height / 2.0;
			}
			if (c->oin)
				all[na++] = c;
		}
	if (o->on && !na)
		o->on = 0;

	s = fabs(m->zoom_scale) > 1e-9 ? m->zoom_scale : 1.0;
	tcx = ((m->w.x + m->w.width / 2.0) - m->zoom_pan_x - m->tag_off_x) / s - m->pan_off_x;
	tcy = ((m->w.y + m->w.height / 2.0) - m->zoom_pan_y) / s - m->pan_off_y;

	/* camera: 90 deg = straight down (2D), orbitpitch = tilted (3D) */
	e_t = o->view3d ? orbitpitch : 90.0;
	if (o->eanim) {
		double t = (double)(now - o->e_t0) / (ORBIT_SWITCH_SECS * 1000.0);
		if (t >= 1.0) {
			o->e = o->e_target;
			o->eanim = 0;
		} else
			o->e = o->e_from + (o->e_target - o->e_from) * bezier_ease(orbitbezier, t);
	} else
		o->e += (e_t - o->e) * k;
	ce = cos(o->e * ORBIT_PI / 180.0);
	se = sin(o->e * ORBIT_PI / 180.0);

	if (o->on) {
		sun = focustop(m);
		if (!sun || !sun->oin)
			sun = na ? all[0] : NULL;
		for (i = 0; i < na; i++)
			if (all[i] != sun)
				sat[ns++] = all[i];
		n = ns;
		rs = fmax(8.0, 0.5 * sqrt((double)sun->geom.width * sun->geom.height) * 1.12);
		for (i = 0; i < ns; i++) {
			r = fmax(8.0, 0.5 * sqrt((double)sat[i]->geom.width * sat[i]->geom.height) * 1.12);
			maxext = fmax(maxext, r);
		}
		R = rs + orbitgap + maxext;
		if (ns >= 2)
			R = fmax(R, (2.0 * maxext + orbitgap) / (2.0 * sin(ORBIT_PI / n)));
		if (!o->R)  /* the ring grows out of the sun */
			o->R = R * 0.5;
		o->R += (R - o->R) * k;
		o->cx += (tcx - o->cx) * k;
		o->cy += (tcy - o->cy) * k;
		o->w += (orbitspeed - o->w) * k;
		o->a0 = fmod(o->a0 + o->w * dt, 360.0);
		o->glide = 1;
	}

	/* every window eases toward its target centre and size */
	for (i = 0; i < na; i++) {
		c = all[i];
		tos = 1.0;
		if (o->on && c == sun) {
			tx = tcx;
			ty = tcy;
		} else if (o->on) {
			for (j = 0; sat[j] != c; j++)
				;
			ang = (o->a0 + 360.0 * j / n) * ORBIT_PI / 180.0;
			a = R * cos(ang);
			z = R * sin(ang);
			tos = fmax(ORBIT_CAM, 2.2 * R) / (fmax(ORBIT_CAM, 2.2 * R) - z * ce);  /* camera stays outside big rings */
			tx = tcx + a * tos;
			ty = tcy + z * se * tos;
			zr[j] = z;
		} else {  /* leaving: back to the saved geometry */
			tx = c->osave.x + c->geom.width / 2.0;
			ty = c->osave.y + c->geom.height / 2.0;
		}
		os = c->oscale > 1e-6 ? c->oscale : 1.0;
		/* an outside move (canvas shift) of the window is taken over as it is */
		hw = c->geom.width * os / 2.0;
		hh = c->geom.height * os / 2.0;
		if (llround(c->ocx - hw) != c->geom.x)
			c->ocx = c->geom.x + hw;
		if (llround(c->ocy - hh) != c->geom.y)
			c->ocy = c->geom.y + hh;
		c->ocx += (tx - c->ocx) * k;
		c->ocy += (ty - c->ocy) * k;
		c->oscale = os + (tos - os) * k;
		hw = c->geom.width * c->oscale / 2.0;
		hh = c->geom.height * c->oscale / 2.0;
		c->geom.x = (int)llround(c->ocx - hw);
		c->geom.y = (int)llround(c->ocy - hh);
		dx = tx - c->ocx;
		dy = ty - c->ocy;
		if (!o->on && fabs(dx) < 0.5 && fabs(dy) < 0.5 && fabs(c->oscale - 1.0) < 0.003)
			orbit_release(c);
		else {
			zoom_update_scene_client(c);
			moving = 1;
		}
	}

	/* 3D: far windows behind the sun, near ones in front */
	if (o->on && o->e < 89.5) {
		double zk[ORBIT_MAX];
		Client *ord[ORBIT_MAX], *t;
		double tz;
		for (i = 0; i < na; i++) {
			ord[i] = all[i];
			zk[i] = 0.0;
			for (j = 0; j < ns; j++)
				if (sat[j] == all[i])
					zk[i] = zr[j];
		}
		for (i = 1; i < na; i++)  /* insertion sort, far (small z) first */
			for (j = i; j > 0 && zk[j - 1] > zk[j]; j--) {
				tz = zk[j]; zk[j] = zk[j - 1]; zk[j - 1] = tz;
				t = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = t;
			}
		for (i = 0; i < na; i++)
			wlr_scene_node_raise_to_top(&ord[i]->scene->node);
	}

	/* ring dots */
	if (o->on && orbitrings && orbitenable)
		o->fade = fmin(1.0, o->fade + dt / 0.5);
	else
		o->fade = fmax(0.0, o->fade - dt / 0.5);
	orbit_dots_update(m, o);

	if (!o->on) {
		moving = 0;
		for (i = 0; i < na; i++)
			if (all[i]->oin)
				moving = 1;
		if (!moving) {
			o->glide = 0;
			if (istiling(m))
				tile_arrange(m, 1);
		}
	}
	if (o->on || o->glide || o->fade > 0.0 || o->eanim)
		wlr_output_schedule_frame(m->wlr_output);
}

/* Super+Shift+O: start or stop orbiting on the current tag. */
void
toggleorbit(const Arg *arg)
{
	Monitor *m = selmon;
	OrbitMon *o;
	Client *c;
	int any = 0;

	if (!m || !m->canvas || !orbitenable)
		return;
	o = orbit_get(m);
	if (o->on) {
		o->on = 0;
		o->glide = 1;
	} else {
		globe_stop_now(m);
		wl_list_for_each(c, &clients, link)
			if (orbit_eligible(c, m))
				any = 1;
		if (!any)
			return;
		o->on = o->glide = 1;
		o->tagset = m->tagset[m->seltags];
		o->view3d = orbit3d;
		o->e = 90.0;
		if (o->view3d) {
			o->e_from = 90.0;
			o->e_target = orbitpitch;
			o->e_t0 = penumbra_monotonic_ms();
			o->eanim = 1;
		}
		o->R = 0.0;
		o->last_ms = 0;
		if ((c = focustop(m)) && orbit_eligible(c, m)) {
			o->cx = c->geom.x + c->geom.width / 2.0;
			o->cy = c->geom.y + c->geom.height / 2.0;
		}
	}
	wlr_output_schedule_frame(m->wlr_output);
}

/* Super+Shift+S: tilt the ring into 3D and back (only while orbiting). */
void
toggleorbit3d(const Arg *arg)
{
	Monitor *m = selmon;
	OrbitMon *o = m ? m->orbit : NULL;

	if (!o || !o->on)
		return;
	o->view3d = !o->view3d;
	o->e_from = o->e;
	o->e_target = o->view3d ? orbitpitch : 90.0;
	o->e_t0 = penumbra_monotonic_ms();
	o->eanim = 1;
	wlr_output_schedule_frame(m->wlr_output);
}

/* Super+P: show/hide the ring dots (only while orbiting). */
void
toggleorbitrings(const Arg *arg)
{
	if (!selmon || !selmon->orbit || !selmon->orbit->on)
		return;
	orbitrings = !orbitrings;
	wlr_output_schedule_frame(selmon->wlr_output);
}

/* Super+] / Super+[: spin faster or slower (deg/s, negative = reverse). */
void
orbitspeedadj(const Arg *arg)
{
	orbitspeed = fmax(-60.0, fmin(60.0, orbitspeed + (double)arg->f));
}
