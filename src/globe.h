/*
 * Globe mode (Super+G): every window of the tag sits on the inside of a big
 * sphere around you, as if you stood in the middle of a globe of windows.
 * Each window has a longitude/latitude; a camera (yaw, pitch, field of view)
 * projects it with a barrel-warped perspective, screen = f * (x, -y) /
 * (0.35 + 0.65 z), so the edges bunch together. Windows near the limb get
 * smaller (oscale), narrower (gsx, width only), more see-through (galpha)
 * and the ones behind the camera are hidden (or small ghosts, globeghosts).
 *
 * Like orbit.h only scene nodes move: positions are written to c->geom every
 * frame and zoom_update_scene_client() applies oscale/gsx, so apps never get
 * a configure event. The windows reuse orbit's oin/osave/ocx/oscale fields
 * (orbit and globe never run together; orbit_busy() includes the globe, so
 * separation, focus pop and tiling keep their hooks).
 *
 * Left drag on the empty background turns the globe with inertia, the wheel
 * zooms the field of view, Super+arrows turn by one window, focusing a window
 * swings the camera to it. Inspect mode (Super+I or double click) blows the
 * focused window up in the middle and dims the rest; arrows / wheel step to
 * the neighbouring window, Escape / Enter leave it.
 * Settings (config_animation.h, live via settings.h): globeenable,
 * globeradius, globefov, globespin, globegrid, globeghosts,
 * globeinspectmax, globeanimate.
 *
 * Eye look (globeeye, globeeyestrength, globeiris): a soft dark almond-shaped
 * vignette over the output (one small bilinear-scaled buffer, outside layers[]
 * so it never takes input), a depth shadow under every window and a black dim
 * rect above it that darkens the windows near the limb (both created lazily,
 * freed on leaving) and two screen-fixed iris rings in the wireframe buffer.
 *
 * Style eye (globestyle, the default; eyesize, eyegaze, eyeblink): a little
 * almond-shaped eye in the middle of the output holds all windows. It is one
 * small pooled pixman image (lid outline, sclera, iris, pupil, highlight)
 * repainted only when the gaze, the lid opening or the size changed. The
 * focused window sits in the pupil as a small live thumbnail, the others on
 * concentric elliptical rings around it that turn slowly (globespin / drag,
 * alternating direction). The whole arrangement shifts towards the pointer,
 * and every few seconds the lids close and reopen, squashing the windows
 * vertically (gsy). Clicking or Super+Left/Right swaps the pupil window;
 * inspect works as in the globe. The old eye look belongs to style globe.
 */

#define GLOBE_MAX 64
#define GLOBE_LATN 9  /* latitude circles every 20 degrees, -80..80 */
#define GLOBE_LATD 40  /* dots per latitude circle */
#define GLOBE_MERN 12  /* meridians every 30 degrees */
#define GLOBE_MERD 20  /* dots per meridian (-75..75) */
#define GLOBE_DOTS (GLOBE_LATN * GLOBE_LATD + GLOBE_MERN * GLOBE_MERD)
#define GLOBE_PITCH_MAX 35.0
#define GLOBE_UNSET 1e9
#define EYE_RINGS 6
#define EYE_BLINK_SECS 0.22
#define EYE_OPEN_SECS 0.5
#define EYE_BEZ "0.22,1.0,0.36,1.0"
#define GLOBE_EYE (globestyle == 0)

typedef struct GlobeMon {
	int on;  /* in globe mode */
	int glide;  /* windows are still flying back after leaving */
	uint32_t tagset;  /* tags shown when it started */
	uint64_t last_ms, touch_ms;  /* touch_ms: last input, for the idle drift */
	double pt;  /* linear fly in/out progress 0..1 */
	double yaw, pitch, vyaw, vpitch;  /* camera (deg) and its inertia (deg/s) */
	double yt, ptgt;  /* swing targets */
	int swing;
	double idle;  /* idle drift factor 0..1 */
	int insp;  /* inspecting the focused window */
	double ik;  /* inspect blend 0..1 */
	int drag;
	uint64_t drag_ms;
	double fscr;  /* focal length in screen pixels (for the drag) */
	double step;  /* angular step of one window (deg) */
	double fade;  /* wireframe opacity factor 0..1 */
	Client *lastclick;
	uint32_t lastclick_ms;
	Client *ord[GLOBE_MAX];  /* last depth order that was raised */
	int nord;
	struct wlr_scene_tree *tree;
	struct wlr_scene_buffer *wb;  /* the whole wireframe is one buffer (600 scene rects cost ~60 us per move each) */
	struct wlr_buffer *bufs[3];
	int bw, bh;
	struct wlr_scene_buffer *vb;  /* eye vignette (NULL outside the globe) */
	int vw, vh, vstr;  /* its buffer size and the strength it was painted for */
	int rkey;  /* iris ring state last painted into the wireframe (0 = none) */
	uint32_t *roff;  /* the ring pixels (buffer offset << 8 | ring << 7 | coverage 0..127), computed once per geometry */
	int rn, rcap;
	int rgeo[4];  /* buffer size and centre they were computed for */
	/* style eye */
	struct wlr_scene_buffer *eb;  /* the eye image (NULL outside style eye) */
	struct wlr_buffer *ebufs[3];  /* its pooled buffers */
	uint32_t *espr;  /* iris + pupil + highlight, premultiplied, esw x esw */
	int esw;
	float *ecol;  /* per column: half height of the lid, 1 / its slope norm, and the rows where the edge starts / ends */
	int ew, eh;  /* image size in px */
	int ekey[8];  /* what was painted: gaze x / y (px), lid opening (1/128), eye width, height, 0, 0 */
	int ekeyset;
	double gzx, gzy, gfx, gfy;  /* eased gaze offset in px; pointer target the hook last saw */
	int ginit, lstyle;  /* lstyle: globestyle + 1 of the last step (0 = not running) */
	double eyaw, eprev;  /* ring turning: camera yaw summed without the wrap, and the yaw it was last at */
	uint64_t blink0;  /* start of the running blink (0 = none) */
	struct wl_event_source *btimer;
	double og;  /* lid opening from the fly in / out 0..1 */
	Client *eall[GLOBE_MAX];  /* the windows in canvas order and the pupil window the layout was built for */
	int ean;
	Client *epup;
	int egeo[3];  /* eye width, height, eyesize the layout was built for */
	Client *eo[GLOBE_MAX];  /* layout order: [0] = pupil, then ring by ring */
	signed char ering[GLOBE_MAX], eslot[GLOBE_MAX];  /* ring and place on it of eo[i] (ring -1 = pupil) */
	int ecnt[EYE_RINGS];
	double erx[EYE_RINGS], esz[EYE_RINGS], epsz;  /* ring half widths and window sizes (larger side) in px */
	float dlon[GLOBE_DOTS], dlat[GLOBE_DOTS];
	int dx[GLOBE_DOTS], dy[GLOBE_DOTS];  /* painted position (buffer pixels) */
	signed char dq[GLOBE_DOTS];  /* painted alpha level in 1/32: 0 = not painted */
} GlobeMon;

static double focusfx_scale(Client *c);
static void para_window_off(Client *c, Monitor *m, double *ox, double *oy);

static double focusfx_scale(Client *c);
static void para_window_off(Client *c, Monitor *m, double *ox, double *oy);

static GlobeMon *gdrag;  /* the globe being dragged by the pointer */

static GlobeMon *
globe_get(Monitor *m)
{
	if (!m->globe)
		m->globe = ecalloc(1, sizeof(GlobeMon));
	return m->globe;
}

static int
globe_busy(Monitor *m)
{
	return m && m->globe && (m->globe->on || m->globe->glide);
}

/* angle in (-180, 180] */
static double
globe_wrap(double a)
{
	a = fmod(a, 360.0);
	if (a > 180.0)
		a -= 360.0;
	else if (a <= -180.0)
		a += 360.0;
	return a;
}

/* Removes the depth shadow and limb dim of c. */
static void
globe_eye_drop(Client *c)
{
	if (c->gshadow)
		wlr_scene_node_destroy(&c->gshadow->node);
	if (c->gdim)
		wlr_scene_node_destroy(&c->gdim->node);
	c->gshadow = NULL;
	c->gdim = NULL;
}

static void
globe_eye_free(GlobeMon *g)
{
	if (g->vb)
		wlr_scene_node_destroy(&g->vb->node);
	g->vb = NULL;
	g->vw = g->vh = g->vstr = 0;
	free(g->roff);
	g->roff = NULL;
	g->rn = g->rcap = 0;
	g->rgeo[0] = 0;
}

/* Frees the eye image and its buffers. */
static void
globe_eyeimg_free(GlobeMon *g)
{
	int i;

	if (g->eb)
		wlr_scene_node_destroy(&g->eb->node);
	g->eb = NULL;
	for (i = 0; i < 3; i++)
		if (g->ebufs[i]) {
			wlr_buffer_drop(g->ebufs[i]);
			g->ebufs[i] = NULL;
		}
	free(g->ecol);
	g->ecol = NULL;
	free(g->espr);
	g->espr = NULL;
	g->ew = g->eh = g->ekeyset = 0;
}

/* Frees everything of style eye: the image, the layout and the blink timer. */
static void
globe_eyestyle_free(GlobeMon *g)
{
	globe_eyeimg_free(g);
	g->ean = 0;
	g->egeo[0] = 0;
	g->blink0 = 0;
	g->ginit = 0;
	if (g->btimer)
		wl_event_source_remove(g->btimer);
	g->btimer = NULL;
}

static void
globe_mon_free(Monitor *m)
{
	if (m->globe)
		globe_eyestyle_free(m->globe);
}

