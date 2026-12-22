/*
 * Tiling, per tag (Super+T flips the current tag between canvas and tiling).
 *
 * Layout is "dwindle" like Hyprland's: every new window takes half of the
 * space left by the previous one, splitting along the longer side. Windows
 * slide into their places with an animation whenever the layout changes
 * (window opened/closed, tiling turned on/off, windows swapped).
 *
 * On a tiling tag the canvas is locked: no panning or zooming. Dragging a
 * tiled window (Super+drag, or long-press with a finger) and dropping it on
 * another one swaps the two. Super+Shift+Space lets one window float on top.
 */

#define TILE_MAX 64

/* layouts, chosen per tag (m->tlayout); same order as tile_names */
enum { LayDwindle, LayMaster, LayCentered, LayColumns, LayGrid, LayMonocle, LayCount };
static const char *const tile_names[] = { "dwindle", "master", "centered", "columns", "grid", "monocle", NULL };
static const char *const tile_syms[] = { "[\\]", "[M]", "|M|", "|||", "###", "[ ]" };

static int
istiling(Monitor *m)
{
	return m && m->canvas && m->tiling[getcurrenttag(m)];
}

/* layout of the current tag of m */
static int
tile_layout(Monitor *m)
{
	int v = m->tlayout[getcurrenttag(m)];

	return v > 0 && v <= LayCount ? v - 1 : tilelayout;
}

/* layout symbol shown by printstatus */
static const char *
tile_symbol(Monitor *m)
{
	return istiling(m) ? tile_syms[tile_layout(m)] : "><>";
}

/* Cell i of n equal cells covering len px from pos with gap px between. */
static void
tile_cell(int pos, int len, int n, int i, int gap, int *p, int *l)
{
	int cell = MAX(1, (len - gap * (n - 1)) / n);

	*p = pos + i * (cell + gap);
	*l = i == n - 1 ? MAX(1, pos + len - *p) : cell;
}

/* Box of window i of n inside area for the layout lay. */
static struct wlr_box
tile_box(int lay, struct wlr_box area, int n, int i, int gi)
{
	struct wlr_box b = area;
	int mw, sw, k, nl, cols, rows, r, inrow, half;

	if (n == 1 || lay == LayMonocle)
		return b;
	switch (lay) {
	case LayMaster:
		mw = (int)((area.width - gi) * tilesplit);
		if (i == 0) {
			b.width = mw;
		} else {
			b.x = area.x + mw + gi;
			b.width = area.width - mw - gi;
			tile_cell(area.y, area.height, n - 1, i - 1, gi, &b.y, &b.height);
		}
		break;
	case LayCentered:
		if (n == 2)
			return tile_box(LayMaster, area, n, i, gi);
		mw = (int)((area.width - 2 * gi) * tilesplit);
		sw = (area.width - 2 * gi - mw) / 2;
		nl = n / 2;  /* odd stack entries (1, 3, ...) go left, even right */
		if (i == 0) {
			b.x = area.x + sw + gi;
			b.width = mw;
		} else if (i % 2) {
			k = i / 2;
			b.x = area.x;
			b.width = sw;
			tile_cell(area.y, area.height, nl, k, gi, &b.y, &b.height);
		} else {
			k = i / 2 - 1;
			b.x = area.x + sw + gi + mw + gi;
			b.width = area.x + area.width - b.x;
			tile_cell(area.y, area.height, n - 1 - nl, k, gi, &b.y, &b.height);
		}
		break;
	case LayColumns:
		tile_cell(area.x, area.width, n, i, gi, &b.x, &b.width);
		break;
	case LayGrid:
		cols = 1;
		while (cols * cols < n)
			cols++;
		rows = (n + cols - 1) / cols;
		r = i / cols;
		inrow = r == rows - 1 ? n - r * cols : cols;  /* the last row may be shorter */
		tile_cell(area.y, area.height, rows, r, gi, &b.y, &b.height);
		tile_cell(area.x, area.width, inrow, i - r * cols, gi, &b.x, &b.width);
		break;
	default:  /* dwindle: every window halves what the previous left */
		for (k = 0; k < i; k++) {
			if (area.width >= area.height) {
				half = (int)((area.width - gi) * tilesplit);
				area.x += half + gi;
				area.width -= half + gi;
			} else {
				half = (int)((area.height - gi) * tilesplit);
				area.y += half + gi;
				area.height -= half + gi;
			}
		}
		b = area;
		if (i < n - 1) {
			if (area.width >= area.height)
				b.width = (int)((area.width - gi) * tilesplit);
			else
				b.height = (int)((area.height - gi) * tilesplit);
		}
		break;
	}
	return b;
}

