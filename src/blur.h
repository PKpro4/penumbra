/*
 * Backdrop blur (scenefx). The settings blur, blurstrength and bluradaptive
 * (config_appearance.h, live via settings.h) decide what the scene blurs
 * with; the per-buffer on/off switch lives in client_alpha_iter (windows,
 * only while see-through) and bar_mon_create / st_apply (the bar).
 */

#include <dirent.h>

static int blur_set_passes = -1, blur_set_radius = -1;  /* last values given to scenefx */
static int blur_last_busy;
static int blur_onbat;
static uint64_t blur_bat_ms;

/* 1 when running on battery (a "Mains" supply that is offline); checked at most every 5 s */
static int
blur_on_battery(void)
{
	uint64_t now = penumbra_monotonic_ms();
	char path[320], buf[16];
	struct dirent *e;
	DIR *d;
	FILE *f;
	int mains = 0, online = 0;

	if (blur_bat_ms && now - blur_bat_ms < 5000)
		return blur_onbat;
	blur_bat_ms = now;
	if ((d = opendir("/sys/class/power_supply"))) {
		while ((e = readdir(d))) {
			if (e->d_name[0] == '.')
				continue;
			snprintf(path, sizeof(path), "/sys/class/power_supply/%s/type", e->d_name);
			if (!(f = fopen(path, "r")))
				continue;
			if (fgets(buf, sizeof(buf), f) && !strncmp(buf, "Mains", 5)) {
				mains = 1;
				fclose(f);
				snprintf(path, sizeof(path), "/sys/class/power_supply/%s/online", e->d_name);
				if ((f = fopen(path, "r"))) {
					if (fgets(buf, sizeof(buf), f) && atoi(buf) > 0)
						online = 1;
					fclose(f);
				}
				continue;
			}
			fclose(f);
		}
		closedir(d);
	}
	blur_onbat = mains && !online;
	return blur_onbat;
}

/*
 * The one place that maps the strength setting (1..10) to scenefx's blur
 * data: passes = 1 + (strength - 1) / 3 (1..4), radius = strength + 2. The
 * adaptive mode takes 2 off the strength on battery and drops to a single
 * pass while something animates. noise/brightness/contrast/saturation stay at
 * scenefx's defaults. wlr_scene_set_blur_data is only called on a change.
 */
static void
blur_update(int busy)
{
	struct blur_data d = blur_data_get_default();
	int s = blurstrength, passes, radius;

	blur_last_busy = busy;
	if (!scene)
		return;
	if (bluradaptive && blur_on_battery())
		s = s > 3 ? s - 2 : 1;
	passes = 1 + (s - 1) / 3;
	radius = s + 2;
	if (bluradaptive && busy)
		passes = 1;
	if (passes == blur_set_passes && radius == blur_set_radius)
		return;
	blur_set_passes = passes;
	blur_set_radius = radius;
	wlr_scene_set_blur_data(scene, passes, radius, d.noise, d.brightness,
			d.contrast, d.saturation);
}