static double
globe_smooth(double a, double b, double x)
{
	x = fmax(0.0, fmin(1.0, (x - a) / (b - a)));
	return x * x * (3.0 - 2.0 * x);
}

/* Paints the vignette (almond shaped clear middle, dark lids and corners) into a small buffer and shows it scaled up. */
static void
globe_eye_build(Monitor *m, GlobeMon *g, int str)
{
	static const uint32_t bg = WALR_BG;
	BarBuffer *bb;
	uint32_t *pix;
	size_t stride;
	double nx, ny, ex, ey, t, amax = 0.75 * str / 100.0, cr, cg, cb;
	int x, y, vw = MAX(8, m->m.width / 8), vh = MAX(8, m->m.height / 8);

	if (!(bb = bar_newbuf(vw, vh, 0)))
		return;
	cr = ((bg >> 24) & 255) * 0.35 / 255.0;  /* the theme background, darkened */
	cg = ((bg >> 16) & 255) * 0.35 / 255.0;
	cb = ((bg >> 8) & 255) * 0.35 / 255.0;
	pix = (uint32_t *)pixman_image_get_data(bb->image);
	stride = pixman_image_get_stride(bb->image) / 4;
	for (y = 0; y < vh; y++)
		for (x = 0; x < vw; x++) {
			nx = ((x + 0.5) / vw - 0.5) * 2.0;
			ny = ((y + 0.5) / vh - 0.5) * 2.0;
			ex = nx / 0.70;
			ey = ny / (0.55 * (1.0 - 0.45 * nx * nx));  /* the lids close towards the corners */
			t = globe_smooth(0.9, 2.1, sqrt(ex * ex + ey * ey)) * amax;
			pix[y * stride + x] = (uint32_t)(t * 255.0 + 0.5) << 24 | (uint32_t)(t * cr * 255.0 + 0.5) << 16
				| (uint32_t)(t * cg * 255.0 + 0.5) << 8 | (uint32_t)(t * cb * 255.0 + 0.5);
		}
	if (!g->vb) {
		g->vb = wlr_scene_buffer_create(&scene->tree, NULL);
		wlr_scene_node_place_above(&g->vb->node, &layers[LyrFloat]->node);
	}
	wlr_scene_buffer_set_buffer(g->vb, &bb->base);
	wlr_buffer_drop(&bb->base);
	wlr_scene_buffer_set_dest_size(g->vb, m->m.width, m->m.height);
	wlr_scene_buffer_set_filter_mode(g->vb, WLR_SCALE_FILTER_BILINEAR);
	wlr_scene_node_set_position(&g->vb->node, m->m.x, m->m.y);
	g->vw = m->m.width;
	g->vh = m->m.height;
	g->vstr = str;
}

/* Vignette: built when needed, fades with the fly in/out (p), weaker while inspecting (ii), freed when the globe is over. */
static void
globe_eye_update(Monitor *m, GlobeMon *g, double p, double ii)
{
	int str = globeeye && !GLOBE_EYE ? MAX(0, MIN(100, globeeyestrength)) : 0;

	if (!str || (!g->on && g->pt <= 0.0)) {
		if (g->vb)
			globe_eye_free(g);
		return;
	}
	if (!g->vb || g->vw != m->m.width || g->vh != m->m.height || g->vstr != str)
		globe_eye_build(m, g, str);
	if (g->vb)
		wlr_scene_buffer_set_opacity(g->vb, (float)(fmax(0.0, fmin(1.0, p)) * (1.0 - 0.65 * ii)));
}