/* Is c laid out by the tiler on m right now? */
static int
tile_managed(Client *c, Monitor *m)
{
	return c->mon == m && VISIBLEON(c, m) && !c->isfullscreen && !c->notile
		&& !client_is_unmanaged(c) && c != waiting_geo_client
		&& client_surface(c)->mapped && !client_get_parent(c);
}

/* Window currently carried by the mouse or a finger: left out of the layout
 * so it follows the pointer, and gets a slot again when dropped. */
static int
tile_carried(Client *c)
{
	return (cursor_mode == CurMove && grabc == c) || touch_movec == c;
}

/* Swaps two entries of the clients list (their layout order). */
static void
tile_swap(Client *a, Client *b)
{
	struct wl_list *ap = a->link.prev;

	if (a->link.next == &b->link) {  /* a directly before b */
		wl_list_remove(&a->link);
		wl_list_insert(&b->link, &a->link);
		return;
	}
	if (b->link.next == &a->link) {
		wl_list_remove(&b->link);
		wl_list_insert(&a->link, &b->link);
		return;
	}
	wl_list_remove(&a->link);
	wl_list_insert(&b->link, &a->link);  /* a goes after b */
	wl_list_remove(&b->link);
	wl_list_insert(ap, &b->link);  /* b goes where a was */
}

static double
tile_lerp(double a, double b, double t)
{
	return a + (b - a) * t;
}

/* Moves c to box, sliding there if animate is set. The final size is sent to
 * the app right away; only the position is animated (cheap, no re-renders). */
static void
tile_place(Client *c, struct wlr_box box, int animate)
{
	if (c->tanim && !memcmp(&c->ta_to, &box, sizeof(box)))
		return;  /* already heading there */
	if (!c->tanim && !memcmp(&c->geom, &box, sizeof(box)))
		return;
	if (!animate || !animatetile || adur(tileduration) <= 0.0) {
		c->tanim = 0;
		resize(c, box, 0);
		return;
	}
	c->ta_from = c->geom;
	c->ta_to = box;
	c->ta_t0 = penumbra_monotonic_ms();
	c->tanim = 1;
	resize(c, (struct wlr_box){ c->geom.x, c->geom.y, box.width, box.height }, 0);
	if (c->mon)
		wlr_output_schedule_frame(c->mon->wlr_output);
}

/* Lays out all tiled windows of m. */
static void
tile_arrange(Monitor *m, int animate)
{
	Client *c, *list[TILE_MAX];
	struct wlr_box area, box;
	int n = 0, i, lay, gi = tilegapsin;

	if (!istiling(m) || orbit_busy(m))
		return;
	/* oldest first: the first window keeps the biggest piece */
	wl_list_for_each_reverse(c, &clients, link)
		if (n < TILE_MAX && tile_managed(c, m) && !tile_carried(c))
			list[n++] = c;
	if (!n)
		return;

	area = m->w;
	/* the bar floats over windows: keep tiles out from under it */
	if (m->bar_vis && m->bar_area.width > 0 && m->bar_area.height > 0) {
		struct wlr_box *b = &m->bar_area;
		int e;
		switch (m->bar_pos) {
		case BarBottom:
			if (area.y + area.height > b->y)
				area.height = MAX(1, b->y - area.y);
			break;
		case BarTop:
			if (area.y < (e = b->y + b->height)) {
				area.height -= e - area.y;
				area.y = e;
			}
			break;
		case BarLeft:
			if (area.x < (e = b->x + b->width)) {
				area.width -= e - area.x;
				area.x = e;
			}
			break;
		case BarRight:
			if (area.x + area.width > b->x)
				area.width = MAX(1, b->x - area.x);
			break;
		}
	}
	area.x += tilegapsout;
	area.y += tilegapsout;
	area.width -= 2 * tilegapsout;
	area.height -= 2 * tilegapsout;

	lay = tile_layout(m);
	for (i = 0; i < n; i++) {
		box = tile_box(lay, area, n, i, gi);
		box.width = MAX(box.width, 1 + 2 * (int)list[i]->bw);
		box.height = MAX(box.height, 1 + 2 * (int)list[i]->bw);
		tile_place(list[i], box, animate && !list[i]->tnew);
	}
	/* monocle stacks everything: the focused window goes on top */
	if (lay == LayMonocle && (c = focustop(m)) && tile_managed(c, m))
		wlr_scene_node_raise_to_top(&c->scene->node);
}

/* Called every frame from rendermon. */
static void
tile_anim_step(Monitor *m)
{
	Client *c;
	double t, e;
	int busy = 0;

	wl_list_for_each(c, &clients, link) {
		if (!c->tanim || c->mon != m)
			continue;
		t = aprog(c->ta_t0, tileduration);
		if (t >= 1.0) {
			c->tanim = 0;
			resize(c, c->ta_to, 0);
			continue;
		}
		e = bezier_ease(tilebezier, t);
		c->geom.x = (int)llround(tile_lerp(c->ta_from.x, c->ta_to.x, e));
		c->geom.y = (int)llround(tile_lerp(c->ta_from.y, c->ta_to.y, e));
		c->geom.width = c->ta_to.width;
		c->geom.height = c->ta_to.height;
		zoom_update_scene_client(c);
		busy = 1;
	}
	if (busy)
		wlr_output_schedule_frame(m->wlr_output);
}