/* Shadow (sigma, alpha sa/64, offset) and limb dim (alpha da/64) of c, which is gw x gh px. 0 = none. */
static void
globe_eye_client(Client *c, int gw, int gh, int sig, int sa, int da, int ox, int oy)
{
	static const float black[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float col[4] = { 0.0f, 0.0f, 0.0f, sa / 64.0f };

	if (sa > 0) {
		if (!c->gshadow) {
			c->gshadow = wlr_scene_shadow_create(c->scene, gw + 2 * sig, gh + 2 * sig, 0, (float)sig, col);
			wlr_scene_node_lower_to_bottom(&c->gshadow->node);
		}
		wlr_scene_node_set_enabled(&c->gshadow->node, 1);
		wlr_scene_shadow_set_size(c->gshadow, gw + 2 * sig, gh + 2 * sig);
		wlr_scene_shadow_set_blur_sigma(c->gshadow, (float)sig);
		wlr_scene_shadow_set_color(c->gshadow, col);
		wlr_scene_node_set_position(&c->gshadow->node, ox - sig, oy - sig);
	} else if (c->gshadow)
		wlr_scene_node_set_enabled(&c->gshadow->node, 0);
	if (da > 0) {
		col[3] = da / 64.0f;
		if (!c->gdim) {
			c->gdim = wlr_scene_rect_create(c->scene, gw, gh, black);
			wlr_scene_node_raise_to_top(&c->gdim->node);
		}
		wlr_scene_node_set_enabled(&c->gdim->node, 1);
		wlr_scene_rect_set_size(c->gdim, gw, gh);
		wlr_scene_rect_set_color(c->gdim, col);
	} else if (c->gdim)
		wlr_scene_node_set_enabled(&c->gdim->node, 0);
}

/* Puts c back where it was before the globe, at once. */
static void
globe_release(Client *c)
{
	c->oin = 0;
	c->oscale = 1.0;
	c->gsx = 1.0;
	c->gsy = 1.0;
	c->galpha = 1.0;
	c->gkey[0] = 0.0;
	globe_eye_drop(c);
	wlr_scene_node_set_enabled(&c->scene->node, VISIBLEON(c, c->mon)
		&& c != waiting_geo_client && !c->opening);
	client_apply_alpha(c);
	if (!c->isfullscreen)
		resize(c, c->osave, 0);
	else
		zoom_update_scene_client(c);
}

/* Leaves globe mode without any animation (tag switch, orbit, tiling). */
static void
globe_stop_now(Monitor *m)
{
	Client *c;
	GlobeMon *g = m ? m->globe : NULL;

	if (!g || (!g->on && !g->glide))
		return;
	g->on = g->glide = g->insp = 0;
	g->ik = g->fade = 0.0;
	g->drag = 0;
	g->lstyle = 0;
	if (gdrag == g)
		gdrag = NULL;
	if (g->tree)
		wlr_scene_node_set_enabled(&g->tree->node, 0);
	globe_eye_free(g);
	globe_eyestyle_free(g);
	wl_list_for_each(c, &clients, link)
		if (c->oin && c->mon == m)
			globe_release(c);
	if (istiling(m))
		tile_arrange(m, 1);
}

/* Camera projection of (lon, lat): screen offset in canvas px and depth z (1 = straight ahead). */
static void
globe_project(GlobeMon *g, double lon, double lat, double f, double *sx, double *sy, double *z)
{
	double la = lat * ORBIT_PI / 180.0, lo = (lon - g->yaw) * ORBIT_PI / 180.0;
	double cl = cos(la), dx = cl * sin(lo), dy = sin(la), dz = cl * cos(lo);
	double cp = cos(g->pitch * ORBIT_PI / 180.0), sp = sin(g->pitch * ORBIT_PI / 180.0);
	double y2 = dy * cp - dz * sp, z2 = dy * sp + dz * cp, den;

	*z = z2;
	if (z2 > 0.05) {
		den = 0.35 + 0.65 * z2;
		*sx = f * dx / den;
		*sy = -0.7 * f * y2 / den;  /* a little flatter than wide: rings stay close */
	} else {  /* behind: squeezed towards the middle (ghosts) */
		*sx = 0.45 * f * dx;
		*sy = -0.3 * f * y2;
	}
}

/* Initial layout: belt (<= 8 windows) or rings at 0, +-24, +-44 degrees. */
static void
globe_layout(GlobeMon *g, Client **cs, int n, Client *foc)
{
	static const double lats[5] = { 0.0, 24.0, -24.0, 44.0, -44.0 };
	double sl[GLOBE_MAX][2], key[GLOBE_MAX], wang = 0.0, st, off, kv, lon;
	int cnt[5] = { 0 }, nr = n <= 8 ? 1 : 5, r, j, i, ns = 0, idx[GLOBE_MAX], t;
	Client *c, *rest[GLOBE_MAX];
	int nrest = 0;

	for (i = 0; i < n; i++)
		wang = fmax(wang, 2.0 * atan(cs[i]->geom.width / 2.0 / (double)globeradius) * 180.0 / ORBIT_PI);
	g->step = fmin(80.0, fmax(18.0, wang + 8.0));
	for (r = 0; r < nr; r++)
		cnt[r] = n / nr + (r < n % nr);
	for (r = 0; r < nr; r++) {
		if (!cnt[r])
			continue;
		st = fmin(360.0 / cnt[r], g->step);
		off = r ? st / 2.0 : 0.0;
		for (j = 0; j < cnt[r]; j++) {  /* 0, +1, -1, +2, -2 ... so slot 0 is straight ahead */
			lon = off + ((j + 1) / 2) * (j & 1 ? 1 : -1) * st;
			sl[ns][0] = globe_wrap(lon);
			sl[ns][1] = lats[r];
			ns++;
		}
	}
	/* the focused window takes slot 0; the others go left to right by canvas position */
	for (i = 0; i < n && cs[i] != foc; i++)
		;
	if (i == n)  /* the focus is not one of them */
		foc = cs[0];
	foc->glon = sl[0][0];
	foc->glat = sl[0][1];
	for (i = 0; i < n; i++)
		if (cs[i] != foc)
			rest[nrest++] = cs[i];
	for (i = 1; i < nrest; i++)  /* insertion sort by x, then y */
		for (j = i; j > 0; j--) {
			Client *a = rest[j - 1], *b = rest[j];
			if (a->osave.x < b->osave.x || (a->osave.x == b->osave.x && a->osave.y <= b->osave.y))
				break;
			rest[j - 1] = b;
			rest[j] = a;
		}
	for (i = 1; i < ns; i++) {
		idx[i - 1] = i;
		key[i - 1] = sl[i][0] * 100.0 - sl[i][1];
	}
	for (i = 1; i < ns - 1; i++)
		for (j = i; j > 0 && key[j - 1] > key[j]; j--) {
			kv = key[j]; key[j] = key[j - 1]; key[j - 1] = kv;
			t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t;
		}
	for (i = 0; i < nrest; i++) {
		c = rest[i];
		c->glon = sl[idx[i]][0];
		c->glat = sl[idx[i]][1];
	}
}

/* A window that appears while the globe runs takes the emptiest spot near the view. */
static void
globe_place_one(GlobeMon *g, Client *c, Monitor *m)
{
	static const double lats[3] = { 0.0, 24.0, -24.0 };
	double best = -1e9, lon, d, md, dl, dt, la;
	int li, k;
	Client *o;

	for (li = 0; li < 3; li++)
		for (k = -36; k < 36; k++) {
			lon = k * 5.0;
			md = 1e9;
			la = lats[li] * ORBIT_PI / 180.0;
			wl_list_for_each(o, &clients, link) {
				if (o == c || !o->oin || o->mon != m || o->glon >= GLOBE_UNSET / 2)
					continue;
				dl = globe_wrap(o->glon - lon) * cos(la);
				dt = o->glat - lats[li];
				md = fmin(md, sqrt(dl * dl + dt * dt));
			}
			d = fmin(md, g->step) - 0.05 * fabs(globe_wrap(lon - g->yaw));  /* room enough, then nearest to the view */
			if (d > best) {
				best = d;
				c->glon = lon;
				c->glat = lats[li];
			}
		}
}

static void
globe_dots_create(GlobeMon *g)
{
	int i, j, n = 0;

	g->tree = wlr_scene_tree_create(layers[LyrTile]);
	wlr_scene_node_lower_to_bottom(&g->tree->node);  /* above the wallpaper, below windows */
	for (i = 0; i < GLOBE_LATN; i++)
		for (j = 0; j < GLOBE_LATD; j++, n++) {
			g->dlat[n] = -80.0f + 20.0f * i;
			g->dlon[n] = -180.0f + 360.0f * j / GLOBE_LATD;
		}
	for (i = 0; i < GLOBE_MERN; i++)
		for (j = 0; j < GLOBE_MERD; j++, n++) {
			g->dlon[n] = -180.0f + 30.0f * i;
			g->dlat[n] = -75.0f + 150.0f * j / (GLOBE_MERD - 1);
		}
	g->wb = wlr_scene_buffer_create(g->tree, NULL);
	wlr_scene_node_set_enabled(&g->tree->node, 0);
}

/* Adds the pixels of an antialiased ring (centre cx, cy, radius r, thickness w; id 0 or 1) to the list. */
static void
globe_ring(GlobeMon *g, int bw, int bh, double cx, double cy, double r, double w, int id)
{
	double dy, dxo, dxi, cov;
	int x, y, x0, x1, s, cv;

	for (y = MAX(0, (int)(cy - r - w - 1)); y <= MIN(bh - 1, (int)(cy + r + w + 1)); y++) {
		dy = y + 0.5 - cy;
		dxo = sqrt(fmax(0.0, (r + w) * (r + w) - dy * dy));
		dxi = sqrt(fmax(0.0, (r - w) * (r - w) - dy * dy));
		for (s = 0; s < 2; s++) {  /* right and left span */
			x0 = (int)(s ? cx - dxo - 1 : cx + dxi - 1);
			x1 = (int)(s ? cx - dxi + 1 : cx + dxo + 1);
			if (dxi == 0.0)  /* (top and bottom of the ring: one span) */
				x0 = (int)(cx - dxo - 1), x1 = (int)(cx + dxo + 1);
			for (x = MAX(0, x0); x <= MIN(bw - 1, x1); x++) {
				cov = fmax(0.0, fmin(1.0, w / 2.0 + 0.5 - fabs(hypot(x + 0.5 - cx, dy) - r)));
				if ((cv = (int)(cov * 127.0 + 0.5)) <= 0)
					continue;
				if (g->rn == g->rcap) {
					g->rcap = g->rcap ? g->rcap * 2 : 4096;
					if (!(g->roff = realloc(g->roff, g->rcap * sizeof(*g->roff))))
						die("out of memory");
				}
				g->roff[g->rn++] = (uint32_t)((size_t)y * bw + x) << 8 | (uint32_t)id << 7 | (uint32_t)cv;
			}
			if (dxi == 0.0)
				break;
		}
	}
}

static void
globe_dots_update(Monitor *m, GlobeMon *g, double f, double tcx, double tcy)
{
	static const float col[4] = WAL_ACCENT;
	double zs = m->zoom_scale, sx, sy, z, al;
	int i, j, k, q, px, py, bw = m->m.width, bh = m->m.height, force = 0, any = 0, x0 = bw, y0 = bh, x1 = 0, y1 = 0;
	pixman_region32_t dmg;
	BarBuffer *bb = NULL;
	uint32_t *pix;
	size_t stride;

	if (!g->tree)
		globe_dots_create(g);
	wlr_scene_node_set_enabled(&g->tree->node, g->fade > 0.0);
	if (g->fade <= 0.0 || bw < 1 || bh < 1)
		return;
	if (g->bw != bw || g->bh != bh) {  /* (first time, or the output changed size) */
		for (i = 0; i < 3; i++)
			if (g->bufs[i]) {
				wlr_buffer_drop(g->bufs[i]);
				g->bufs[i] = NULL;
			}
		g->bw = bw;
		g->bh = bh;
		force = 1;
	}
	i = globeeye && globeiris && globeeyestrength > 0 ? 1 + MIN(100, globeeyestrength) * 64 + (int)(g->fade * 32.0 + 0.5) : 0;
	if (i != g->rkey) {  /* the rings changed (strength, switch, fade) */
		g->rkey = i;
		force = 1;
	}
	for (i = 0; i < GLOBE_DOTS; i++) {
		globe_project(g, g->dlon[i], g->dlat[i], f, &sx, &sy, &z);
		al = z <= 0.05 ? 0.0 : fmin(1.0, 1.5 * orbitringalpha * g->fade * (0.25 + 0.75 * z));
		q = (int)(al * 32.0 + 0.5);  /* quantised: a dot only changes now and then */
		px = (int)llround((tcx + sx + m->pan_off_x) * zs + m->zoom_pan_x + m->tag_off_x - 1.5) - m->m.x;
		py = (int)llround((tcy + sy + m->pan_off_y) * zs + m->zoom_pan_y - 1.0) - m->m.y;
		if (q == g->dq[i] && (!q || (px == g->dx[i] && py == g->dy[i])))
			continue;
		if (g->dq[i] > 0) {  /* (damage: one box round everything that changed) */
			x0 = MIN(x0, g->dx[i]); y0 = MIN(y0, g->dy[i]);
			x1 = MAX(x1, g->dx[i] + 3); y1 = MAX(y1, g->dy[i] + 3);
		}
		if (q > 0) {
			x0 = MIN(x0, px); y0 = MIN(y0, py);
			x1 = MAX(x1, px + 3); y1 = MAX(y1, py + 3);
		}
		g->dq[i] = (signed char)q;
		g->dx[i] = px;
		g->dy[i] = py;
		any = 1;
	}
	if (any || force) {
		for (i = 0; i < 3 && !bb; i++) {
			if (!g->bufs[i]) {
				if (!(bb = bar_newbuf(bw, bh, 1)))
					break;
				g->bufs[i] = &bb->base;
			} else if (g->bufs[i]->n_locks == 0)
				bb = wl_container_of(g->bufs[i], bb, base);
		}
		if (!bb)  /* every buffer is still in use by the renderer: a throwaway one */
			bb = bar_newbuf(bw, bh, 0);
		if (bb) {
			pix = (uint32_t *)pixman_image_get_data(bb->image);
			stride = pixman_image_get_stride(bb->image) / 4;
			memset(pix, 0, stride * bh * 4);
			if (g->rkey) {  /* iris rings, screen fixed */
				double ra = g->fade * globeeyestrength / 100.0, rr = fmin(bw, bh);
				double rx = m->w.x + m->w.width / 2.0 - m->m.x, ry = m->w.y + m->w.height / 2.0 - m->m.y;
				uint32_t lv[2][4];
				double ral;

				if (g->rgeo[0] != bw || g->rgeo[1] != bh || g->rgeo[2] != (int)(rx * 2) || g->rgeo[3] != (int)(ry * 2)) {
					g->rn = 0;
					globe_ring(g, bw, bh, rx, ry, 0.31 * rr, 1.0, 0);
					globe_ring(g, bw, bh, rx, ry, 0.22 * rr, 2.0, 1);
					g->rgeo[0] = bw; g->rgeo[1] = bh; g->rgeo[2] = (int)(rx * 2); g->rgeo[3] = (int)(ry * 2);
				}
				for (k = 0; k < 2; k++) {  /* (a, r, g, b factors of the two rings, per unit coverage) */
					ral = (k ? 0.35 : 0.18) * ra / 127.0;
					lv[k][0] = (uint32_t)(ral * 255.0 * 65536.0 + 0.5);
					for (j = 0; j < 3; j++)
						lv[k][j + 1] = (uint32_t)(ral * (0.5 * col[j] + 0.5) * 255.0 * 65536.0 + 0.5);
				}
				for (i = 0; i < g->rn; i++) {
					uint32_t e = g->roff[i], cv = e & 127, *lq = lv[(e >> 7) & 1];

					pix[e >> 8] =  /* (a 32 bit row is exactly bw pixels) */
						 (lq[0] * cv + 32768) >> 16 << 24
						| (lq[1] * cv + 32768) >> 16 << 16 | (lq[2] * cv + 32768) >> 16 << 8
						| (lq[3] * cv + 32768) >> 16;
				}
			}
			for (i = 0; i < GLOBE_DOTS; i++) {
				uint32_t v;
				float c[3];

				if (g->dq[i] <= 0 || g->dx[i] < 0 || g->dy[i] < 0 || g->dx[i] + 3 > bw || g->dy[i] + 3 > bh)
					continue;
				al = g->dq[i] / 32.0;
				for (j = 0; j < 3; j++)
					c[j] = (float)((0.5 * col[j] + 0.5) * al);  /* accent, lightened, premultiplied */
				v = (uint32_t)(al * 255.0 + 0.5) << 24 | (uint32_t)(c[0] * 255.0f + 0.5f) << 16
					| (uint32_t)(c[1] * 255.0f + 0.5f) << 8 | (uint32_t)(c[2] * 255.0f + 0.5f);
				for (k = 0; k < 3; k++)
					pix[(size_t)(g->dy[i] + k) * stride + g->dx[i]] =
						pix[(size_t)(g->dy[i] + k) * stride + g->dx[i] + 1] =
						pix[(size_t)(g->dy[i] + k) * stride + g->dx[i] + 2] = v;
			}
			wlr_scene_node_set_position(&g->wb->node, m->m.x, m->m.y);
			pixman_region32_init_rect(&dmg, MAX(0, x0), MAX(0, y0), MAX(0, MIN(bw, x1) - MAX(0, x0)),
				MAX(0, MIN(bh, y1) - MAX(0, y0)));
			if (force)
				wlr_scene_buffer_set_buffer(g->wb, &bb->base);
			else
				wlr_scene_buffer_set_buffer_with_damage(g->wb, &bb->base, &dmg);
			if (!bb->pooled)
				wlr_buffer_drop(&bb->base);
			pixman_region32_fini(&dmg);
		}
	}
}

/* Eye width / height in px (of the output's work area). */
static void
globe_eye_dims(Monitor *m, double *ew, double *eh)
{
	double w = eyesize / 100.0 * fmin(m->w.width, m->w.height) * 1.9;

	*ew = fmax(40.0, fmin(w, 0.96 * m->w.width));
	*eh = 0.55 * *ew;
}

/* Where the eye looks: pointer offset from the eye centre, at most 7% of the eye width. */
static void
globe_eye_gaze(Monitor *m, double ew, double *tx, double *ty)
{
	double r = 0.5 * fmin(m->w.width, m->w.height), vx, vy, l;

	*tx = *ty = 0.0;
	if (!eyegaze || !cursor)
		return;
	vx = (cursor->x - (m->w.x + m->w.width / 2.0)) / r;
	vy = (cursor->y - (m->w.y + m->w.height / 2.0)) / r;
	l = hypot(vx, vy);
	if (l > 1.0) {
		vx /= l;
		vy /= l;
	}
	*tx = 0.07 * ew * vx;
	*ty = 0.035 * ew * vy;
}

/* Pointer moved: wake the frame loop if the gaze target changed by a quarter pixel. */
static void
globe_pointer(void)
{
	GlobeMon *g = selmon ? selmon->globe : NULL;
	double tx, ty, ew, eh;

	if (!g || !g->on || !GLOBE_EYE || !eyegaze)
		return;
	globe_eye_dims(selmon, &ew, &eh);
	globe_eye_gaze(selmon, ew, &tx, &ty);
	if (fabs(tx - g->gfx) < 0.25 && fabs(ty - g->gfy) < 0.25)
		return;
	g->gfx = tx;
	g->gfy = ty;
	wlr_output_schedule_frame(selmon->wlr_output);
}

/* Blink timer: close the lids now and again in 4..8 s. */
static int
globe_eye_blink_cb(void *data)
{
	Monitor *m = data;
	GlobeMon *g = m->globe;

	if (!g || !g->on || !GLOBE_EYE || !eyeblink)
		return 0;
	g->blink0 = penumbra_monotonic_ms();
	wlr_output_schedule_frame(m->wlr_output);
	wl_event_source_timer_update(g->btimer, 4000 + rand() % 4001);
	return 0;
}

/* Half height of the almond (lid opening v, 1 = open) at x px from the centre. */
static double
globe_eye_hh(double x, double ew, double eh, double v)
{
	double u = 2.0 * x / ew;

	return 0.5 * eh * v * (1.0 - u * u);
}

/* 1 = neighbours on the ellipse (rx, ry) with n windows (half sizes hx, hy) never overlap, at any turn. */
static int
globe_eye_spaced(double rx, double ry, int n, double hx, double hy, double gap)
{
	double a0, a1;
	int s, j;

	for (s = 0; n > 1 && s < 16; s++)
		for (j = 0; j < n; j++) {
			a0 = 2.0 * ORBIT_PI * (j + s / 16.0) / n;
			a1 = 2.0 * ORBIT_PI * (j + 1 + s / 16.0) / n;
			if (fabs(rx * (cos(a0) - cos(a1))) < 2.0 * hx + gap && fabs(ry * (sin(a0) - sin(a1))) < 2.0 * hy + gap)
				return 0;
		}
	return 1;
}

/* Builds the eye layout: the pupil window, then rings of 6, 11, 16 ... windows. Ring sizes shrink until
 * every window stays inside the almond (also when it looks aside) and no two overlap. */
static void
globe_eye_layout(GlobeMon *g, Client **all, int na, Client *foc, double ew, double eh)
{
	double fx[EYE_RINGS], fy[EYE_RINGS], hx, hy, q, ry = 0.0, rx = 0.0, sz, pry, phx, phy, bx, by, a, x, y, w, h, mx;
	double gap = 0.02 * eh, sh = 0.035 * ew;
	int i, j, k, n, nr = 0, left, base = 1, ok, t, tries, ok2;

	for (i = 0; i < na && all[i] != foc; i++)
		;
	if (i == na)
		foc = all[0];
	g->eo[0] = foc;
	g->ering[0] = -1;
	g->eslot[0] = 0;
	for (i = 0, j = 1; i < na; i++)
		if (all[i] != foc)
			g->eo[j++] = all[i];
	memcpy(g->eall, all, na * sizeof(*all));
	g->ean = na;
	g->epup = foc;
	g->egeo[0] = (int)ew;
	g->egeo[1] = (int)eh;
	g->egeo[2] = eyesize;
	for (k = 0, left = na - 1; k < EYE_RINGS; k++) {
		g->ecnt[k] = 0;
		fx[k] = fy[k] = 0.0;
		g->erx[k] = g->esz[k] = 0.0;
		if (left <= 0)
			continue;
		n = MIN(left, 6 + 5 * k);
		g->ecnt[k] = n;
		for (j = 0; j < n; j++) {
			Client *c = g->eo[base + j];

			g->ering[base + j] = k;
			g->eslot[base + j] = j;
			w = c->geom.width;
			h = c->geom.height;
			mx = fmax(1.0, fmax(w, h));
			fx[k] = fmax(fx[k], w / mx);
			fy[k] = fmax(fy[k], h / mx);
		}
		left -= n;
		base += n;
		nr = k + 1;
	}
	g->epsz = 0.30 * eh;
	w = foc->geom.width;
	h = foc->geom.height;
	mx = fmax(1.0, fmax(w, h));
	phx = 0.5 * g->epsz * w / mx;
	phy = 0.5 * g->epsz * h / mx;
	for (q = 1.0;; q *= 0.93) {
		ok = 1;
		pry = 0.0;
		bx = phx;
		by = phy;
		for (k = 0; k < nr && ok; k++) {
			sz = 0.20 * eh * q * (1.0 - 0.07 * k);
			hx = 0.5 * sz * fx[k];
			hy = 0.5 * sz * fy[k];
			ry = k ? pry + fmax(by + hy, (bx + hx) * 0.55) + gap : 0.1 * eh;
			for (tries = 0; tries < 80; tries++) {  /* grow the ring until it clears the inside and its own neighbours */
				rx = ry / 0.55;
				ok2 = 1;
				if (!k)
					for (t = 0; t < 96 && ok2; t++) {
						a = 2.0 * ORBIT_PI * t / 96.0;
						if (fabs(rx * cos(a)) < bx + hx + gap && fabs(ry * sin(a)) < by + hy + gap)
							ok2 = 0;
					}
				if (ok2 && globe_eye_spaced(rx, ry, g->ecnt[k], hx, hy, gap))
					break;
				ry *= 1.04;
			}
			for (t = 0; t < 96; t++) {  /* inside the almond all the way round */
				a = 2.0 * ORBIT_PI * t / 96.0;
				x = fabs(rx * cos(a)) + hx + sh;
				y = fabs(ry * sin(a)) + hy;
				if (x >= 0.5 * ew || y > globe_eye_hh(x, ew, eh, 1.0)) {
					ok = 0;
					break;
				}
			}
			g->erx[k] = rx;
			g->esz[k] = sz;
			pry = ry;
			bx = hx;
			by = hy;
		}
		if (ok || q < 0.3)
			break;
	}
}

/* Paints the iris, pupil and highlight (premultiplied, centred) into the sprite that is blitted at the gaze. */
static void
globe_eye_sprite(GlobeMon *g, double eh)
{
	static const float acc[4] = WAL_ACCENT;
	double ri = 0.34 * eh, rp = 0.28 * ri, ix, iy, r, t, k, ia, pa, ca, sr, sg, sb, sa;
	double hx = -0.4 * rp, hy = -0.4 * rp, hr = fmax(2.0, 0.22 * rp);
	int x, y, sw = 2 * ((int)ri + 2);

	free(g->espr);
	if (!(g->espr = calloc((size_t)sw * sw, sizeof(uint32_t))))
		die("out of memory");
	g->esw = sw;
	for (y = 0; y < sw; y++)
		for (x = 0; x < sw; x++) {
			ix = x + 0.5 - sw / 2.0;
			iy = y + 0.5 - sw / 2.0;
			r = hypot(ix, iy);
			if (r > ri + 1.0)
				continue;
			ia = fmax(0.0, fmin(1.0, ri - r + 0.5)) * 0.92;
			t = r / ri;
			k = 0.7 + 0.3 * (1.0 - t) * (1.0 - t);  /* brighter towards the pupil */
			k *= 1.0 - 0.55 * globe_smooth(0.84, 0.97, t);  /* darker outer ring */
			sr = (0.8 * acc[0] + 0.2 * (1.0 - t)) * k * ia;
			sg = (0.8 * acc[1] + 0.2 * (1.0 - t)) * k * ia;
			sb = (0.8 * acc[2] + 0.2 * (1.0 - t)) * k * ia;
			sa = ia;
			if (r < rp + 1.0) {  /* pupil */
				pa = fmax(0.0, fmin(1.0, rp - r + 0.5)) * 0.97;
				sr = sr * (1.0 - pa) + 0.02 * pa;
				sg = sg * (1.0 - pa) + 0.02 * pa;
				sb = sb * (1.0 - pa) + 0.04 * pa;
				sa = sa * (1.0 - pa) + pa;
				r = hypot(ix - hx, iy - hy);  /* specular highlight, up left on the pupil */
				if (r < hr + 1.0) {
					ca = fmax(0.0, fmin(1.0, hr - r + 0.5)) * 0.9;
					sr = sr * (1.0 - ca) + ca;
					sg = sg * (1.0 - ca) + ca;
					sb = sb * (1.0 - ca) + ca;
					sa = sa * (1.0 - ca) + ca;
				}
			}
			g->espr[y * sw + x] = (uint32_t)(sa * 255.0 + 0.5) << 24 | (uint32_t)(sr * 255.0 + 0.5) << 16
				| (uint32_t)(sg * 255.0 + 0.5) << 8 | (uint32_t)(sb * 255.0 + 0.5);
		}
}

/* Paints the eye (lid opening v, iris looking by gx, gy px) into the next free pooled buffer and shows it.
 * Only the lid edge is computed per pixel; the inside is the sclera colour or the iris sprite. */
static void
globe_eye_paint(GlobeMon *g, double ew, double eh, double v, int gx, int gy)
{
	static const float acc[4] = WAL_ACCENT;
	static const uint32_t fg = WALR_FG;
	double hh, sl, dy, ady, d, cov, ol, sa, sr, sg, sb, spa;
	double fr = ((fg >> 24) & 255) / 255.0, fgn = ((fg >> 16) & 255) / 255.0, fb = ((fg >> 8) & 255) / 255.0;
	int x, y, i, iw = g->ew, ih = g->eh, sw = g->esw, sx0 = iw / 2 + gx - sw / 2, sy0 = ih / 2 + gy - sw / 2, ia;
	uint32_t scl = (uint32_t)(0.10 * 255.0 + 0.5) << 24 | (uint32_t)(0.10 * fr * 255.0 + 0.5) << 16
		| (uint32_t)(0.10 * fgn * 255.0 + 0.5) << 8 | (uint32_t)(0.10 * fb * 255.0 + 0.5), sp, *pix, *row;
	BarBuffer *bb = NULL;
	size_t stride;

	for (i = 0; i < 3 && !bb; i++) {
		if (!g->ebufs[i]) {
			if (!(bb = bar_newbuf(iw, ih, 1)))
				return;
			g->ebufs[i] = &bb->base;
		} else if (g->ebufs[i]->n_locks == 0)
			bb = wl_container_of(g->ebufs[i], bb, base);
	}
	if (!bb && !(bb = bar_newbuf(iw, ih, 0)))
		return;
	for (x = 0; x < iw; x++) {  /* lid: half height and the 1 / norm of its slope per column */
		double px = x + 0.5 - iw / 2.0;

		hh = globe_eye_hh(px, ew, eh, v);
		sl = -2.0 * eh * v * (2.0 * px / ew) / ew;
		g->ecol[4 * x] = (float)hh;
		g->ecol[4 * x + 1] = (float)(1.0 / sqrt(1.0 + sl * sl));
		g->ecol[4 * x + 2] = (float)(hh - 1.6 * sqrt(1.0 + sl * sl));  /* below: well inside */
		g->ecol[4 * x + 3] = (float)(hh + 1.6 * sqrt(1.0 + sl * sl));  /* above: outside */
	}
	pix = (uint32_t *)pixman_image_get_data(bb->image);
	stride = pixman_image_get_stride(bb->image) / 4;
	for (y = 0; y < ih; y++) {
		dy = y + 0.5 - ih / 2.0;
		ady = fabs(dy);
		row = pix + y * stride;
		for (x = 0; x < iw; x++) {
			if (ady > g->ecol[4 * x + 3]) {
				row[x] = 0;
				continue;
			}
			sp = 0;
			if (x >= sx0 && x < sx0 + sw && y >= sy0 && y < sy0 + sw)
				sp = g->espr[(y - sy0) * sw + x - sx0];
			if (ady < g->ecol[4 * x + 2]) {  /* well inside the lid: sclera under the iris, in integers */
				ia = 255 - (int)(sp >> 24);
				row[x] = !sp ? scl : ia == 0 ? sp
					: ((sp >> 24) + ((scl >> 24) * ia + 127) / 255) << 24
					| (((sp >> 16 & 255) + ((scl >> 16 & 255) * ia + 127) / 255)) << 16
					| (((sp >> 8 & 255) + ((scl >> 8 & 255) * ia + 127) / 255)) << 8
					| ((sp & 255) + ((scl & 255) * ia + 127) / 255);
				continue;
			}
			d = (ady - g->ecol[4 * x]) * g->ecol[4 * x + 1];
			cov = fmax(0.0, fmin(1.0, 0.5 - d));  /* the lid edge: antialiased, with the outline on top */
			sa = 0.10 * cov;
			sr = fr * sa;
			sg = fgn * sa;
			sb = fb * sa;
			spa = (sp >> 24) / 255.0 * cov;
			sr = sr * (1.0 - spa) + (sp >> 16 & 255) / 255.0 * cov;
			sg = sg * (1.0 - spa) + (sp >> 8 & 255) / 255.0 * cov;
			sb = sb * (1.0 - spa) + (sp & 255) / 255.0 * cov;
			sa = sa * (1.0 - spa) + spa;
			ol = fmax(0.0, fmin(1.0, 1.5 - fabs(d)));  /* eyelid outline, 2 px of the accent */
			sr = sr * (1.0 - ol) + acc[0] * ol;
			sg = sg * (1.0 - ol) + acc[1] * ol;
			sb = sb * (1.0 - ol) + acc[2] * ol;
			sa = sa * (1.0 - ol) + ol;
			row[x] = (uint32_t)(sa * 255.0 + 0.5) << 24 | (uint32_t)(sr * 255.0 + 0.5) << 16
				| (uint32_t)(sg * 255.0 + 0.5) << 8 | (uint32_t)(sb * 255.0 + 0.5);
		}
	}
	wlr_scene_buffer_set_buffer(g->eb, &bb->base);
	if (!bb->pooled)
		wlr_buffer_drop(&bb->base);
}

/* The eye image: (re)built when the size changed, repainted when gaze / lid opening / size changed, placed and faded. */
static void
globe_eye_show(Monitor *m, GlobeMon *g, double ew, double eh, double v, double opacity)
{
	int key[5], iw = ((int)ew + 11) & ~1, ih = ((int)eh + 11) & ~1;  /* (even: the centre is a pixel edge) */

	if (g->eb && (g->ew != iw || g->eh != ih))  /* a different size: start over */
		globe_eyeimg_free(g);
	if (!g->eb) {
		if (!(g->ecol = calloc(4 * (size_t)iw, sizeof(float))))
			die("out of memory");
		g->ew = iw;
		g->eh = ih;
		globe_eye_sprite(g, eh);
		g->eb = wlr_scene_buffer_create(layers[LyrTile], NULL);
		wlr_scene_node_lower_to_bottom(&g->eb->node);
		g->ekeyset = 0;
	}
	key[0] = (int)lround(g->gzx);
	key[1] = (int)lround(g->gzy);
	key[2] = (int)lround(v * 128.0);
	key[3] = iw;
	key[4] = ih;
	if (!g->ekeyset || memcmp(key, g->ekey, sizeof(key))) {
		globe_eye_paint(g, ew, eh, key[2] / 128.0, key[0], key[1]);
		memcpy(g->ekey, key, sizeof(key));
		g->ekeyset = 1;
	}
	wlr_scene_node_set_position(&g->eb->node, (int)lround(m->w.x + m->w.width / 2.0 - iw / 2.0),
		(int)lround(m->w.y + m->w.height / 2.0 - ih / 2.0));
	wlr_scene_buffer_set_opacity(g->eb, (float)fmax(0.0, fmin(1.0, opacity)));
}

/* Pupil <-> next / previous window in canvas order (Super+Left/Right, wheel, inspect arrows). */
static void
globe_eye_cycle(Monitor *m, int dir)
{
	GlobeMon *g = m->globe;
	Client *c = focustop(m);
	int i, n = g->ean;

	if (n < 2)
		return;
	for (i = 0; i < n && g->eall[i] != c; i++)
		;
	if (i == n)
		i = 0;
	focusclient(g->eall[(i + dir + n) % n], 1);
}

/* Called every frame from rendermon. */
static void
globe_step(Monitor *m)
{
	GlobeMon *g = m->globe;
	Client *c, *all[GLOBE_MAX], *nw[GLOBE_MAX], *ins = NULL, *tc, *foc;
	double dens[GLOBE_MAX];
	uint64_t now;
	double dt, s, W, H, f, R, base, p, tcx, tcy, tx, ty, tos, tgx, tga, dz, ks;
	double cx0, cy0, os, gx, ga, hw, hh, ii, tz, ex, ey, isc;
	int i, j, na = 0, nold = 0, nnew = 0, moving = 0, same;
	double yaw0, pit0, pt0, ik0, fade0, es, zz, vx, vy, vl;
	double ewid = 0.0, ehei = 0.0, v = 1.0, tgy = 1.0, gy, bl, ang, gtx, gty, ke, ef, etx, ety, esz;
	int eyes, estyle, restyle, gazing = 0, ri;

	if (!g || (!g->on && !g->glide && g->fade <= 0.0))
		return;
	now = penumbra_monotonic_ms();
	dt = g->last_ms ? (double)(now - g->last_ms) / 1000.0 : 0.0;
	g->last_ms = now;
	dt = fmin(dt, 0.1);
	yaw0 = g->yaw; pit0 = g->pitch; pt0 = g->pt; ik0 = g->ik; fade0 = g->fade;

	if (g->on && (!globeenable || m->tagset[m->seltags] != g->tagset)) {
		if (!globeenable) {
			g->on = 0;
			g->glide = 1;
			g->insp = 0;
		} else {
			globe_stop_now(m);
			return;
		}
	}

	estyle = GLOBE_EYE;
	restyle = g->lstyle && g->lstyle != globestyle + 1;  /* the style was switched while running */

	/* who takes part: windows that left (other tag, fullscreen) go back at once */
	wl_list_for_each_reverse(c, &clients, link)
		if (c->mon == m && c->oin && !orbit_eligible(c, m))
			globe_release(c);
	wl_list_for_each_reverse(c, &clients, link)
		if (orbit_eligible(c, m) && na < GLOBE_MAX) {
			if (g->on && !c->oin) {  /* joins: remember where it was, fly from there */
				c->oin = 1;
				c->inertia = 0;
				c->osave = c->tanim ? c->ta_to : c->geom;
				c->tanim = 0;
				c->oscale = 1.0;
				c->gsx = 1.0;
				c->galpha = 1.0;
				c->glon = GLOBE_UNSET;
				c->ocx = c->geom.x + c->geom.width / 2.0;
				c->ocy = c->geom.y + c->geom.height / 2.0;
				nw[nnew++] = c;
			} else if (c->oin) {
				if (restyle) {  /* the other style lays everything out again */
					c->glon = GLOBE_UNSET;
					nw[nnew++] = c;
				} else
					nold++;
			}
			if (c->oin)
				all[na++] = c;
		}
	if (estyle)  /* (the eye layout is made below) */
		;
	else if (nnew && !nold)
		globe_layout(g, nw, nnew, focustop(m));
	else
		for (i = 0; i < nnew; i++) {
			globe_place_one(g, nw[i], m);
			if (nw[i] == focustop(m))
				globe_focus(nw[i]);
		}
	if (g->on && !na)
		g->on = 0;

	s = fabs(m->zoom_scale) > 1e-9 ? m->zoom_scale : 1.0;
	W = m->w.width / s;
	H = m->w.height / s;
	tcx = ((m->w.x + m->w.width / 2.0) - m->zoom_pan_x - m->tag_off_x) / s - m->pan_off_x;
	tcy = ((m->w.y + m->w.height / 2.0) - m->zoom_pan_y) / s - m->pan_off_y;
	f = globefov * 0.85 * sqrt(W * H);
	g->fscr = f * s;
	R = (double)globeradius;
	eyes = !estyle && globeeye && globeeyestrength > 0;
	es = MAX(0, MIN(100, globeeyestrength)) / 100.0;
	base = 1.25 * f / R;

	/* fly in / out progress */
	if (globeanimate)
		g->pt = fmax(0.0, fmin(1.0, g->pt + (g->on ? dt : -dt) / GLOBE_SECS));
	else
		g->pt = g->on ? 1.0 : 0.0;
	p = bezier_ease(globebezier, g->pt);
	if (g->on && g->pt >= 1.0)  /* arrived: no more frames just for the fly in */
		g->glide = 0;

	/* camera: inertia, swing to a target, idle drift */
	if (g->on) {
		if (!g->drag) {
			g->yaw += g->vyaw * dt;
			g->pitch += g->vpitch * dt;
			g->vyaw *= exp(-3.0 * dt);
			g->vpitch *= exp(-3.0 * dt);
			if (fabs(g->vyaw) < 0.05)
				g->vyaw = 0.0;
			if (fabs(g->vpitch) < 0.05)
				g->vpitch = 0.0;
		}
		if (g->swing) {
			ks = 1.0 - exp(-7.0 * dt);  /* settles in about half a second */
			g->yaw += globe_wrap(g->yt - g->yaw) * ks;
			g->pitch += (g->ptgt - g->pitch) * ks;
			if (fabs(globe_wrap(g->yt - g->yaw)) < 0.05 && fabs(g->ptgt - g->pitch) < 0.05)
				g->swing = 0;
		}
		g->idle += (((!g->insp && !g->drag && !g->swing && globespin != 0.0
				&& now - g->touch_ms > 2000 && fabs(g->vyaw) < 0.5) ? 1.0 : 0.0) - g->idle)
			* (1.0 - exp(-1.5 * dt));
		g->yaw = globe_wrap(g->yaw + globespin * g->idle * dt);
		g->pitch = fmax(-GLOBE_PITCH_MAX, fmin(GLOBE_PITCH_MAX, g->pitch));
	}

	/* inspect: the focused window, if it is part of the globe */
	if (g->insp) {
		ins = focustop(m);
		if (!ins || !ins->oin)
			g->insp = 0;
	}
	g->ik += ((g->insp ? 1.0 : 0.0) - g->ik) * (1.0 - exp(-6.0 * dt));
	if (g->ik < 0.002 && !g->insp)
		g->ik = 0.0;
	if (g->ik > 0.001 && !ins)
		ins = focustop(m);
	if (ins && !ins->oin)
		ins = NULL;
	ii = ins ? g->ik : 0.0;

	/* style eye: layout, gaze, blink */
	if (!estyle && (g->eb || g->btimer))
		globe_eyestyle_free(g);
	if (estyle) {
		g->eyaw += globe_wrap(g->yaw - g->eprev);
		g->eprev = g->yaw;
		globe_eye_dims(m, &ewid, &ehei);
		if (na) {
			foc = focustop(m);
			if (!foc || !foc->oin)
				foc = all[0];
			if (na != g->ean || memcmp(g->eall, all, na * sizeof(*all)) || g->epup != foc
					|| g->egeo[0] != (int)ewid || g->egeo[1] != (int)ehei || g->egeo[2] != eyesize)
				globe_eye_layout(g, all, na, foc, ewid, ehei);
			memcpy(all, g->eo, na * sizeof(*all));
		}
		globe_eye_gaze(m, ewid, &gtx, &gty);
		if (!g->ginit) {
			g->gzx = gtx;
			g->gzy = gty;
			g->ginit = 1;
		} else {
			ke = 1.0 - exp(-9.0 * dt);
			g->gzx += (gtx - g->gzx) * ke;
			g->gzy += (gty - g->gzy) * ke;
			if (fabs(gtx - g->gzx) < 0.05)
				g->gzx = gtx;
			if (fabs(gty - g->gzy) < 0.05)
				g->gzy = gty;
		}
		g->gfx = gtx;
		g->gfy = gty;
		gazing = g->gzx != gtx || g->gzy != gty;
		if (g->on && eyeblink) {  /* the blink timer only runs while it is needed */
			if (!g->btimer) {
				g->btimer = wl_event_loop_add_timer(event_loop, globe_eye_blink_cb, m);
				wl_event_source_timer_update(g->btimer, 4000 + rand() % 4001);
			}
		} else if (g->btimer) {
			wl_event_source_remove(g->btimer);
			g->btimer = NULL;
		}
		bl = 1.0;
		if (g->blink0) {
			ke = (double)(now - g->blink0) / (EYE_BLINK_SECS * 1000.0);
			if (ke >= 1.0)
				g->blink0 = 0;
			else
				bl = 0.5 * (1.0 + cos(2.0 * ORBIT_PI * ke));
		}
		g->og = globeanimate ? bezier_ease(EYE_BEZ, fmin(1.0, g->pt * GLOBE_SECS / EYE_OPEN_SECS)) : g->pt;
		v = round((0.04 + 0.96 * g->og * bl) * 128.0) / 128.0;
	}

	/* every window: blend between its canvas spot and its place on the globe */
	for (i = 0; i < na; i++) {
		c = all[i];
		tgy = 1.0;
		if (estyle) {  /* slot in the eye (px from its centre), eased; the gaze moves everything */
			ri = g->ering[i];
			if (ri < 0) {
				etx = ety = 0.0;
				esz = g->epsz;
				dz = 1.0;
			} else {
				ang = 2.0 * ORBIT_PI * g->eslot[i] / g->ecnt[ri] + 0.9 * ri
					- g->eyaw * ORBIT_PI / 180.0 * (ri & 1 ? -1.0 : 1.0) * pow(0.7, ri);
				etx = g->erx[ri] * cos(ang);
				ety = 0.55 * g->erx[ri] * sin(ang);
				esz = g->esz[ri];
				dz = 0.5;
			}
			if (c->glon >= GLOBE_UNSET / 2) {
				c->glon = etx;
				c->glat = ety;
				c->gsz = esz;
			} else {
				ef = 1.0 - exp(-12.0 * dt);  /* about 0.4 s */
				c->glon += (etx - c->glon) * ef;
				c->glat += (ety - c->glat) * ef;
				c->gsz += (esz - c->gsz) * ef;
				if (fabs(etx - c->glon) < 0.05 && fabs(ety - c->glat) < 0.05 && fabs(esz - c->gsz) < 0.05) {
					c->glon = etx;
					c->glat = ety;
					c->gsz = esz;
				}
			}
			ex = (c->glon + g->gzx) / s;
			ey = (c->glat + g->gzy) * v / s;
		} else
			globe_project(g, c->glon, c->glat, f, &ex, &ey, &dz);
		dens[i] = dz;
		if (estyle) {
			tos = c->gsz / (fmax(1.0, fmax(c->geom.width, c->geom.height)) * s);
			tgx = 1.0;
			tga = 1.0;
			tgy = v;
		} else if (dz > 0.05) {
			tos = base * fmin(1.0, fmax(0.25, pow(dz, 0.8)));
			tgx = fmin(1.0, fmax(0.3, dz));
			tga = (0.55 + 0.45 * fmin(1.0, dz / 0.6)) * fmin(1.0, (dz - 0.05) / 0.15);
		} else {
			tos = base * 0.15;
			tgx = 1.0;
			tga = globeghosts ? 0.18 : 0.0;
		}
		tx = tcx + ex;
		ty = tcy + ey;
		if (ii > 0.0) {
			if (c == ins) {
				isc = fmax(0.2, fmin(globeinspectmax, fmin(0.8 * H / fmax(1, c->geom.height),
						0.9 * W / fmax(1, c->geom.width))));
				tx += (tcx - tx) * ii;
				ty += (tcy - ty) * ii;
				tos += (isc - tos) * ii;
				tgx += (1.0 - tgx) * ii;
				tgy += (1.0 - tgy) * ii;
				tga += (1.0 - tga) * ii;
			} else {  /* the others slide outward and back, and dim */
				tx = tcx + (tx - tcx) * (1.0 + 0.3 * ii);
				ty = tcy + (ty - tcy) * (1.0 + 0.3 * ii);
				tos *= 1.0 - 0.2 * ii;
				tga *= 1.0 - 0.75 * ii;
			}
		}
		cx0 = c->osave.x + c->osave.width / 2.0;
		cy0 = c->osave.y + c->osave.height / 2.0;
		c->ocx = cx0 + (tx - cx0) * p;
		c->ocy = cy0 + (ty - cy0) * p;
		os = 1.0 + (tos - 1.0) * p;
		gx = 1.0 + (tgx - 1.0) * p;
		ga = 1.0 + (tga - 1.0) * p;
		gy = round((1.0 + (tgy - 1.0) * p) * 256.0) / 256.0;
		os = round(os * 512.0) / 512.0;  /* sub-pixel steps: an unchanged window is not touched at all */
		gx = round(gx * 512.0) / 512.0;
		ga = round(ga * 64.0) / 64.0;
		c->oscale = os;
		c->gsx = gx;
		c->gsy = gy;
		c->galpha = fmax(0.002, ga);
		hw = c->geom.width * os * gx / 2.0;
		hh = c->geom.height * os * gy / 2.0;
		c->geom.x = (int)llround(c->ocx - hw);
		c->geom.y = (int)llround(c->ocy - hh);
		if (!eyes && !estyle && (c->gshadow || c->gdim))
			globe_eye_drop(c);
		if (!g->on && g->pt <= 0.0)
			continue;
		{  /* everything that zoom_update_scene_client() and client_apply_alpha() depend on */
			double k[21] = { 1.0, c->geom.x, c->geom.y, os, gx, c->galpha,
				ga > 0.01 && VISIBLEON(c, m) && c != waiting_geo_client && !c->opening,
				m->zoom_scale, m->zoom_pan_x, m->zoom_pan_y, m->pan_off_x, m->pan_off_y,
				m->tag_off_x, focusfx_scale(c), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };

			para_window_off(c, m, &k[14], &k[15]);
			if (eyes) {  /* depth shadow and limb dimming, see globe_eye_client() */
				zz = fmin(1.0, dz);
				if (c == ins)
					zz += (1.0 - zz) * ii;
				if (dz > 0.05 && ga > 0.01) {
					vx = ex / (0.9 * f);
					vy = ey / (0.9 * f);
					vl = hypot(vx, vy);
					vl = vl > 1.0 ? 1.0 / vl : 1.0;
					k[16] = round(10.0 + 18.0 * (1.0 - zz));
					k[17] = round(64.0 * 0.5 * es * (0.4 + 0.6 * (1.0 - zz)) * c->galpha * p);
					k[18] = round(64.0 * pow(1.0 - zz, 1.4) * 0.55 * es * c->galpha * p);
					k[19] = round(16.0 * vx * vl) * 100.0 + round(16.0 * vy * vl);
				}
			}
			if (estyle && ga > 0.01) {  /* a soft lift under the thumbnails */
				k[16] = 6.0;
				k[17] = round(64.0 * 0.35 * c->galpha * p);
			}
			k[20] = gy;
			k[5] += c->alpha;
			if (!memcmp(k, c->gkey, sizeof(k)))
				continue;
			memcpy(c->gkey, k, sizeof(k));
		}
		wlr_scene_node_set_enabled(&c->scene->node, ga > 0.01 && VISIBLEON(c, m)
			&& c != waiting_geo_client && !c->opening);
		zoom_update_scene_client(c);
		client_apply_alpha(c);
		if (eyes || estyle) {
			double es2 = s * os * focusfx_scale(c);

			globe_eye_client(c, MAX(1, (int)llround(c->geom.width * es2 * gx)), MAX(1, (int)llround(c->geom.height * es2 * gy)),
				(int)c->gkey[16], (int)c->gkey[17], (int)c->gkey[18],
				(int)llround(c->gkey[19] / 100.0), (int)(c->gkey[19] - 100.0 * llround(c->gkey[19] / 100.0)));
		}
		moving = 1;
	}

	/* depth: far windows first, the nearest (or the inspected one) on top */
	if (na) {
		Client *ord[GLOBE_MAX];

		for (i = 0; i < na; i++)
			ord[i] = all[i];
		for (i = 1; i < na; i++)
			for (j = i; j > 0 && dens[j - 1] > dens[j]; j--) {
				tz = dens[j]; dens[j] = dens[j - 1]; dens[j - 1] = tz;
				tc = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = tc;
			}
		if (ins && ii > 0.0)
			for (i = 0; i < na; i++)
				if (ord[i] == ins) {
					for (j = i; j < na - 1; j++)
						ord[j] = ord[j + 1];
					ord[na - 1] = ins;
					break;
				}
		same = na == g->nord;
		for (i = 0; same && i < na; i++)
			same = ord[i] == g->ord[i];
		if (!same) {
			for (i = 0; i < na; i++) {
				wlr_scene_node_raise_to_top(&ord[i]->scene->node);
				g->ord[i] = ord[i];
			}
			g->nord = na;
		}
	} else
		g->nord = 0;

	globe_eye_update(m, g, p, ii);
	if (estyle && (g->on || g->pt > 0.0))
		globe_eye_show(m, g, ewid, ehei, v, fmin(1.0, g->pt * 4.0) * (1.0 - 0.7 * ii));
	/* wireframe */
	if (g->on && globegrid && globeenable && !estyle)
		g->fade = fmin(1.0 - 0.8 * ii, g->fade + dt / 0.5);
	else
		g->fade = fmax(0.0, g->fade - dt / 0.5);
	if (!estyle || g->fade > 0.0 || fade0 > 0.0)
		globe_dots_update(m, g, f, tcx, tcy);
	g->lstyle = globestyle + 1;

	if (!g->on && g->pt <= 0.0) {
		for (i = 0; i < na; i++)
			globe_release(all[i]);
		g->glide = 0;
		g->nord = 0;
		globe_eye_free(g);
		globe_eyestyle_free(g);
		g->lstyle = 0;
		moving = 0;
		if (istiling(m))
			tile_arrange(m, 1);
	}
	/* the next frame only while something is still moving (the camera, the fly in/out,
	 * inspect, the wireframe fade, the idle spin that waits to start); input asks for its own */
	if (!g->on || g->glide || nnew || moving || g->swing || g->drag || g->yaw != yaw0 || g->pitch != pit0
			|| g->pt != pt0 || g->ik != ik0 || g->fade != fade0 || g->vyaw != 0.0 || g->vpitch != 0.0
			|| gazing || g->blink0
			|| (globespin != 0.0 && !g->insp))
		wlr_output_schedule_frame(m->wlr_output);
}

/* Super+G: start or stop the globe on the current tag. */
void
toggleglobe(const Arg *arg)
{
	Monitor *m = selmon;
	GlobeMon *g;
	Client *c;
	int any = 0;

	if (!m || !m->canvas || !globeenable)
		return;
	g = globe_get(m);
	if (g->on) {
		g->on = g->insp = 0;
		g->glide = 1;
		g->drag = 0;
		if (gdrag == g)
			gdrag = NULL;
	} else {
		orbit_stop_now(m);
		wl_list_for_each(c, &clients, link)
			if (orbit_eligible(c, m))
				any = 1;
		if (!any && !g->glide)
			return;
		if (!g->glide) {
			g->pt = 0.0;
			g->yaw = g->pitch = g->vyaw = g->vpitch = 0.0;
			g->swing = g->insp = 0;
			g->ik = g->idle = 0.0;
			g->nord = 0;
			g->eyaw = g->eprev = 0.0;
			g->lstyle = 0;
		}
		g->on = g->glide = 1;
		g->tagset = m->tagset[m->seltags];
		g->touch_ms = penumbra_monotonic_ms();
		g->last_ms = 0;
		if (g->step < 1.0)
			g->step = 30.0;
	}
	wlr_output_schedule_frame(m->wlr_output);
}

/* Moves the focus (and so the inspection) to the neighbouring window: dx = +1 right, dy = +1 up. */
static void
globe_nav(Monitor *m, int dx, int dy)
{
	Client *c = focustop(m), *o, *best = NULL;
	double dl, dt, sc, bs = 1e9;

	if (!c || !c->oin)
		return;
	if (GLOBE_EYE) {  /* no directions in the eye: previous / next window */
		globe_eye_cycle(m, dx + dy > 0 ? 1 : -1);
		return;
	}
	wl_list_for_each(o, &clients, link) {
		if (o == c || !o->oin || o->mon != m || o->glon >= GLOBE_UNSET / 2)
			continue;
		dt = o->glat - c->glat;
		if (dx) {  /* same ring, next one in that direction (wraps around) */
			if (fabs(dt) > 6.0)
				continue;
			sc = fmod(dx * (o->glon - c->glon) + 720.0, 360.0);
			if (sc < 0.01)
				continue;
		} else {
			if (dt * dy < 6.0)
				continue;
			dl = globe_wrap(o->glon - c->glon);
			sc = fabs(dt) * 4.0 + fabs(dl);
		}
		if (sc < bs) {
			bs = sc;
			best = o;
		}
	}
	if (best)
		focusclient(best, 1);
}

/* Super+I: inspect the focused window / leave inspect mode. */
void
toggleglobeinspect(const Arg *arg)
{
	GlobeMon *g = selmon ? selmon->globe : NULL;
	Client *c;

	if (!g || !g->on)
		return;
	if (g->insp)
		g->insp = 0;
	else if ((c = focustop(selmon)) && c->oin)
		g->insp = 1;
	g->touch_ms = penumbra_monotonic_ms();
	wlr_output_schedule_frame(selmon->wlr_output);
}

/* Super+arrows: turn the globe by one window (0 left, 1 right, 2 up, 3 down); while inspecting: next window. */
void
globestep(const Arg *arg)
{
	GlobeMon *g = selmon ? selmon->globe : NULL;
	int i = arg->i;

	if (!g || !g->on)
		return;
	if (g->insp)
		globe_nav(selmon, i == 1 ? 1 : i == 0 ? -1 : 0, i == 2 ? 1 : i == 3 ? -1 : 0);
	else if (GLOBE_EYE) {
		if (i < 2)
			globe_eye_cycle(selmon, i == 1 ? 1 : -1);
	} else {
		if (!g->swing) {
			g->yt = g->yaw;
			g->ptgt = g->pitch;
			g->swing = 1;
		}
		g->vyaw = g->vpitch = 0.0;
		if (i < 2)
			g->yt += (i == 1 ? 1.0 : -1.0) * g->step;
		else
			g->ptgt = fmax(-GLOBE_PITCH_MAX, fmin(GLOBE_PITCH_MAX, g->ptgt + (i == 2 ? 10.0 : -10.0)));
	}
	g->touch_ms = penumbra_monotonic_ms();
	wlr_output_schedule_frame(selmon->wlr_output);
}

/* Inspect-only keys (checked before the keybinds); everything else goes to the window. */
static int
globe_key(uint32_t mods, xkb_keysym_t sym)
{
	GlobeMon *g = selmon ? selmon->globe : NULL;

	if (!g || !g->on || !g->insp || CLEANMASK(mods))
		return 0;
	switch (sym) {
	case XKB_KEY_Left:  globe_nav(selmon, -1, 0); break;
	case XKB_KEY_Right: globe_nav(selmon, 1, 0); break;
	case XKB_KEY_Up:    globe_nav(selmon, 0, 1); break;
	case XKB_KEY_Down:  globe_nav(selmon, 0, -1); break;
	case XKB_KEY_Escape:
	case XKB_KEY_Return:
	case XKB_KEY_KP_Enter:
		g->insp = 0;
		break;
	default:
		return 0;
	}
	g->touch_ms = penumbra_monotonic_ms();
	wlr_output_schedule_frame(selmon->wlr_output);
	return 1;
}

/* A window was focused: swing the camera so it is in the middle. */
static void
globe_focus(Client *c)
{
	GlobeMon *g = c && c->mon ? c->mon->globe : NULL;

	if (!g || !g->on || !c->oin || c->glon >= GLOBE_UNSET / 2)
		return;
	if (GLOBE_EYE) {  /* the pupil changes in the next step */
		g->touch_ms = penumbra_monotonic_ms();
		wlr_output_schedule_frame(c->mon->wlr_output);
		return;
	}
	g->yt = g->yaw + globe_wrap(c->glon - g->yaw);
	g->ptgt = fmax(-GLOBE_PITCH_MAX, fmin(GLOBE_PITCH_MAX, c->glat));
	g->swing = 1;
	g->vyaw = g->vpitch = 0.0;
	g->touch_ms = penumbra_monotonic_ms();
	wlr_output_schedule_frame(c->mon->wlr_output);
}

/* Button press hook: 1 = taken (background drag started). Also spots double clicks on windows. */
static int
globe_press(Client *c, int click, uint32_t mods, uint32_t button, uint32_t time)
{
	GlobeMon *g = selmon ? selmon->globe : NULL;

	if (!g || !g->on || button != BTN_LEFT || CLEANMASK(mods) || spawnregion_active)
		return 0;  /* (a new window waits for its spawn region) */
	g->touch_ms = penumbra_monotonic_ms();
	if (click == ClkRoot) {
		g->drag = 1;
		g->drag_ms = g->touch_ms;
		g->vyaw = g->vpitch = 0.0;
		g->swing = 0;
		gdrag = g;
		cursor_mode = CurPressed;
		return 1;
	}
	if (click == ClkClient && c && c->oin) {
		if (GLOBE_EYE && eyeblink && c != focustop(selmon))  /* (a click on a window) */
			g->blink0 = g->touch_ms;
		if (g->lastclick == c && time - g->lastclick_ms < 350) {
			g->lastclick = NULL;
			focusclient(c, 1);
			toggleglobeinspect(NULL);
		} else {
			g->lastclick = c;
			g->lastclick_ms = time;
		}
	}
	return 0;
}

/* Button release hook: 1 = the drag ended. */
static int
globe_release_button(void)
{
	GlobeMon *g = gdrag;

	if (!g)
		return 0;
	gdrag = NULL;
	g->drag = 0;
	g->touch_ms = penumbra_monotonic_ms();
	if (g->touch_ms - g->drag_ms > 80)  /* held still: no fling */
		g->vyaw = g->vpitch = 0.0;
	return 1;
}

/* Pointer motion hook while dragging the background: turns the camera. */
static int
globe_drag(double dx, double dy)
{
	GlobeMon *g = gdrag;
	uint64_t now;
	double dt, dy_deg, dp_deg, kdeg;

	if (!g)
		return 0;
	now = penumbra_monotonic_ms();
	kdeg = 180.0 / ORBIT_PI / fmax(100.0, g->fscr);
	dy_deg = -dx * kdeg;
	dp_deg = dy * kdeg;
	g->yaw = globe_wrap(g->yaw + dy_deg);
	g->pitch = fmax(-GLOBE_PITCH_MAX, fmin(GLOBE_PITCH_MAX, g->pitch + dp_deg));
	dt = fmax(0.004, (double)(now - g->drag_ms) / 1000.0);
	g->vyaw = 0.6 * g->vyaw + 0.4 * dy_deg / dt;
	g->vpitch = 0.6 * g->vpitch + 0.4 * dp_deg / dt;
	g->drag_ms = g->touch_ms = now;
	if (selmon)
		wlr_output_schedule_frame(selmon->wlr_output);
	return 1;
}

/* Wheel hook: inspecting = next/previous window, else zoom the field of view over the background. */
static int
globe_wheel(int click, uint32_t mods, int down)
{
	GlobeMon *g = selmon ? selmon->globe : NULL;

	if (!g || !g->on || CLEANMASK(mods))
		return 0;
	if (g->insp)
		globe_nav(selmon, down ? 1 : -1, 0);
	else if (click == ClkRoot && GLOBE_EYE)
		globe_eye_cycle(selmon, down ? 1 : -1);
	else if (click == ClkRoot)
		globefov = fmax(0.4, fmin(2.5, globefov * (down ? 1.0 / 1.1 : 1.1)));
	else
		return 0;
	g->touch_ms = penumbra_monotonic_ms();
	wlr_output_schedule_frame(selmon->wlr_output);
	return 1;
}