/* tiles live at 100% zoom: drop a canvas zoom when a tiling tag comes up */
static void
tile_zoom_reset(Monitor *m)
{
	if (fabs(m->zoom_scale - 1.0) < 1e-9)
		return;
	m->zoom_scale = m->zoom_target = 1.0;
	m->zoom_pan_x = m->zoom_pan_y = 0.0;
	m->zoom_anim_t = 1.0;
	m->zoom_popups_dirty = 1;
	zoom_apply(m);
}

/* Super+T: switch the current tag between canvas and tiling. */
void
toggletiling(const Arg *arg)
{
	Monitor *m = selmon;
	Client *c;
	int ti;

	if (!m || !m->canvas)
		return;
	if (orbit_busy(m)) {  /* leave orbit mode first; Super+T again to tile */
		orbit_stop_now(m);
		return;
	}
	ti = getcurrenttag(m);
	m->tiling[ti] = !m->tiling[ti];

	if (m->tiling[ti]) {
		/* remember where every window floated, to put it back later */
		wl_list_for_each(c, &clients, link) {
			if (!tile_managed(c, m))
				continue;
			c->tsave = c->geom;
			c->tsaved = 1;
			c->inertia = 0;
		}
		tile_zoom_reset(m);  /* tiles live at 100% zoom */
		tile_arrange(m, 1);
	} else {
		wl_list_for_each(c, &clients, link) {
			if (!tile_managed(c, m) || !c->tsaved)
				continue;
			c->tsaved = 0;
			tile_place(c, c->tsave, 1);
		}
	}
	printstatus();
}

/* Super+Shift+Space: let the focused window float above the tiles (or put
 * it back into the layout). */
void
toggletilefloat(const Arg *arg)
{
	Client *c = focustop(selmon);

	if (!c || !istiling(c->mon))
		return;
	c->notile = !c->notile;
	if (c->notile) {
		struct wlr_box b = c->tsaved ? c->tsave : (struct wlr_box){
			c->mon->w.x + c->mon->w.width / 4, c->mon->w.y + c->mon->w.height / 4,
			c->mon->w.width / 2, c->mon->w.height / 2 };
		wlr_scene_node_raise_to_top(&c->scene->node);
		tile_place(c, b, 1);
	}
	tile_arrange(c->mon, 1);
}

/* Super+Return: swap the focused window with the biggest (first) tile. */
void
tilepromote(const Arg *arg)
{
	Client *c = focustop(selmon), *first = NULL, *it;

	if (!c || !istiling(c->mon) || !tile_managed(c, c->mon))
		return;
	wl_list_for_each_reverse(it, &clients, link)
		if (tile_managed(it, c->mon)) {
			first = it;
			break;
		}
	if (!first || first == c)
		return;
	tile_swap(first, c);
	tile_arrange(c->mon, 1);
}

/* A carried window was let go at (x, y): swap it with the tile under that
 * point (or let it snap back to its own slot). Returns 1 if this was a tiled
 * drop, so the caller skips the floating inertia fling. */
static int
tile_drop(Client *c, double x, double y)
{
	Monitor *m = c ? c->mon : NULL;
	Client *it, *target = NULL;

	if (!m || !istiling(m) || !tile_managed(c, m))
		return 0;
	c->inertia = 0;
	wl_list_for_each(it, &clients, link) {
		struct wlr_box b;
		if (it == c || !tile_managed(it, m))
			continue;
		b = it->tanim ? it->ta_to : it->geom;
		if (x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height) {
			target = it;
			break;
		}
	}
	if (target)
		tile_swap(target, c);
	tile_arrange(m, 1);
	return 1;
}

/* Super+Ctrl+T: next layout for the current tag. */
void
tilecyclelayout(const Arg *arg)
{
	Monitor *m = selmon;

	if (!m || !m->canvas || !istiling(m) || orbit_busy(m))
		return;
	m->tlayout[getcurrenttag(m)] = (tile_layout(m) + 1) % LayCount + 1;
	tile_arrange(m, 1);
	printstatus();
}

/* Super+Ctrl+H / L: shrink / grow tilesplit by arg->f. */
void
tilesplitadj(const Arg *arg)
{
	tilesplit = fmin(0.9, fmax(0.1, tilesplit + (double)arg->f));
	if (selmon && istiling(selmon))
		tile_arrange(selmon, 1);
}
