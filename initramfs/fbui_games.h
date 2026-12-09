/* Copyright (C) 2026 Chokri Hammedi (blue0x1) <https://github.com/blue0x1> */
/*
 * Small games for the long waits (progress and busy pages), included by
 * fbui.c. X on the waiting page opens a picker of 10 games; a game runs on the
 * left of the screen while the right panel keeps showing the logo, the
 * progress and the time left. O goes back (game -> picker -> waiting page).
 * When the wait ends the game just closes with the page.
 *
 * Everything is laid out on a 1920x1080 grid and scaled to the screen.
 */

#include "fbui_sound.h"

/* ---- input ---------------------------------------------------------------- */

enum { K_L, K_R, K_U, K_D, K_X, K_O, K_TRI, K_SQ, NK };
static int kheld[NK], kpr[NK];
static int g_sx[16], g_sy[16];

static void gkey(int k, int v)
{
	if (k < 0)
		return;
	if (v == 1 || (v == 2 && k <= K_D))
		kpr[k] = 1;
	kheld[k] = v != 0;
}

static int gmap(int code)
{
	switch (code) {
	case KEY_LEFT: case BTN_DPAD_LEFT: case KEY_A: return K_L;
	case KEY_RIGHT: case BTN_DPAD_RIGHT: case KEY_D: return K_R;
	case KEY_UP: case BTN_DPAD_UP: case KEY_W: return K_U;
	case KEY_DOWN: case BTN_DPAD_DOWN: case KEY_S: return K_D;
	case BTN_SOUTH: case BTN_THUMB: case KEY_ENTER: case KEY_KPENTER: case KEY_SPACE: return K_X;
	case BTN_EAST: case BTN_THUMB2: case KEY_ESC: case KEY_BACKSPACE: return K_O;
	case BTN_NORTH: case BTN_TOP: case KEY_F: return K_TRI;
	case BTN_WEST: case BTN_TRIGGER: case KEY_Q: return K_SQ;
	default: return -1;
	}
}

static void gstick(int *st, int v, int lo, int hi)
{
	int dir = v < 60 ? -1 : v > 195 ? 1 : 0;

	if (dir != *st) {
		if (*st)
			gkey(*st < 0 ? lo : hi, 0);
		if (dir)
			gkey(dir < 0 ? lo : hi, 1);
		*st = dir;
	}
}

/* Reads every pending event; kpr[] = pressed since the last call. */
static void gpoll(void)
{
	static time_t last_scan;
	struct input_event ev;

	memset(kpr, 0, sizeof(kpr));
	if (time(NULL) != last_scan) {
		scan_inputs();
		last_scan = time(NULL);
	}
	for (int i = 0; i < ndevs; i++)
		while (read(devs[i].fd, &ev, sizeof(ev)) == sizeof(ev)) {
			if (ev.type == EV_KEY) {
				gkey(gmap(ev.code), ev.value);
			} else if (ev.type == EV_ABS && ev.code == ABS_HAT0X) {
				gkey(K_L, ev.value < 0);
				gkey(K_R, ev.value > 0);
			} else if (ev.type == EV_ABS && ev.code == ABS_HAT0Y) {
				gkey(K_U, ev.value < 0);
				gkey(K_D, ev.value > 0);
			} else if (ev.type == EV_ABS && devs[i].stick && ev.code == ABS_X) {
				gstick(&g_sx[i], ev.value, K_L, K_R);
			} else if (ev.type == EV_ABS && devs[i].stick && ev.code == ABS_Y) {
				gstick(&g_sy[i], ev.value, K_U, K_D);
			}
		}
}

/* ---- drawing on the 1920x1080 grid ------------------------------------------ */

static float GS = 1;		/* grid -> screen scale */
static int GOX, GOY;		/* screen offset of the grid */
static float BX, BY;		/* origin of what is being drawn (game box or 0) */

static inline int gx_(float v) { return GOX + (int)lrintf((BX + v) * GS); }
static inline int gy_(float v) { return GOY + (int)lrintf((BY + v) * GS); }
static inline float fx_(float v) { return GOX + (BX + v) * GS; }
static inline float fy_(float v) { return GOY + (BY + v) * GS; }

/* Additive light (glows, sparks). */
static void gadd(int x, int y, uint32_t c, float a)
{
	if (x < 0 || y < 0 || x >= W || y >= H || a <= 0)
		return;
	uint32_t d = bb[(size_t)y * W + x];
	unsigned r = (d >> 16 & 255) + (unsigned)((c >> 16 & 255) * a);
	unsigned g = (d >> 8 & 255) + (unsigned)((c >> 8 & 255) * a);
	unsigned b = (d & 255) + (unsigned)((c & 255) * a);

	bb[(size_t)y * W + x] = (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}

static void R(float x, float y, float w, float h, uint32_t c)
{
	int x0 = gx_(x), y0 = gy_(y), x1 = gx_(x + w), y1 = gy_(y + h);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > W) x1 = W;
	if (y1 > H) y1 = H;
	for (int yy = y0; yy < y1; yy++)
		for (int xx = x0; xx < x1; xx++)
			bb[(size_t)yy * W + xx] = c;
}

static void RA(float x, float y, float w, float h, uint32_t c, float a)
{
	int x0 = gx_(x), y0 = gy_(y), x1 = gx_(x + w), y1 = gy_(y + h);

	for (int yy = y0; yy < y1; yy++)
		for (int xx = x0; xx < x1; xx++)
			blend(xx, yy, c, a);
}

/*
 * Rounded rectangle, vertical gradient c0 (top) -> c1 (bottom), opacity a:
 * straight fill inside, anti-aliased corners.
 */
static void RRX(float x, float y, float w, float h, float r, uint32_t c0, uint32_t c1, float a)
{
	int x0 = gx_(x), y0 = gy_(y), x1 = gx_(x + w), y1 = gy_(y + h);
	float rr = r * GS;

	if (x1 <= x0 || y1 <= y0)
		return;
	if (rr > (x1 - x0) / 2.0f) rr = (x1 - x0) / 2.0f;
	if (rr > (y1 - y0) / 2.0f) rr = (y1 - y0) / 2.0f;
	int ri = (int)ceilf(rr);

	for (int yy = y0 < 0 ? 0 : y0; yy < y1 && yy < H; yy++) {
		uint32_t c = c0 == c1 ? c0 : mix(c0, c1, (yy - y0 + 0.5f) / (y1 - y0));

		for (int xx = x0 < 0 ? 0 : x0; xx < x1 && xx < W; xx++) {
			if ((xx >= x0 + ri && xx < x1 - ri) || (yy >= y0 + ri && yy < y1 - ri)) {
				if (a >= 1)
					bb[(size_t)yy * W + xx] = c;
				else
					blend(xx, yy, c, a);
				continue;
			}
			float cx = xx < x0 + ri ? x0 + rr : x1 - rr;
			float cy = yy < y0 + ri ? y0 + rr : y1 - rr;
			float d = hypotf(xx + 0.5f - cx, yy + 0.5f - cy);

			blend(xx, yy, c, clampf(rr + 0.5f - d) * a);
		}
	}
}

static void RR(float x, float y, float w, float h, float r, uint32_t c)
{
	RRX(x, y, w, h, r, c, c, 1);
}

static void CIRCA(float cx, float cy, float r, uint32_t c, float a)
{
	float sx = fx_(cx), sy = fy_(cy), sr = r * GS;

	for (int yy = (int)(sy - sr - 1); yy <= (int)(sy + sr + 1); yy++)
		for (int xx = (int)(sx - sr - 1); xx <= (int)(sx + sr + 1); xx++)
			blend(xx, yy, c, clampf(sr + 0.5f - hypotf(xx + 0.5f - sx, yy + 0.5f - sy)) * a);
}

static void CIRC(float cx, float cy, float r, uint32_t c)
{
	CIRCA(cx, cy, r, c, 1);
}

static void RINGA(float cx, float cy, float r, float th, uint32_t c, float a)
{
	float sx = fx_(cx), sy = fy_(cy), sr = r * GS, st = th * GS / 2;

	for (int yy = (int)(sy - sr - st - 1); yy <= (int)(sy + sr + st + 1); yy++)
		for (int xx = (int)(sx - sr - st - 1); xx <= (int)(sx + sr + st + 1); xx++)
			blend(xx, yy, c, clampf(st + 0.5f - fabsf(hypotf(xx + 0.5f - sx, yy + 0.5f - sy) - sr)) * a);
}

static void RING(float cx, float cy, float r, float th, uint32_t c)
{
	RINGA(cx, cy, r, th, c, 1);
}

static void LINEA(float ax, float ay, float bx, float by, float th, uint32_t c, float a)
{
	float x0 = fx_(ax), y0 = fy_(ay), x1 = fx_(bx), y1 = fy_(by), t = th * GS / 2;
	float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;

	for (int yy = (int)(fminf(y0, y1) - t - 1); yy <= (int)(fmaxf(y0, y1) + t + 1); yy++)
		for (int xx = (int)(fminf(x0, x1) - t - 1); xx <= (int)(fmaxf(x0, x1) + t + 1); xx++) {
			float px = xx + 0.5f - x0, py = yy + 0.5f - y0;
			float k = l2 > 0 ? clampf((px * dx + py * dy) / l2) : 0;

			blend(xx, yy, c, clampf(t + 0.5f - hypotf(px - k * dx, py - k * dy)) * a);
		}
}

static void LINE(float ax, float ay, float bx, float by, float th, uint32_t c)
{
	LINEA(ax, ay, bx, by, th, c, 1);
}

/* Soft round light, brightest in the middle (additive). */
static void GLW(float cx, float cy, float r, uint32_t c, float a)
{
	float sx = fx_(cx), sy = fy_(cy), sr = r * GS;

	if (sr < 1 || a <= 0)
		return;
	for (int yy = (int)(sy - sr); yy <= (int)(sy + sr); yy++) {
		if (yy < 0 || yy >= H)
			continue;
		for (int xx = (int)(sx - sr); xx <= (int)(sx + sr); xx++) {
			float d = hypotf(xx + 0.5f - sx, yy + 0.5f - sy) / sr;

			if (d < 1)
				gadd(xx, yy, c, a * (1 - d) * (1 - d));
		}
	}
}

/* Filled polygon (n points, x/y pairs on the grid), no anti-aliasing. */
static void FILLPOLY(const float *p, int n, uint32_t c, float a)
{
	float xs[64], ys[64], ymin = 1e9f, ymax = -1e9f;

	if (n > 64)
		n = 64;
	for (int i = 0; i < n; i++) {
		xs[i] = fx_(p[2 * i]);
		ys[i] = fy_(p[2 * i + 1]);
		ymin = fminf(ymin, ys[i]);
		ymax = fmaxf(ymax, ys[i]);
	}
	for (int yy = (int)ymin; yy <= (int)ymax; yy++) {
		float yc = yy + 0.5f, cut[64];
		int m = 0;

		if (yy < 0 || yy >= H)
			continue;
		for (int i = 0, j = n - 1; i < n; j = i++)
			if ((ys[i] <= yc && ys[j] > yc) || (ys[j] <= yc && ys[i] > yc))
				cut[m++] = xs[i] + (yc - ys[i]) * (xs[j] - xs[i]) / (ys[j] - ys[i]);
		for (int i = 1; i < m; i++)
			for (int k = i; k > 0 && cut[k] < cut[k - 1]; k--) {
				float t = cut[k];

				cut[k] = cut[k - 1];
				cut[k - 1] = t;
			}
		for (int i = 0; i + 1 < m; i += 2)
			for (int xx = (int)ceilf(cut[i] - 0.5f); xx < (int)ceilf(cut[i + 1] - 0.5f); xx++)
				if (a >= 1 && xx >= 0 && xx < W)
					bb[(size_t)yy * W + xx] = c;
				else
					blend(xx, yy, c, a);
	}
}

/* Outline of a polygon with round joints. */
static void POLYLINE(const float *p, int n, float th, uint32_t c, float a)
{
	for (int i = 0, j = n - 1; i < n; j = i++)
		LINEA(p[2 * j], p[2 * j + 1], p[2 * i], p[2 * i + 1], th, c, a);
}

/* Text: x < 0 centres it on the box (or the screen when BX = BY = 0). */
static float box_w = 1920;

static void T(const struct font *f, float x, float y, const char *s, uint32_t c)
{
	if (x < 0)
		text(f, gx_(box_w / 2) - text_w(f, s) / 2, gy_(y), s, c);
	else
		text(f, gx_(x), gy_(y), s, c);
}

static void TC(const struct font *f, float cx, float y, const char *s, uint32_t c)
{
	text(f, gx_(cx) - text_w(f, s) / 2, gy_(y), s, c);
}

static void TR(const struct font *f, float rx, float y, const char *s, uint32_t c)
{
	text(f, gx_(rx) - text_w(f, s), gy_(y), s, c);
}

/* Word-wrapped, centred on cx, at most maxw wide; returns the next line's y. */
static float TWRAP(const struct font *f, float cx, float y, float maxw, const char *s, uint32_t c)
{
	char line[256], word[128];
	int n = 0;

	line[0] = 0;
	while (*s) {
		int k = 0;

		while (*s == ' ')
			s++;
		while (*s && *s != ' ' && k < 127)
			word[k++] = *s++;
		word[k] = 0;
		if (!k)
			break;
		char tryl[256];

		snprintf(tryl, sizeof(tryl), "%s%s%s", line, n ? " " : "", word);
		if (n && text_w(f, tryl) > maxw * GS) {
			TC(f, cx, y, line, c);
			y += f->height / GS + 4;
			snprintf(line, sizeof(line), "%s", word);
		} else {
			snprintf(line, sizeof(line), "%s", tryl);
		}
		n++;
	}
	if (line[0]) {
		TC(f, cx, y, line, c);
		y += f->height / GS + 4;
	}
	return y;
}

static int irand(int n)
{
	return n > 0 ? (int)(frand() * n) % n : 0;
}

static float ease(float t)
{
	t = clampf(t);
	return t * t * (3 - 2 * t);
}

/* Draws a small pixel-art picture: rows of '.' (empty) and other chars. */
static void PIX(const char *const *rows, int nr, float x, float y, float px, uint32_t c)
{
	for (int r = 0; r < nr; r++)
		for (int k = 0; rows[r][k]; k++)
			if (rows[r][k] != '.')
				R(x + k * px, y + r * px, px, px, c);
}

/* ---- layout --------------------------------------------------------------- */

#define GBX 45			/* game box */
#define GBY 45
#define GBW 1320
#define GBH 990
#define PCX 1642		/* side panel centre */
#define PW  420

static const char *g_label = "";
static int g_mode;		/* 0 waiting page, 1 picker, 2 playing */
static int g_sel, g_game;
static int g_over;		/* game over shown */
static int g_score;
static const char *g_msg;	/* game over text (NULL: "Game over") */
static double g_t0;
static int g_pm0 = -1;
static float g_shake;		/* screen shake, in grid pixels */
static float g_time;		/* seconds since the game started */

static void g_origin(float x, float y, float w)
{
	BX = x;
	BY = y;
	box_w = w;
}

static void time_left(int pm, char *s, size_t n)
{
	double el = now_s() - g_t0;

	if (g_pm0 < 0 || pm - g_pm0 < 10 || el < 5) {
		snprintf(s, n, "%d%%", pm / 10);
		return;
	}
	int left = (int)(el * (1000 - pm) / (pm - g_pm0));

	if (left < 60)
		snprintf(s, n, "%d%%   less than a minute left", pm / 10);
	else
		snprintf(s, n, "%d%%   about %d min left", pm / 10, (left + 30) / 60);
}

/* The logo, scaled to fit w x h, centred at (cx, cy) on the grid. */
static void small_logo(float cx, float cy, float w, float h)
{
	if (!avatar)
		return;
	float k = fminf(w / aw, h / ah) * GS;
	int ow = (int)(aw * k), oh = (int)(ah * k), x0 = gx_(cx) - ow / 2, y0 = gy_(cy) - oh / 2;

	for (int y = 0; y < oh; y++)
		for (int x = 0; x < ow; x++) {
			const unsigned char *p = avatar + ((size_t)(int)(y / k) * aw + (int)(x / k)) * 4;

			if (p[3])
				blend(x0 + x, y0 + y, (uint32_t)p[0] << 16 | p[1] << 8 | p[2], p[3] / 255.0f);
		}
}

/* Progress ring (pct 0..1) or, with pct < 0, a spinning arc. */
static void panel_ring(float cx, float cy, float r, float pct)
{
	float sx = gx_(cx), sy = gy_(cy), sr = r * GS, th = 3.5f * GS;
	float phase = (float)fmod(now_s() * 0.9, 1.0);

	for (int yy = (int)(sy - sr - th - 2); yy <= (int)(sy + sr + th + 2); yy++)
		for (int xx = (int)(sx - sr - th - 2); xx <= (int)(sx + sr + th + 2); xx++) {
			float dx = xx + 0.5f - sx, dy = yy + 0.5f - sy;
			float d = fabsf(hypotf(dx, dy) - sr);

			if (d > th + 1)
				continue;
			float f = atan2f(dx, -dy) / 6.2831853f, a = clampf(th + 0.5f - d);

			if (f < 0)
				f += 1;
			if (pct >= 0) {
				blend(xx, yy, f <= pct ? mix(0xb829dc, 0x367bf0, f) : TRACK, a);
			} else {
				float q = f - phase;

				q -= floorf(q);
				blend(xx, yy, q < 0.28f ? mix(0xb829dc, 0x367bf0, q / 0.28f) : TRACK, a);
			}
		}
}

/* ---- effects: particles, score pop-ups ------------------------------------- */

#define P_MAX 700
struct part {
	float x, y, vx, vy, life, max, size, grav;
	uint32_t c;
	int glow;
};
static struct part parts[P_MAX];
static int p_n;

static void p_emit(float x, float y, int n, uint32_t c, float sp, float size, float life, float grav, int glow)
{
	for (int k = 0; k < n && p_n < P_MAX; k++) {
		struct part *p = &parts[p_n++];
		float a = frand() * 6.2831853f, v = sp * (0.25f + 0.75f * frand());

		p->x = x;
		p->y = y;
		p->vx = cosf(a) * v;
		p->vy = sinf(a) * v;
		p->life = p->max = life * (0.6f + 0.4f * frand());
		p->size = size * (0.6f + 0.6f * frand());
		p->grav = grav;
		p->c = c;
		p->glow = glow;
	}
}

static void p_update(float dt)
{
	for (int i = 0; i < p_n; i++) {
		struct part *p = &parts[i];

		p->life -= dt;
		if (p->life <= 0) {
			parts[i--] = parts[--p_n];
			continue;
		}
		p->vx *= 1 - 1.2f * dt;
		p->vy = p->vy * (1 - 1.2f * dt) + p->grav * dt;
		p->x += p->vx * dt;
		p->y += p->vy * dt;
	}
}

static void p_draw(void)
{
	for (int i = 0; i < p_n; i++) {
		struct part *p = &parts[i];
		float f = p->life / p->max;

		if (p->glow)
			GLW(p->x, p->y, p->size * 4, p->c, 0.45f * f);
		CIRCA(p->x, p->y, p->size * (0.4f + 0.6f * f), p->c, f < 0.5f ? f * 2 : 1);
	}
}

#define POPS 12
struct pop {
	float x, y, t;
	uint32_t c;
	char s[24];
};
static struct pop pops[POPS];

static void pop_add(float x, float y, uint32_t c, const char *s)
{
	int k = 0;

	for (int i = 0; i < POPS; i++)
		if (pops[i].t > pops[k].t || !pops[i].s[0]) {
			k = i;
			if (!pops[i].s[0])
				break;
		}
	pops[k].x = x;
	pops[k].y = y;
	pops[k].t = 0;
	pops[k].c = c;
	snprintf(pops[k].s, sizeof(pops[k].s), "%s", s);
}

static void pop_update(float dt)
{
	for (int i = 0; i < POPS; i++)
		if (pops[i].s[0]) {
			pops[i].t += dt;
			pops[i].y -= 70 * dt;
			if (pops[i].t > 0.9f)
				pops[i].s[0] = 0;
		}
}

static void pop_draw(void)
{
	for (int i = 0; i < POPS; i++)
		if (pops[i].s[0])
			TC(&font_bold, pops[i].x, pops[i].y, pops[i].s, mix(pops[i].c, BG, ease(pops[i].t / 0.9f)));
}

static void fx_reset(void)
{
	p_n = 0;
	memset(pops, 0, sizeof(pops));
	g_shake = 0;
	g_time = 0;
	g_msg = NULL;
}

/* A field of stars on the box (for the space games' backgrounds). */
static void stars(int n, uint32_t neb1, uint32_t neb2)
{
	GLW(GBW * 0.25f, GBH * 0.3f, 520, neb1, 0.22f);
	GLW(GBW * 0.78f, GBH * 0.72f, 480, neb2, 0.2f);
	for (int i = 0; i < n; i++) {
		float x = 20 + frand() * (GBW - 40), y = 20 + frand() * (GBH - 40), b = frand();

		CIRCA(x, y, 0.8f + b * 1.4f, b > 0.85f ? 0xcfe0ff : WHITE, 0.25f + 0.6f * b * b);
	}
}

/* ---- 1. snake --------------------------------------------------------------- */

#define SN_C 30
#define SN_W 42
#define SN_H 30
#define SN_OX ((GBW - SN_W * SN_C) / 2.0f)
#define SN_OY 50.0f
static int sn_x[SN_W * SN_H], sn_y[SN_W * SN_H], sn_px[SN_W * SN_H], sn_py[SN_W * SN_H];
static int sn_n, sn_dx, sn_dy, sn_ndx, sn_ndy, sn_fx, sn_fy;
static float sn_acc, sn_step, sn_food_t;

static void sn_bg(void)
{
	RRX(SN_OX - 10, SN_OY - 10, SN_W * SN_C + 20, SN_H * SN_C + 20, 16, 0x1f2935, 0x161d26, 1);
	for (int y = 0; y < SN_H; y++)
		for (int x = 0; x < SN_W; x++)
			R(SN_OX + x * SN_C, SN_OY + y * SN_C, SN_C, SN_C, (x + y) & 1 ? 0x0f161d : 0x121a22);
}

static void sn_food(void)
{
	for (int tries = 0; tries < 5000; tries++) {
		int x = irand(SN_W), y = irand(SN_H), hit = 0;

		for (int i = 0; i < sn_n; i++)
			hit |= sn_x[i] == x && sn_y[i] == y;
		if (!hit) {
			sn_fx = x;
			sn_fy = y;
			sn_food_t = 0;
			return;
		}
	}
}

static void sn_start(void)
{
	sn_n = 4;
	for (int i = 0; i < sn_n; i++) {
		sn_x[i] = sn_px[i] = 10 - i;
		sn_y[i] = sn_py[i] = SN_H / 2;
	}
	sn_dx = sn_ndx = 1;
	sn_dy = sn_ndy = 0;
	sn_step = 0.12f;
	sn_acc = 0;
	sn_food();
}

static float sn_cx(int x) { return SN_OX + x * SN_C + SN_C / 2.0f; }
static float sn_cy(int y) { return SN_OY + y * SN_C + SN_C / 2.0f; }

static void sn_die(void)
{
	g_over = 1;
	g_shake = 14;
	for (int i = 0; i < sn_n; i += 2)
		p_emit(sn_cx(sn_x[i]), sn_cy(sn_y[i]), 3, i ? 0x5dcaa5 : 0x9fe1cb, 240, 5, 0.9f, 0, 0);
}

static void sn_update(float dt)
{
	sn_food_t += dt;
	if (kpr[K_L] && sn_dx == 0) { sn_ndx = -1; sn_ndy = 0; }
	if (kpr[K_R] && sn_dx == 0) { sn_ndx = 1; sn_ndy = 0; }
	if (kpr[K_U] && sn_dy == 0) { sn_ndx = 0; sn_ndy = -1; }
	if (kpr[K_D] && sn_dy == 0) { sn_ndx = 0; sn_ndy = 1; }
	for (sn_acc += dt; sn_acc >= sn_step; sn_acc -= sn_step) {
		sn_dx = sn_ndx;
		sn_dy = sn_ndy;
		int nx = sn_x[0] + sn_dx, ny = sn_y[0] + sn_dy, grow = nx == sn_fx && ny == sn_fy;

		if (nx < 0 || ny < 0 || nx >= SN_W || ny >= SN_H) {
			sn_die();
			return;
		}
		for (int i = 0; i < sn_n - !grow; i++)
			if (sn_x[i] == nx && sn_y[i] == ny) {
				sn_die();
				return;
			}
		memcpy(sn_px, sn_x, sizeof(int) * sn_n);
		memcpy(sn_py, sn_y, sizeof(int) * sn_n);
		if (grow && sn_n < SN_W * SN_H)
			sn_n++;
		for (int i = sn_n - 1; i > 0; i--) {
			sn_x[i] = sn_x[i - 1];
			sn_y[i] = sn_y[i - 1];
		}
		sn_x[0] = nx;
		sn_y[0] = ny;
		if (grow) {
			sn_px[sn_n - 1] = sn_x[sn_n - 1];
			sn_py[sn_n - 1] = sn_y[sn_n - 1];
			g_score += 10;
			tone(W_SQUARE, 520, 1040, 0.08f, 0.35f, 0);
			tone(W_TRI, 1040, 1300, 0.06f, 0.35f, 0.06f);
			p_emit(sn_cx(nx), sn_cy(ny), 22, 0xe24b4a, 300, 4, 0.6f, 0, 1);
			p_emit(sn_cx(nx), sn_cy(ny), 10, 0x9fe1cb, 220, 3, 0.5f, 0, 0);
			pop_add(sn_cx(nx), sn_cy(ny) - 40, 0xfac775, "+10");
			sn_food();
			if (sn_step > 0.06f)
				sn_step -= 0.002f;
		}
	}
}

static void sn_apple(float cx, float cy, float k)
{
	GLW(cx, cy, 46 * k, 0xe24b4a, 0.22f + 0.08f * sinf(g_time * 5));
	CIRC(cx - 4 * k, cy + 1 * k, 10.5f * k, 0xc93534);
	CIRC(cx + 4 * k, cy + 1 * k, 10.5f * k, 0xd94140);
	CIRCA(cx + 5 * k, cy + 4 * k, 6 * k, 0x8f1f1f, 0.35f);
	CIRCA(cx - 5 * k, cy - 3 * k, 3.6f * k, WHITE, 0.55f);
	LINE(cx, cy - 8 * k, cx + 2 * k, cy - 15 * k, 2.6f * k, 0x6b4423);
	CIRC(cx + 6 * k, cy - 13 * k, 3.6f * k, 0x5dcaa5);
	CIRC(cx + 9 * k, cy - 14 * k, 2.6f * k, 0x5dcaa5);
}

static void sn_draw(void)
{
	float f = g_over ? 1 : sn_acc / sn_step, hx = 0, hy = 0, lx = 0, ly = 0;
	float k = sn_food_t < 0.25f ? ease(sn_food_t / 0.25f) : 1;

	sn_apple(sn_cx(sn_fx), sn_cy(sn_fy), k);
	for (int i = sn_n - 1; i >= 0; i--) {
		float x = sn_cx(sn_px[i]) + (sn_cx(sn_x[i]) - sn_cx(sn_px[i])) * f;
		float y = sn_cy(sn_py[i]) + (sn_cy(sn_y[i]) - sn_cy(sn_py[i])) * f;
		float t = sn_n > 1 ? (float)i / (sn_n - 1) : 0, th = 25 - 9 * t;
		uint32_t c = mix(0x6fdcb5, 0x1f7a5e, t);

		if (i < sn_n - 1) {
			LINE(lx, ly, x, y, th, c);
			LINEA(lx, ly - th * 0.22f, x, y - th * 0.22f, th * 0.28f, WHITE, 0.16f);
		} else {
			CIRC(x, y, th / 2, c);
		}
		lx = x;
		ly = y;
		if (!i) {
			hx = x;
			hy = y;
		}
	}
	/* the head: bigger, with eyes looking ahead and a flicking tongue */
	float dx = (float)sn_dx, dy = (float)sn_dy, px = -dy, py = dx;

	CIRC(hx, hy, 15, 0x8fe8c6);
	CIRCA(hx - 4, hy - 5, 6, WHITE, 0.25f);
	if (!g_over && fmodf(g_time, 1.6f) < 0.25f) {
		LINE(hx + dx * 14, hy + dy * 14, hx + dx * 24, hy + dy * 24, 2.5f, 0xe24b4a);
		LINE(hx + dx * 24, hy + dy * 24, hx + dx * 28 + px * 4, hy + dy * 28 + py * 4, 2, 0xe24b4a);
		LINE(hx + dx * 24, hy + dy * 24, hx + dx * 28 - px * 4, hy + dy * 28 - py * 4, 2, 0xe24b4a);
	}
	for (int s = -1; s <= 1; s += 2) {
		float ex = hx + dx * 5 + px * 7 * s, ey = hy + dy * 5 + py * 7 * s;

		CIRC(ex, ey, 5, WHITE);
		if (g_over) {
			LINE(ex - 3, ey - 3, ex + 3, ey + 3, 2, 0x10151c);
			LINE(ex - 3, ey + 3, ex + 3, ey - 3, 2, 0x10151c);
		} else {
			CIRC(ex + dx * 2, ey + dy * 2, 2.6f, 0x10151c);
		}
	}
	if (!g_over && g_time < 4)
		T(&font_small, -1, GBH - 42, "D-pad to steer, eat the apples", GREY);
}

/* ---- 2. brick breaker ------------------------------------------------------- */

#define BK_C 10
#define BK_R 6
#define BK_TRAIL 10
static int bk_hp[BK_R][BK_C], bk_max[BK_R][BK_C], bk_left, bk_lives, bk_stuck, bk_wave_n;
static float bk_px, bk_bx, bk_by, bk_vx, bk_vy, bk_sp, bk_pw, bk_wide, bk_flash;
static float bk_tx[BK_TRAIL], bk_ty[BK_TRAIL];
static int bk_pu;
static float bk_pux, bk_puy;
#define BK_BW ((GBW - 80) / (float)BK_C)
#define BK_BH 34
#define BK_TOP 110
#define BK_PY 920

static void bk_bg(void)
{
	for (float x = 60; x < GBW; x += 60)
		R(x, 20, 1.5f, GBH - 40, 0x111821);
	for (float y = 60; y < GBH; y += 60)
		R(20, y, GBW - 40, 1.5f, 0x111821);
}

static void bk_wave(void)
{
	bk_wave_n++;
	bk_left = 0;
	for (int r = 0; r < BK_R; r++)
		for (int c = 0; c < BK_C; c++) {
			bk_hp[r][c] = bk_max[r][c] = (r == 0 || (bk_wave_n > 1 && r == 1)) ? 2 : 1;
			bk_left++;
		}
}

static void bk_serve(void)
{
	bk_stuck = 1;
	bk_sp = bk_sp > 0 ? bk_sp : 640;
}

static void bk_start(void)
{
	bk_lives = 3;
	bk_pw = 200;
	bk_px = GBW / 2.0f - bk_pw / 2;
	bk_sp = 640;
	bk_wave_n = 0;
	bk_wide = 0;
	bk_pu = 0;
	bk_wave();
	bk_serve();
}

static uint32_t bk_col(int r)
{
	return mix(0xe6ebf1, 0x5c6672, r / (float)(BK_R - 1));
}

static int bk_hit(float x, float y)
{
	int c = (int)floorf((x - 40) / BK_BW), r = (int)floorf((y - BK_TOP) / (BK_BH + 10));

	if (c < 0 || c >= BK_C || r < 0 || r >= BK_R || !bk_hp[r][c])
		return 0;
	if (y - BK_TOP - r * (BK_BH + 10) > BK_BH)
		return 0;
	float cx = 40 + c * BK_BW + BK_BW / 2, cy = BK_TOP + r * (BK_BH + 10) + BK_BH / 2;

	if (--bk_hp[r][c]) {
		tone(W_TRI, 1900, 1700, 0.05f, 0.45f, 0);
		tone(W_SINE, 2850, 2850, 0.12f, 0.2f, 0);
		p_emit(x, y, 8, 0xc9d1d9, 200, 2.5f, 0.35f, 0, 1);
		return 1;
	}
	bk_left--;
	g_score += 10 * (BK_R - r);
	sfx_blip(420 + 90 * (BK_R - r), 0.4f);
	p_emit(cx, cy, 16, bk_col(r), 260, 5, 0.8f, 900, 0);
	p_emit(cx, cy, 6, WHITE, 200, 2.5f, 0.4f, 0, 1);
	char s[16];

	snprintf(s, sizeof(s), "+%d", 10 * (BK_R - r));
	pop_add(cx, cy - 30, 0xd6dde6, s);
	if (!bk_pu && frand() < 0.1f) {
		bk_pu = 1;
		bk_pux = cx;
		bk_puy = cy;
	}
	return 1;
}

static void bk_update(float dt)
{
	const float br = 11;

	bk_flash = fmaxf(0, bk_flash - dt * 4);
	if (bk_wide > 0 && (bk_wide -= dt) <= 0)
		bk_wide = 0;
	float want = bk_wide > 0 ? 300 : 200;

	if (bk_pw != want) {
		float c = bk_px + bk_pw / 2;

		bk_pw += (want > bk_pw ? 1 : -1) * fminf(fabsf(want - bk_pw), 600 * dt);
		bk_px = c - bk_pw / 2;
	}
	bk_px += ((kheld[K_R] ? 1 : 0) - (kheld[K_L] ? 1 : 0)) * 1100 * dt;
	bk_px = fmaxf(20, fminf(GBW - 20 - bk_pw, bk_px));
	if (bk_pu) {
		bk_puy += 260 * dt;
		if (bk_puy > BK_PY - 12 && bk_puy < BK_PY + 24 && bk_pux > bk_px - 30 && bk_pux < bk_px + bk_pw + 30) {
			bk_pu = 0;
			bk_wide = 12;
			{
				static const float f[] = { 392, 523.3f, 659.3f, 784 };

				notes(W_TRI, f, 4, 0.06f, 0.1f, 0.45f);
			}
			pop_add(bk_pux, BK_PY - 60, 0x85b7eb, "Wide paddle");
			p_emit(bk_pux, BK_PY, 20, 0x85b7eb, 260, 3, 0.6f, 0, 1);
		} else if (bk_puy > GBH) {
			bk_pu = 0;
		}
	}
	if (bk_stuck) {
		bk_bx = bk_px + bk_pw / 2;
		bk_by = BK_PY - br - 1;
		for (int i = 0; i < BK_TRAIL; i++) {
			bk_tx[i] = bk_bx;
			bk_ty[i] = bk_by;
		}
		if (kpr[K_X] || kpr[K_U]) {
			float a = -1.0f + frand() * 0.5f;

			bk_stuck = 0;
			bk_vx = bk_sp * sinf(a < -0.75f ? a + 1.5f : a);
			bk_vy = -sqrtf(bk_sp * bk_sp - bk_vx * bk_vx);
		}
		return;
	}
	for (int sub = 0; sub < 4; sub++) {
		float d = dt / 4;

		bk_bx += bk_vx * d;
		if (bk_bx < 20 + br || bk_bx > GBW - 20 - br) {
			bk_vx = -bk_vx;
			bk_bx = fmaxf(20 + br, fminf(GBW - 20 - br, bk_bx));
		}
		if (bk_hit(bk_bx + (bk_vx > 0 ? br : -br), bk_by))
			bk_vx = -bk_vx;
		bk_by += bk_vy * d;
		if (bk_by < 30 + br)
			bk_vy = fabsf(bk_vy);
		if (bk_hit(bk_bx, bk_by + (bk_vy > 0 ? br : -br)))
			bk_vy = -bk_vy;
		if (bk_vy > 0 && bk_by + br >= BK_PY && bk_by + br <= BK_PY + 24 &&
		    bk_bx >= bk_px - br && bk_bx <= bk_px + bk_pw + br) {
			float k = (bk_bx - (bk_px + bk_pw / 2)) / (bk_pw / 2 + br);	/* -1..1 */

			bk_sp = fminf(bk_sp + 12, 1150);
			bk_vx = bk_sp * sinf(k * 1.05f);
			bk_vy = -bk_sp * cosf(k * 1.05f);
			bk_flash = 1;
			sfx_blip(260, 0.45f);
			p_emit(bk_bx, BK_PY, 6, WHITE, 180, 2, 0.3f, 0, 1);
		}
		if (bk_by > GBH) {
			g_shake = 12;
			if (bk_lives > 1)
				tone(W_SAW, 330, 70, 0.45f, 0.35f, 0);
			if (--bk_lives <= 0) {
				g_over = 1;
				return;
			}
			bk_serve();
			return;
		}
	}
	for (int i = BK_TRAIL - 1; i > 0; i--) {
		bk_tx[i] = bk_tx[i - 1];
		bk_ty[i] = bk_ty[i - 1];
	}
	bk_tx[0] = bk_bx;
	bk_ty[0] = bk_by;
	if (!bk_left) {
		bk_sp = fminf(bk_sp + 60, 1150);
		pop_add(GBW / 2.0f, 500, WHITE, "Next wave");
		sfx_chime(659.3f);
		bk_wave();
		bk_serve();
	}
}

static void bk_brick(float x, float y, float w, float h, uint32_t col, int hp, int max)
{
	RRX(x + 2, y + 5, w, h, 7, 0x05070a, 0x05070a, 0.55f);
	if (max > 1)
		col = mix(col, 0x3a414c, 0.35f);
	RRX(x, y, w, h, 7, mix(col, WHITE, 0.28f), mix(col, 0x0d1117, 0.3f), 1);
	RRX(x + 6, y + 3, w - 12, 5, 2.5f, WHITE, WHITE, 0.3f);
	if (max > 1) {
		CIRCA(x + 10, y + h / 2, 3, 0x0d1117, 0.5f);
		CIRCA(x + w - 10, y + h / 2, 3, 0x0d1117, 0.5f);
		if (hp == 1) {
			LINEA(x + w * 0.35f, y + 4, x + w * 0.48f, y + h * 0.55f, 2, 0x0d1117, 0.8f);
			LINEA(x + w * 0.48f, y + h * 0.55f, x + w * 0.42f, y + h - 4, 2, 0x0d1117, 0.8f);
			LINEA(x + w * 0.48f, y + h * 0.55f, x + w * 0.62f, y + h * 0.7f, 2, 0x0d1117, 0.8f);
		}
	}
}

static void bk_draw(void)
{
	for (int r = 0; r < BK_R; r++)
		for (int c = 0; c < BK_C; c++)
			if (bk_hp[r][c])
				bk_brick(40 + c * BK_BW + 4, BK_TOP + r * (BK_BH + 10), BK_BW - 8, BK_BH,
					 bk_col(r), bk_hp[r][c], bk_max[r][c]);
	if (bk_pu) {
		GLW(bk_pux, bk_puy, 50, 0x85b7eb, 0.3f);
		RRX(bk_pux - 34, bk_puy - 14, 68, 28, 14, 0xdbe7f7, 0x6f8fb8, 1);
		TC(&font_small, bk_pux, bk_puy - 13, "W", 0x0d1117);
	}
	/* paddle */
	GLW(bk_px + bk_pw / 2, BK_PY + 10, bk_pw * 0.7f, 0xc9d1d9, 0.1f + 0.25f * bk_flash);
	RRX(bk_px, BK_PY, bk_pw, 22, 11, 0xffffff, 0x7d8794, 1);
	RRX(bk_px, BK_PY, 26, 22, 11, 0x8b949e, 0x4a5260, 1);
	RRX(bk_px + bk_pw - 26, BK_PY, 26, 22, 11, 0x8b949e, 0x4a5260, 1);
	RRX(bk_px + 30, BK_PY + 3, bk_pw - 60, 4, 2, WHITE, WHITE, 0.6f);
	if (bk_wide > 0 && bk_wide < 3 && fmodf(g_time, 0.3f) < 0.15f)
		RRX(bk_px, BK_PY, bk_pw, 22, 11, 0x85b7eb, 0x85b7eb, 0.4f);
	/* ball with its trail */
	if (!bk_stuck)
		for (int i = BK_TRAIL - 1; i > 0; i--)
			CIRCA(bk_tx[i], bk_ty[i], 10 - i * 0.7f, 0xc9d1d9, 0.28f * (1 - i / (float)BK_TRAIL));
	GLW(bk_bx, bk_by, 46, WHITE, 0.28f);
	CIRC(bk_bx, bk_by, 11, WHITE);
	CIRCA(bk_bx - 3, bk_by - 3, 4, 0xffffff, 0.9f);
	CIRCA(bk_bx + 3, bk_by + 4, 6, 0x8b949e, 0.35f);
	for (int i = 0; i < bk_lives; i++)
		CIRC(GBW - 50 - i * 30, 42, 9, 0xc9d1d9);
	{
		char s[24];

		snprintf(s, sizeof(s), "Wave %d", bk_wave_n);
		T(&font_small, 40, 28, s, GREY);
	}
	if (bk_stuck && !g_over)
		T(&font_small, -1, 700, "X to launch,  Left / Right to move", GREY);
}

/* ---- 3. chess ------------------------------------------------------------------ */

/*
 * You play White against the PS4. Squares 0..63, row 0 = rank 8 (top).
 * Pieces: 1 pawn, 2 knight, 3 bishop, 4 rook, 5 queen, 6 king; +8 = Black.
 */
typedef struct {
	signed char b[64];
	signed char side, castle, ep;	/* castle: 1 K, 2 Q (White), 4 k, 8 q */
} CPos;
typedef struct {
	unsigned char f, t, pr, fl;	/* fl: 1 en passant, 2 castle, 4 double step */
} CMove;

static const int c_val[7] = { 0, 100, 320, 330, 500, 900, 0 };
static const signed char c_pst[7][64] = {
	{ 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0, 50, 50, 50, 50, 50, 50, 50, 50, 10, 10, 20, 30, 30, 20, 10, 10,
	  5, 5, 10, 25, 25, 10, 5, 5, 0, 0, 0, 20, 20, 0, 0, 0, 5, -5, -10, 0, 0, -10, -5, 5,
	  5, 10, 10, -20, -20, 10, 10, 5, 0, 0, 0, 0, 0, 0, 0, 0 },
	{ -50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0, 0, 0, 0, -20, -40,
	  -30, 0, 10, 15, 15, 10, 0, -30, -30, 5, 15, 20, 20, 15, 5, -30,
	  -30, 0, 15, 20, 20, 15, 0, -30, -30, 5, 10, 15, 15, 10, 5, -30,
	  -40, -20, 0, 5, 5, 0, -20, -40, -50, -40, -30, -30, -30, -30, -40, -50 },
	{ -20, -10, -10, -10, -10, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10,
	  -10, 0, 5, 10, 10, 5, 0, -10, -10, 5, 5, 10, 10, 5, 5, -10,
	  -10, 0, 10, 10, 10, 10, 0, -10, -10, 10, 10, 10, 10, 10, 10, -10,
	  -10, 5, 0, 0, 0, 0, 5, -10, -20, -10, -10, -10, -10, -10, -10, -20 },
	{ 0, 0, 0, 0, 0, 0, 0, 0, 5, 10, 10, 10, 10, 10, 10, 5, -5, 0, 0, 0, 0, 0, 0, -5,
	  -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5,
	  -5, 0, 0, 0, 0, 0, 0, -5, 0, 0, 0, 5, 5, 0, 0, 0 },
	{ -20, -10, -10, -5, -5, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10,
	  -10, 0, 5, 5, 5, 5, 0, -10, -5, 0, 5, 5, 5, 5, 0, -5, 0, 0, 5, 5, 5, 5, 0, -5,
	  -10, 5, 5, 5, 5, 5, 0, -10, -10, 0, 5, 0, 0, 0, 0, -10, -20, -10, -10, -5, -5, -10, -10, -20 },
	{ -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30,
	  -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30,
	  -20, -30, -30, -40, -40, -30, -30, -20, -10, -20, -20, -20, -20, -20, -20, -10,
	  20, 20, 0, 0, 0, 0, 20, 20, 20, 30, 10, 0, 0, 10, 30, 20 },
};

static int c_on(int r, int f) { return r >= 0 && r < 8 && f >= 0 && f < 8; }

/* Is square sq attacked by side `by`? */
static int c_att(const CPos *p, int sq, int by)
{
	static const int kn[8][2] = { {1,2},{2,1},{-1,2},{-2,1},{1,-2},{2,-1},{-1,-2},{-2,-1} };
	static const int dg[4][2] = { {1,1},{1,-1},{-1,1},{-1,-1} }, og[4][2] = { {1,0},{-1,0},{0,1},{0,-1} };
	int r = sq >> 3, f = sq & 7, o = by << 3, pr = by ? r - 1 : r + 1;

	for (int d = -1; d <= 1; d += 2)
		if (c_on(pr, f + d) && p->b[pr * 8 + f + d] == (o | 1))
			return 1;
	for (int i = 0; i < 8; i++) {
		int r2 = r + kn[i][0], f2 = f + kn[i][1];

		if (c_on(r2, f2) && p->b[r2 * 8 + f2] == (o | 2))
			return 1;
	}
	for (int dr = -1; dr <= 1; dr++)
		for (int df = -1; df <= 1; df++)
			if ((dr || df) && c_on(r + dr, f + df) && p->b[(r + dr) * 8 + f + df] == (o | 6))
				return 1;
	for (int i = 0; i < 4; i++) {
		for (int r2 = r + dg[i][0], f2 = f + dg[i][1]; c_on(r2, f2); r2 += dg[i][0], f2 += dg[i][1]) {
			int q = p->b[r2 * 8 + f2];

			if (q) {
				if (q == (o | 3) || q == (o | 5))
					return 1;
				break;
			}
		}
		for (int r2 = r + og[i][0], f2 = f + og[i][1]; c_on(r2, f2); r2 += og[i][0], f2 += og[i][1]) {
			int q = p->b[r2 * 8 + f2];

			if (q) {
				if (q == (o | 4) || q == (o | 5))
					return 1;
				break;
			}
		}
	}
	return 0;
}

static int c_king(const CPos *p, int side)
{
	for (int i = 0; i < 64; i++)
		if (p->b[i] == ((side << 3) | 6))
			return i;
	return 0;
}

static int c_check(const CPos *p, int side)
{
	return c_att(p, c_king(p, side), side ^ 1);
}

static int c_add(CMove *m, int n, int f, int t, int pr, int fl)
{
	m[n].f = (unsigned char)f;
	m[n].t = (unsigned char)t;
	m[n].pr = (unsigned char)pr;
	m[n].fl = (unsigned char)fl;
	return n + 1;
}

/* Pseudo-legal moves (only captures and promotions when caps). */
static int c_gen(const CPos *p, CMove *m, int caps)
{
	static const int kn[8][2] = { {1,2},{2,1},{-1,2},{-2,1},{1,-2},{2,-1},{-1,-2},{-2,-1} };
	static const int dir[8][2] = { {1,1},{1,-1},{-1,1},{-1,-1},{1,0},{-1,0},{0,1},{0,-1} };
	int n = 0, s = p->side;

	for (int sq = 0; sq < 64; sq++) {
		int pc = p->b[sq];

		if (!pc || (pc >> 3) != s)
			continue;
		int t = pc & 7, r = sq >> 3, f = sq & 7;

		if (t == 1) {
			int d = s ? 1 : -1, r2 = r + d, last = s ? 7 : 0, home = s ? 1 : 6;

			if (!c_on(r2, f))
				continue;
			int to = r2 * 8 + f;

			if (!p->b[to] && (!caps || r2 == last)) {
				n = c_add(m, n, sq, to, r2 == last ? 5 : 0, 0);
				if (!caps && r == home && !p->b[to + d * 8])
					n = c_add(m, n, sq, to + d * 8, 0, 4);
			}
			for (int df = -1; df <= 1; df += 2) {
				if (!c_on(r2, f + df))
					continue;
				to = r2 * 8 + f + df;
				if (p->b[to] && (p->b[to] >> 3) != s)
					n = c_add(m, n, sq, to, r2 == last ? 5 : 0, 0);
				else if (to == p->ep)
					n = c_add(m, n, sq, to, 0, 1);
			}
		} else if (t == 2 || t == 6) {
			for (int i = 0; i < 8; i++) {
				int r2 = r + (t == 2 ? kn[i][0] : dir[i][0]), f2 = f + (t == 2 ? kn[i][1] : dir[i][1]);

				if (!c_on(r2, f2))
					continue;
				int q = p->b[r2 * 8 + f2];

				if (q ? (q >> 3) != s : !caps)
					n = c_add(m, n, sq, r2 * 8 + f2, 0, 0);
			}
			if (t == 6 && !caps) {
				int o = s ^ 1, base = s ? 0 : 56, rook = (s << 3) | 4;

				if (sq == base + 4 && (p->castle & (s ? 4 : 1)) && !p->b[base + 5] && !p->b[base + 6] &&
				    p->b[base + 7] == rook && !c_att(p, base + 4, o) && !c_att(p, base + 5, o) && !c_att(p, base + 6, o))
					n = c_add(m, n, sq, base + 6, 0, 2);
				if (sq == base + 4 && (p->castle & (s ? 8 : 2)) && !p->b[base + 3] && !p->b[base + 2] &&
				    !p->b[base + 1] && p->b[base] == rook && !c_att(p, base + 4, o) && !c_att(p, base + 3, o) &&
				    !c_att(p, base + 2, o))
					n = c_add(m, n, sq, base + 2, 0, 2);
			}
		} else {
			int i0 = t == 4 ? 4 : 0, i1 = t == 3 ? 4 : 8;

			for (int i = i0; i < i1; i++)
				for (int r2 = r + dir[i][0], f2 = f + dir[i][1]; c_on(r2, f2); r2 += dir[i][0], f2 += dir[i][1]) {
					int q = p->b[r2 * 8 + f2];

					if (q) {
						if ((q >> 3) != s)
							n = c_add(m, n, sq, r2 * 8 + f2, 0, 0);
						break;
					}
					if (!caps)
						n = c_add(m, n, sq, r2 * 8 + f2, 0, 0);
				}
		}
	}
	return n;
}

static void c_make(const CPos *p, CMove m, CPos *q)
{
	int pc = p->b[m.f];

	*q = *p;
	q->b[m.t] = (signed char)pc;
	q->b[m.f] = 0;
	if (m.fl & 1)
		q->b[(m.f & ~7) | (m.t & 7)] = 0;
	if (m.pr)
		q->b[m.t] = (signed char)((p->side << 3) | m.pr);
	if (m.fl & 2) {
		int rf = m.t > m.f ? m.t + 1 : m.t - 2, rt = m.t > m.f ? m.t - 1 : m.t + 1;

		q->b[rt] = q->b[rf];
		q->b[rf] = 0;
	}
	if (pc == 6) q->castle &= ~3;
	if (pc == 14) q->castle &= ~12;
	for (int k = 0; k < 2; k++) {
		int s = k ? m.t : m.f;

		if (s == 63) q->castle &= ~1;
		if (s == 56) q->castle &= ~2;
		if (s == 7) q->castle &= ~4;
		if (s == 0) q->castle &= ~8;
	}
	q->ep = (signed char)((m.fl & 4) ? (m.f + m.t) / 2 : -1);
	q->side ^= 1;
}

static int c_legal(const CPos *p, CMove *out)
{
	CMove m[256];
	int n = c_gen(p, m, 0), k = 0;

	for (int i = 0; i < n; i++) {
		CPos q;

		c_make(p, m[i], &q);
		if (!c_check(&q, p->side))
			out[k++] = m[i];
	}
	return k;
}

static int c_eval(const CPos *p)
{
	int s = 0;

	for (int i = 0; i < 64; i++) {
		int pc = p->b[i];

		if (!pc)
			continue;
		int t = pc & 7, v = c_val[t] + c_pst[t][(pc >> 3) ? (i ^ 56) : i];

		s += (pc >> 3) ? -v : v;
	}
	return p->side ? -s : s;
}

/* Captures first, biggest victim with the smallest attacker first. */
static void c_order(const CPos *p, CMove *m, int n)
{
	int sc[256];

	for (int i = 0; i < n; i++) {
		int v = p->b[m[i].t] & 7;

		sc[i] = (v ? c_val[v] * 10 - c_val[p->b[m[i].f] & 7] / 10 : 0) + (m[i].pr ? 8000 : 0) + (m[i].fl & 1 ? 900 : 0);
	}
	for (int i = 1; i < n; i++)
		for (int k = i; k > 0 && sc[k] > sc[k - 1]; k--) {
			int t = sc[k];
			CMove tm = m[k];

			sc[k] = sc[k - 1];
			sc[k - 1] = t;
			m[k] = m[k - 1];
			m[k - 1] = tm;
		}
}

static long c_nodes;
static double c_deadline;
static int c_abort;

static int c_tick(void)
{
	if ((++c_nodes & 1023) == 0 && now_s() > c_deadline)
		c_abort = 1;
	return c_abort;
}

static int c_quiet(const CPos *p, int a, int b, int depth)
{
	if (c_tick())
		return 0;
	int st = c_eval(p);

	if (st >= b)
		return b;
	if (st > a)
		a = st;
	if (depth <= 0)
		return a;
	CMove m[128];
	int n = c_gen(p, m, 1);

	c_order(p, m, n);
	for (int i = 0; i < n; i++) {
		CPos q;

		c_make(p, m[i], &q);
		if (c_check(&q, p->side))
			continue;
		int s = -c_quiet(&q, -b, -a, depth - 1);

		if (s >= b)
			return b;
		if (s > a)
			a = s;
	}
	return a;
}

static int c_search(const CPos *p, int depth, int a, int b, int ply)
{
	if (depth <= 0)
		return c_quiet(p, a, b, 6);
	if (c_tick())
		return 0;
	CMove m[256];
	int n = c_gen(p, m, 0), legal = 0;

	c_order(p, m, n);
	for (int i = 0; i < n; i++) {
		CPos q;

		c_make(p, m[i], &q);
		if (c_check(&q, p->side))
			continue;
		legal++;
		int s = -c_search(&q, depth - 1, -b, -a, ply + 1);

		if (c_abort)
			return 0;
		if (s >= b)
			return b;
		if (s > a)
			a = s;
	}
	if (!legal)
		return c_check(p, p->side) ? -30000 + ply : 0;
	return a;
}

/* The PS4's move: deepens the search until about a second is used. */
static CMove c_best(const CPos *p, uint32_t seed)
{
	CMove m[256], best;
	int n = c_legal(p, m), sc[256];

	c_order(p, m, n);
	best = m[0];
	c_nodes = 0;
	c_abort = 0;
	c_deadline = now_s() + 1.1;
	for (int depth = 1; depth <= 6 && !c_abort; depth++) {
		int a = -100000, bi = 0;

		for (int i = 0; i < n; i++) {
			CPos q;

			c_make(p, m[i], &q);
			seed ^= seed << 13;
			seed ^= seed >> 17;
			seed ^= seed << 5;
			sc[i] = -c_search(&q, depth - 1, -100000, -a + 12, 1) + (int)(seed % 9);
			if (c_abort)
				break;
			if (sc[i] > a) {
				a = sc[i];
				bi = i;
			}
		}
		if (c_abort && depth > 1)
			break;
		best = m[bi];
		/* the best move first for the next, deeper search */
		CMove t = m[bi];

		memmove(&m[1], &m[0], sizeof(CMove) * bi);
		m[0] = t;
		if (a > 20000)
			break;
	}
	return best;
}

#define CH_S 104		/* square size */
#define CH_OX 86
#define CH_OY 79
static CPos ch_pos;
static CMove ch_moves[256];
static int ch_nmoves, ch_cx, ch_cy, ch_sel = -1, ch_lf = -1, ch_lt = -1;
static int ch_anim_f, ch_anim_t, ch_anim_pc;
static float ch_anim = 1;
static char ch_hist[400][10];
static int ch_nh, ch_capw[16], ch_ncapw, ch_capb[16], ch_ncapb;
static pthread_t ch_th;
static volatile int ch_busy, ch_ready;
static CPos ch_tpos;
static CMove ch_tmove;
static int ch_gen, ch_tgen;
static double ch_think_t;

static void *ch_think(void *arg)
{
	(void)arg;
	ch_tmove = c_best(&ch_tpos, (uint32_t)(now_s() * 1000) | 1);
	ch_ready = 1;
	ch_busy = 0;
	return NULL;
}

static void ch_start(void)
{
	static const signed char back[8] = { 4, 2, 3, 5, 6, 3, 2, 4 };

	memset(&ch_pos, 0, sizeof(ch_pos));
	for (int f = 0; f < 8; f++) {
		ch_pos.b[f] = (signed char)(8 | back[f]);
		ch_pos.b[8 + f] = 9;
		ch_pos.b[48 + f] = 1;
		ch_pos.b[56 + f] = back[f];
	}
	ch_pos.castle = 15;
	ch_pos.ep = -1;
	ch_pos.side = 0;
	ch_nmoves = c_legal(&ch_pos, ch_moves);
	ch_cx = 4;
	ch_cy = 6;
	ch_sel = ch_lf = ch_lt = -1;
	ch_anim = 1;
	ch_nh = ch_ncapw = ch_ncapb = 0;
	ch_gen++;
	ch_ready = 0;
}

static float ch_sx(int sq) { return CH_OX + (sq & 7) * CH_S + CH_S / 2.0f; }
static float ch_sy(int sq) { return CH_OY + (sq >> 3) * CH_S + CH_S / 2.0f; }

static void ch_play(CMove m)
{
	static const char pl[7] = { 0, 0, 'N', 'B', 'R', 'Q', 'K' };
	int pc = ch_pos.b[m.f], cap = (m.fl & 1) ? (ch_pos.side ? 1 : 9) : ch_pos.b[m.t];
	char *h = ch_hist[ch_nh < 400 ? ch_nh : 399];

	if (m.fl & 2)
		snprintf(h, 10, "%s", m.t > m.f ? "O-O" : "O-O-O");
	else
		snprintf(h, 10, "%c%c%c%s%c%c%s", pl[pc & 7] ? pl[pc & 7] : ' ', 'a' + (m.f & 7), '8' - (m.f >> 3),
			 cap ? "x" : "-", 'a' + (m.t & 7), '8' - (m.t >> 3), m.pr ? "=Q" : "");
	if (h[0] == ' ')
		memmove(h, h + 1, strlen(h));
	sfx_click();
	if (cap) {
		static const int pts[7] = { 0, 1, 3, 3, 5, 9, 0 };

		tone(W_NOISE, 3000, 800, 0.12f, 0.45f, 0.03f);
		tone(W_SINE, 150, 70, 0.12f, 0.6f, 0.03f);
		if (cap >> 3) {
			if (ch_ncapb < 16) ch_capb[ch_ncapb++] = cap;
			g_score += pts[cap & 7] * 10;
		} else if (ch_ncapw < 16) {
			ch_capw[ch_ncapw++] = cap;
		}
		p_emit(ch_sx(m.t), ch_sy(m.t), 26, (cap >> 3) ? 0x3a404a : 0xf2efe6, 280, 4.5f, 0.7f, 0, 0);
		p_emit(ch_sx(m.t), ch_sy(m.t), 10, 0xfac775, 240, 2.5f, 0.5f, 0, 1);
	}
	ch_anim_f = m.f;
	ch_anim_t = m.t;
	ch_anim = 0;
	c_make(&ch_pos, m, &ch_pos);
	ch_anim_pc = ch_pos.b[m.t];
	ch_lf = m.f;
	ch_lt = m.t;
	ch_sel = -1;
	ch_nmoves = c_legal(&ch_pos, ch_moves);
	int check = c_check(&ch_pos, ch_pos.side);

	if (check && strlen(h) < 9)
		strcat(h, ch_nmoves ? "+" : "#");
	if (check && ch_nmoves) {
		tone(W_SQUARE, 880, 880, 0.08f, 0.25f, 0.08f);
		tone(W_SQUARE, 1175, 1175, 0.12f, 0.25f, 0.17f);
	}
	ch_nh++;
	if (!ch_nmoves) {
		g_over = 1;
		g_msg = !check ? "Draw" : ch_pos.side ? "You won" : "PS4 won";
		if (check && ch_pos.side)
			g_score += 100;
	} else {
		int other = 0;

		for (int i = 0; i < 64; i++)
			other += ch_pos.b[i] && (ch_pos.b[i] & 7) != 6;
		if (!other) {
			g_over = 1;
			g_msg = "Draw";
		}
	}
}

static void ch_update(float dt)
{
	if (ch_anim < 1)
		ch_anim = fminf(1, ch_anim + dt / 0.22f);
	if (ch_ready) {
		ch_ready = 0;
		if (ch_tgen == ch_gen && ch_pos.side == 1 && !g_over)
			ch_play(ch_tmove);
	}
	if (ch_pos.side == 1) {
		if (!ch_busy && ch_anim >= 1 && !g_over) {
			pthread_attr_t at;

			ch_tpos = ch_pos;
			ch_tgen = ch_gen;
			ch_busy = 1;
			ch_think_t = now_s();
			pthread_attr_init(&at);
			pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
			if (pthread_create(&ch_th, &at, ch_think, NULL)) {
				ch_busy = 0;
				ch_play(c_best(&ch_pos, 7));
			}
			pthread_attr_destroy(&at);
		}
		return;
	}
	if (kpr[K_L] && ch_cx > 0) ch_cx--;
	if (kpr[K_R] && ch_cx < 7) ch_cx++;
	if (kpr[K_U] && ch_cy > 0) ch_cy--;
	if (kpr[K_D] && ch_cy < 7) ch_cy++;
	if (kpr[K_SQ] || kpr[K_TRI])
		ch_sel = -1;
	if (!kpr[K_X] || ch_anim < 1)
		return;
	int sq = ch_cy * 8 + ch_cx, pc = ch_pos.b[sq];

	if (sq == ch_sel) {
		ch_sel = -1;
		return;
	}
	if (pc && !(pc >> 3)) {
		for (int i = 0; i < ch_nmoves; i++)
			if (ch_moves[i].f == sq) {
				ch_sel = sq;
				sfx_blip(760, 0.2f);
				return;
			}
		return;
	}
	if (ch_sel < 0)
		return;
	for (int i = 0; i < ch_nmoves; i++)
		if (ch_moves[i].f == ch_sel && ch_moves[i].t == sq && (!ch_moves[i].pr || ch_moves[i].pr == 5)) {
			ch_play(ch_moves[i]);
			return;
		}
}

/* --- piece pictures: drawn once per size from shapes (signed distances) --- */

static float sd_circ(float x, float y, float cx, float cy, float r)
{
	return hypotf(x - cx, y - cy) - r;
}

static float sd_box(float x, float y, float x0, float y0, float x1, float y1, float r)
{
	float hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
	float qx = fabsf(x - (x0 + x1) / 2) - hx, qy = fabsf(y - (y0 + y1) / 2) - hy;

	return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - r;
}

static float sd_poly(float x, float y, const float *v, int n)
{
	float d = (x - v[0]) * (x - v[0]) + (y - v[1]) * (y - v[1]), s = 1;

	for (int i = 0, j = n - 1; i < n; j = i++) {
		float ex = v[2 * j] - v[2 * i], ey = v[2 * j + 1] - v[2 * i + 1];
		float wx = x - v[2 * i], wy = y - v[2 * i + 1];
		float k = clampf((wx * ex + wy * ey) / (ex * ex + ey * ey));
		float bx = wx - ex * k, by = wy - ey * k;
		int c1 = y >= v[2 * i + 1], c2 = y < v[2 * j + 1], c3 = ex * wy > ey * wx;

		d = fminf(d, bx * bx + by * by);
		if ((c1 && c2 && c3) || (!c1 && !c2 && !c3))
			s = -s;
	}
	return s * sqrtf(d);
}

/* Shape of a piece in a 100 x 100 box (negative inside). */
static float pc_sdf(int t, float x, float y)
{
	static const float pawn[] = { 42, 46, 58, 46, 66, 76, 34, 76 };
	static const float rook[] = { 33, 36, 67, 36, 64, 76, 36, 76 };
	static const float knight[] = { 30, 76, 35, 58, 43, 47, 33, 50, 25, 56, 18, 50, 21, 40, 35, 25,
					40, 12, 46, 20, 55, 15, 67, 22, 76, 40, 77, 58, 72, 76 };
	static const float bish[] = { 41, 48, 59, 48, 66, 76, 34, 76 };
	static const float slit[] = { 53, 21, 57, 24, 49, 38, 45, 35 };
	static const float qbody[] = { 40, 42, 60, 42, 68, 76, 32, 76 };
	static const float crown[] = { 27, 46, 73, 46, 80, 18, 65, 32, 62, 10, 50, 28, 38, 10, 35, 32, 20, 18 };
	static const float kbody[] = { 40, 40, 60, 40, 68, 76, 32, 76 };
	static const float cup[] = { 29, 44, 71, 44, 75, 26, 25, 26 };
	float d = fminf(sd_box(x, y, 18, 82, 82, 93, 4), sd_box(x, y, 26, 74, 74, 84, 3));

	switch (t) {
	case 1:
		d = fminf(d, sd_circ(x, y, 50, 29, 13));
		d = fminf(d, sd_poly(x, y, pawn, 4));
		d = fminf(d, sd_box(x, y, 35, 42, 65, 49, 3));
		break;
	case 2:
		d = fminf(d, sd_poly(x, y, knight, 15));
		d = fmaxf(d, -sd_circ(x, y, 44, 29, 3.4f));
		d = fmaxf(d, -sd_circ(x, y, 23.5f, 45, 1.8f));
		break;
	case 3:
		d = fminf(d, sd_poly(x, y, bish, 4));
		d = fminf(d, sd_circ(x, y, 50, 36, 14));
		d = fminf(d, sd_circ(x, y, 50, 28, 11));
		d = fminf(d, sd_circ(x, y, 50, 12, 5));
		d = fminf(d, sd_box(x, y, 34, 46, 66, 53, 3));
		d = fmaxf(d, -sd_poly(x, y, slit, 4));
		break;
	case 4:
		d = fminf(d, sd_poly(x, y, rook, 4));
		d = fminf(d, sd_box(x, y, 27, 14, 73, 36, 2));
		d = fminf(d, sd_box(x, y, 30, 34, 70, 41, 2));
		d = fmaxf(d, -sd_box(x, y, 38, 8, 45, 23, 0.5f));
		d = fmaxf(d, -sd_box(x, y, 55, 8, 62, 23, 0.5f));
		break;
	case 5:
		d = fminf(d, sd_poly(x, y, qbody, 4));
		d = fminf(d, sd_poly(x, y, crown, 9));
		d = fminf(d, sd_box(x, y, 30, 42, 70, 49, 3));
		d = fminf(d, sd_circ(x, y, 20, 16, 5));
		d = fminf(d, sd_circ(x, y, 38, 8, 5));
		d = fminf(d, sd_circ(x, y, 62, 8, 5));
		d = fminf(d, sd_circ(x, y, 80, 16, 5));
		d = fminf(d, sd_circ(x, y, 50, 20, 5));
		break;
	default:
		d = fminf(d, sd_poly(x, y, kbody, 4));
		d = fminf(d, sd_poly(x, y, cup, 4));
		d = fminf(d, sd_box(x, y, 28, 38, 72, 46, 3));
		d = fminf(d, sd_box(x, y, 44, 17, 56, 28, 2));
		d = fminf(d, sd_circ(x, y, 50, 12, 8));
		break;
	}
	return d;
}

struct pcset {
	int size;
	uint32_t *img[16];	/* ARGB, index = colour * 8 + type */
};
static struct pcset pc_board, pc_small, pc_icon;

static void pc_render(uint32_t *out, int size, int t, int black)
{
	float pu = 100.0f / size, ow = 3.2f;
	uint32_t top = black ? 0x5a616d : 0xfffdf7, bot = black ? 0x1c2026 : 0xd3cab8;
	uint32_t line = black ? 0x08090b : 0x262a31;

	for (int py = 0; py < size; py++)
		for (int px = 0; px < size; px++) {
			float x = (px + 0.5f) * pu, y = (py + 0.5f) * pu;
			float d = pc_sdf(t, x, y), sd = pc_sdf(t, x - 3, y - 4);
			float ao = clampf(0.5f - (d - ow / 2) / pu), af = clampf(0.5f - (d + ow / 2) / pu);
			float sa = 0.4f * clampf((5 - sd) / 10);
			uint32_t c = mix(top, bot, clampf((y - 8) / 85));

			if (af > 0 && -d < 9) {
				float e = 0.6f, nx = pc_sdf(t, x + e, y) - pc_sdf(t, x - e, y);
				float ny = pc_sdf(t, x, y + e) - pc_sdf(t, x, y - e), l = hypotf(nx, ny);

				if (l > 0) {
					float lam = (nx * -0.6f + ny * -0.8f) / l, k = 1 + d / 9;

					c = lam > 0 ? mix(c, WHITE, lam * k * (black ? 0.35f : 0.5f))
						    : mix(c, 0x000000, -lam * k * 0.3f);
				}
			}
			c = mix(line, c, af);
			float A = ao + sa * (1 - ao);
			uint32_t o = 0;

			if (A > 0.004f) {
				float k = ao / A;
				unsigned r = (unsigned)((c >> 16 & 255) * k), g = (unsigned)((c >> 8 & 255) * k), b = (unsigned)((c & 255) * k);

				o = (uint32_t)(A * 255) << 24 | r << 16 | g << 8 | b;
			}
			out[py * size + px] = o;
		}
}

static void pc_get(struct pcset *s, float grid)
{
	int size = (int)lrintf(grid * GS);

	if (size < 8)
		size = 8;
	if (s->size == size)
		return;
	s->size = size;
	for (int c = 0; c < 2; c++)
		for (int t = 1; t <= 6; t++) {
			uint32_t **im = &s->img[c * 8 + t];

			free(*im);
			*im = malloc(sizeof(uint32_t) * size * size);
			if (*im)
				pc_render(*im, size, t, c);
		}
}

/* Draws piece pc (with colour bit) centred at (cx, cy) on the grid. */
static void pc_blit(const struct pcset *s, int pc, float cx, float cy)
{
	const uint32_t *im = s->img[((pc >> 3) & 1) * 8 + (pc & 7)];
	int x0 = (int)lrintf(fx_(cx)) - s->size / 2, y0 = (int)lrintf(fy_(cy)) - s->size / 2;

	if (!im)
		return;
	for (int y = 0; y < s->size; y++) {
		int yy = y0 + y;

		if (yy < 0 || yy >= H)
			continue;
		for (int x = 0; x < s->size; x++) {
			uint32_t p = im[y * s->size + x], a = p >> 24;
			int xx = x0 + x;

			if (!a || xx < 0 || xx >= W)
				continue;
			uint32_t *d = &bb[(size_t)yy * W + xx];

			if (a == 255) {
				*d = p & 0xffffff;
			} else {
				uint32_t q = *d, ia = 255 - a;
				uint32_t r = ((p >> 16 & 255) * a + (q >> 16 & 255) * ia) / 255;
				uint32_t g = ((p >> 8 & 255) * a + (q >> 8 & 255) * ia) / 255;
				uint32_t b = ((p & 255) * a + (q & 255) * ia) / 255;

				*d = r << 16 | g << 8 | b;
			}
		}
	}
}

static void ch_bg(void)
{
	char s[2] = { 0, 0 };

	RRX(CH_OX - 22, CH_OY - 22, 8 * CH_S + 44, 8 * CH_S + 44, 12, 0x6b4a2f, 0x3a2717, 1);
	R(CH_OX - 4, CH_OY - 4, 8 * CH_S + 8, 8 * CH_S + 8, 0x24170d);
	for (int sq = 0; sq < 64; sq++) {
		int r = sq >> 3, f = sq & 7, light = !((r + f) & 1);
		int x0 = gx_(CH_OX + f * CH_S), y0 = gy_(CH_OY + r * CH_S);
		int x1 = gx_(CH_OX + (f + 1) * CH_S), y1 = gy_(CH_OY + (r + 1) * CH_S);
		uint32_t base = light ? 0xecdab6 : 0xb5895c, dark = light ? 0xd8c39b : 0x9a7148;

		for (int y = y0; y < y1; y++)
			for (int x = x0; x < x1; x++) {
				float u = (x - x0) / GS, v = (y - y0) / GS;
				float g = sinf(u * 0.21f + sinf(v * 0.045f + sq * 1.7f) * 2.4f + sq) * 0.5f + 0.5f;

				if (x >= 0 && y >= 0 && x < W && y < H)
					bb[(size_t)y * W + x] = mix(base, dark, 0.35f * g * g);
			}
	}
	for (int i = 0; i < 8; i++) {
		s[0] = (char)('a' + i);
		TC(&font_small, CH_OX + i * CH_S + CH_S / 2.0f, CH_OY + 8 * CH_S + 26, s, 0x8b949e);
		s[0] = (char)('8' - i);
		TC(&font_small, CH_OX - 46, CH_OY + i * CH_S + CH_S / 2.0f - 14, s, 0x8b949e);
	}
	RRX(980, CH_OY - 22, 300, 8 * CH_S + 44, 16, 0x161d26, 0x121820, 1);
}

static void ch_side(const char *who, const char *colour, const int *caps, int n, float y)
{
	T(&font_bold, 1004, y, who, WHITE);
	TR(&font_small, 1256, y + 5, colour, GREY);
	for (int i = 0; i < n; i++)
		pc_blit(&pc_small, caps[i], 1022 + (i % 8) * 31, y + 66 + (i / 8) * 40);
}

static void ch_draw(void)
{
	float pulse = 0.5f + 0.5f * sinf(g_time * 5);
	int ksq = c_king(&ch_pos, ch_pos.side), check = c_check(&ch_pos, ch_pos.side);

	pc_get(&pc_board, CH_S);
	pc_get(&pc_small, 34);
	for (int k = 0; k < 2; k++) {
		int sq = k ? ch_lt : ch_lf;

		if (sq >= 0)
			RA(CH_OX + (sq & 7) * CH_S, CH_OY + (sq >> 3) * CH_S, CH_S, CH_S, 0xf2c84b, 0.4f);
	}
	if (ch_sel >= 0)
		RA(CH_OX + (ch_sel & 7) * CH_S, CH_OY + (ch_sel >> 3) * CH_S, CH_S, CH_S, 0x367bf0, 0.45f);
	if (check)
		GLW(ch_sx(ksq), ch_sy(ksq), 80, 0xff3b30, 0.8f);
	for (int sq = 0; sq < 64; sq++)
		if (ch_pos.b[sq] && !(ch_anim < 1 && sq == ch_anim_t))
			pc_blit(&pc_board, ch_pos.b[sq], ch_sx(sq), ch_sy(sq));
	if (ch_sel >= 0)
		for (int i = 0; i < ch_nmoves; i++)
			if (ch_moves[i].f == ch_sel && (!ch_moves[i].pr || ch_moves[i].pr == 5)) {
				int t = ch_moves[i].t;

				if (ch_pos.b[t] || (ch_moves[i].fl & 1))
					RINGA(ch_sx(t), ch_sy(t), CH_S / 2.0f - 7, 8, 0x1d2a3a, 0.45f);
				else
					CIRCA(ch_sx(t), ch_sy(t), 15, 0x1d2a3a, 0.4f);
			}
	if (ch_anim < 1) {
		float k = ease(ch_anim);

		pc_blit(&pc_board, ch_anim_pc, ch_sx(ch_anim_f) + (ch_sx(ch_anim_t) - ch_sx(ch_anim_f)) * k,
			ch_sy(ch_anim_f) + (ch_sy(ch_anim_t) - ch_sy(ch_anim_f)) * k);
	}
	if (!g_over && ch_pos.side == 0) {
		float x = CH_OX + ch_cx * CH_S, y = CH_OY + ch_cy * CH_S, t = 5;
		uint32_t c = mix(ACCENT, WHITE, 0.3f * pulse);

		R(x, y, CH_S, t, c);
		R(x, y + CH_S - t, CH_S, t, c);
		R(x, y, t, CH_S, c);
		R(x + CH_S - t, y, t, CH_S, c);
	}
	/* the side: players, captured pieces, status, moves */
	ch_side("PS4", "Black", ch_capw, ch_ncapw, CH_OY + 4);
	ch_side("You", "White", ch_capb, ch_ncapb, CH_OY + 8 * CH_S - 120);
	{
		const char *st = g_over ? "Game over" : ch_pos.side ? "PS4 is thinking" : check ? "Check!" : "Your move";
		uint32_t dot = g_over ? GREY : ch_pos.side ? 0xfac775 : check ? 0xff6b6b : 0x5dcaa5;
		char s[64], a[16], b[16];
		float y = CH_OY + 190;

		RRX(1000, y, 260, 62, 14, 0x1e2733, 0x1a222d, 1);
		CIRC(1030, y + 31, 8, dot);
		if (ch_pos.side && !g_over)
			GLW(1030, y + 31, 26, dot, 0.4f * pulse);
		T(&font_body, 1050, y + 13, st, WHITE);
		y += 100;
		int first = ch_nh > 20 ? ((ch_nh - 19) / 2) * 2 : 0;

		for (int i = first; i < ch_nh; i += 2) {
			snprintf(a, sizeof(a), "%s", ch_hist[i]);
			snprintf(b, sizeof(b), "%s", i + 1 < ch_nh ? ch_hist[i + 1] : "");
			snprintf(s, sizeof(s), "%d.", i / 2 + 1);
			T(&font_small, 1004, y, s, GREY);
			T(&font_small, 1056, y, a, 0xc9d1d9);
			T(&font_small, 1160, y, b, 0xc9d1d9);
			y += 32;
		}
	}
	if (!g_over) {
		TC(&font_small, 1130, CH_OY + 8 * CH_S - 200, "X  pick up / put down", GREY);
		TC(&font_small, 1130, CH_OY + 8 * CH_S - 168, "Square  cancel", GREY);
	}
}

/* ---- 4. asteroids ------------------------------------------------------------ */

#define AS_ROCKS 40
#define AS_SHOTS 8
#define AS_V 12
static float as_x, as_y, as_vx, as_vy, as_a, as_inv, as_cool, as_dead;
static int as_lives, as_wave;
static float rk_x[AS_ROCKS], rk_y[AS_ROCKS], rk_vx[AS_ROCKS], rk_vy[AS_ROCKS], rk_r[AS_ROCKS];
static float rk_rot[AS_ROCKS], rk_spin[AS_ROCKS], rk_sh[AS_ROCKS][AS_V];
static int rk_on[AS_ROCKS];
static float sh_x[AS_SHOTS], sh_y[AS_SHOTS], sh_vx[AS_SHOTS], sh_vy[AS_SHOTS], sh_t[AS_SHOTS];
static float tw_x[24], tw_y[24], tw_p[24];

static void as_bg(void)
{
	stars(260, 0x3b2a6b, 0x16324f);
}

static void as_rock(float x, float y, float r)
{
	for (int i = 0; i < AS_ROCKS; i++)
		if (!rk_on[i]) {
			float a = frand() * 6.2831853f, v = 60 + frand() * 90 + (80 - r);

			rk_on[i] = 1;
			rk_x[i] = x;
			rk_y[i] = y;
			rk_r[i] = r;
			rk_vx[i] = cosf(a) * v;
			rk_vy[i] = sinf(a) * v;
			rk_rot[i] = frand() * 6.28f;
			rk_spin[i] = (frand() - 0.5f) * 1.6f;
			for (int k = 0; k < AS_V; k++)
				rk_sh[i][k] = 0.74f + 0.34f * frand();
			return;
		}
}

static void as_ship(void)
{
	as_x = GBW / 2.0f;
	as_y = GBH / 2.0f;
	as_vx = as_vy = 0;
	as_a = 0;
	as_inv = 2.5f;
	as_dead = 0;
}

static void as_newwave(void)
{
	as_wave++;
	for (int i = 0; i < 3 + as_wave && i < 10; i++) {
		float x = frand() < 0.5f ? 80 : GBW - 80;

		as_rock(x, 100 + frand() * (GBH - 200), 75);
	}
	if (as_wave > 1)
		pop_add(GBW / 2.0f, GBH / 2.0f - 120, WHITE, "Next wave");
}

static void as_start(void)
{
	memset(rk_on, 0, sizeof(rk_on));
	memset(sh_t, 0, sizeof(sh_t));
	as_lives = 3;
	as_wave = 0;
	for (int i = 0; i < 24; i++) {
		tw_x[i] = 30 + frand() * (GBW - 60);
		tw_y[i] = 30 + frand() * (GBH - 60);
		tw_p[i] = frand() * 6.28f;
	}
	as_ship();
	as_newwave();
}

static float wrapf(float v, float m)
{
	return v < 0 ? v + m : v >= m ? v - m : v;
}

static void as_update(float dt)
{
	int any = 0;

	if (as_dead > 0) {
		if ((as_dead -= dt) <= 0)
			as_ship();
	} else {
		as_a += ((kheld[K_R] ? 1 : 0) - (kheld[K_L] ? 1 : 0)) * 4.2f * dt;
		static float thrust_t;

		if (kheld[K_U] && (thrust_t -= dt) <= 0) {
			thrust_t = 0.07f;
			tone(W_NOISE, 420, 300, 0.1f, 0.22f, 0);
		}
		if (kheld[K_U]) {
			as_vx += sinf(as_a) * 520 * dt;
			as_vy -= cosf(as_a) * 520 * dt;
			if (frand() < 0.5f)
				p_emit(as_x - sinf(as_a) * 24, as_y + cosf(as_a) * 24, 1, 0xef9f27, 60, 3, 0.35f, 0, 1);
		}
		as_vx *= 1 - 0.6f * dt;
		as_vy *= 1 - 0.6f * dt;
		as_x = wrapf(as_x + as_vx * dt, GBW);
		as_y = wrapf(as_y + as_vy * dt, GBH);
		as_inv -= dt;
		as_cool -= dt;
		if ((kpr[K_X] || kheld[K_X]) && as_cool <= 0)
			for (int i = 0; i < AS_SHOTS; i++)
				if (sh_t[i] <= 0) {
					sh_t[i] = 0.9f;
					sh_x[i] = as_x + sinf(as_a) * 28;
					sh_y[i] = as_y - cosf(as_a) * 28;
					sh_vx[i] = sinf(as_a) * 950 + as_vx;
					sh_vy[i] = -cosf(as_a) * 950 + as_vy;
					as_cool = 0.18f;
					tone_duty_next = 0.25f;
					tone(W_SQUARE, 1500, 280, 0.11f, 0.25f, 0);
					break;
				}
	}
	for (int i = 0; i < AS_SHOTS; i++)
		if (sh_t[i] > 0) {
			sh_t[i] -= dt;
			sh_x[i] = wrapf(sh_x[i] + sh_vx[i] * dt, GBW);
			sh_y[i] = wrapf(sh_y[i] + sh_vy[i] * dt, GBH);
		}
	for (int i = 0; i < AS_ROCKS; i++) {
		if (!rk_on[i])
			continue;
		any = 1;
		rk_x[i] = wrapf(rk_x[i] + rk_vx[i] * dt, GBW);
		rk_y[i] = wrapf(rk_y[i] + rk_vy[i] * dt, GBH);
		rk_rot[i] += rk_spin[i] * dt;
		for (int j = 0; j < AS_SHOTS; j++)
			if (sh_t[j] > 0 && hypotf(sh_x[j] - rk_x[i], sh_y[j] - rk_y[i]) < rk_r[i]) {
				float r = rk_r[i];
				int pts = r > 50 ? 20 : r > 25 ? 50 : 100;
				char s[16];

				sh_t[j] = 0;
				rk_on[i] = 0;
				g_score += pts;
				snprintf(s, sizeof(s), "+%d", pts);
				pop_add(rk_x[i], rk_y[i] - r - 20, 0xfac775, s);
				p_emit(rk_x[i], rk_y[i], r > 50 ? 26 : 14, 0x9a968c, 240, 4.5f, 0.9f, 0, 0);
				p_emit(rk_x[i], rk_y[i], 8, 0xfac775, 320, 2.5f, 0.4f, 0, 1);
				g_shake = fmaxf(g_shake, r / 18);
				sfx_boom(r > 50 ? 0.75f : r > 25 ? 0.5f : 0.3f);
				if (r > 25) {
					as_rock(rk_x[i], rk_y[i], r / 2);
					as_rock(rk_x[i], rk_y[i], r / 2);
				}
				break;
			}
		if (rk_on[i] && as_dead <= 0 && as_inv <= 0 && hypotf(as_x - rk_x[i], as_y - rk_y[i]) < rk_r[i] * 0.9f + 14) {
			p_emit(as_x, as_y, 40, 0xef9f27, 380, 4, 1.1f, 0, 1);
			p_emit(as_x, as_y, 20, WHITE, 260, 3, 0.8f, 0, 0);
			g_shake = 16;
			sfx_boom(1);
			if (--as_lives <= 0) {
				as_dead = 99;
				g_over = 1;
				return;
			}
			as_dead = 1.2f;
		}
	}
	if (!any)
		as_newwave();
}

static void as_rockdraw(int i, float x, float y)
{
	float p[2 * AS_V], r = rk_r[i];

	for (int k = 0; k < AS_V; k++) {
		float a = rk_rot[i] + k * 6.2831853f / AS_V;

		p[2 * k] = x + cosf(a) * r * rk_sh[i][k];
		p[2 * k + 1] = y + sinf(a) * r * rk_sh[i][k];
	}
	FILLPOLY(p, AS_V, 0x2f333a, 1);
	CIRCA(x + cosf(rk_rot[i] + 1) * r * 0.35f, y + sinf(rk_rot[i] + 1) * r * 0.35f, r * 0.2f, 0x1d2026, 0.8f);
	CIRCA(x + cosf(rk_rot[i] + 3.6f) * r * 0.3f, y + sinf(rk_rot[i] + 3.6f) * r * 0.3f, r * 0.14f, 0x1d2026, 0.8f);
	CIRCA(x - r * 0.25f, y - r * 0.3f, r * 0.3f, 0x4a4f58, 0.35f);
	POLYLINE(p, AS_V, 3, 0xb4b2a9, 1);
}

static void as_shipdraw(float x, float y, float a, float k, int flame)
{
	float c = cosf(a), s = sinf(a), p[8];
	static const float sh[8] = { 0, -30, 19, 20, 0, 11, -19, 20 };

	for (int i = 0; i < 4; i++) {
		p[2 * i] = x + (sh[2 * i] * c - sh[2 * i + 1] * s) * k;
		p[2 * i + 1] = y + (sh[2 * i] * s + sh[2 * i + 1] * c) * k;
	}
	if (flame) {
		float l = 16 + frand() * 16, f[6] = { -8, 14, 0, 14 + l, 8, 14 };
		float q[6];

		for (int i = 0; i < 3; i++) {
			q[2 * i] = x + (f[2 * i] * c - f[2 * i + 1] * s) * k;
			q[2 * i + 1] = y + (f[2 * i] * s + f[2 * i + 1] * c) * k;
		}
		GLW(x - s * 24 * k, y + c * 24 * k, 40 * k, 0xef9f27, 0.45f);
		FILLPOLY(q, 3, 0xef9f27, 1);
		CIRC(x - s * 17 * k, y + c * 17 * k, 4 * k, 0xfff2c4);
	}
	FILLPOLY(p, 4, 0x1c2532, 1);
	POLYLINE(p, 4, 3 * k, WHITE, 1);
	CIRC(x + s * 6 * k, y - c * 6 * k, 4.5f * k, 0x85b7eb);
}

static void as_draw(void)
{
	char s[32];

	for (int i = 0; i < 24; i++) {
		float a = 0.5f + 0.5f * sinf(g_time * 2.2f + tw_p[i]);

		CIRCA(tw_x[i], tw_y[i], 1.8f, WHITE, a * 0.8f);
	}
	for (int i = 0; i < AS_ROCKS; i++)
		if (rk_on[i]) {
			float r = rk_r[i] * 1.15f;

			for (int dx = -1; dx <= 1; dx++)
				for (int dy = -1; dy <= 1; dy++) {
					float x = rk_x[i] + dx * GBW, y = rk_y[i] + dy * GBH;

					if (x > -r && x < GBW + r && y > -r && y < GBH + r)
						as_rockdraw(i, x, y);
				}
		}
	for (int i = 0; i < AS_SHOTS; i++)
		if (sh_t[i] > 0) {
			GLW(sh_x[i], sh_y[i], 18, 0xfac775, 0.6f);
			LINEA(sh_x[i] - sh_vx[i] * 0.018f, sh_y[i] - sh_vy[i] * 0.018f, sh_x[i], sh_y[i], 4, 0xfac775, 0.6f);
			CIRC(sh_x[i], sh_y[i], 3.5f, 0xfff2c4);
		}
	if (as_dead <= 0 && (as_inv <= 0 || fmod(now_s(), 0.3) < 0.18)) {
		as_shipdraw(as_x, as_y, as_a, 1, kheld[K_U]);
		if (as_inv > 0)
			RINGA(as_x, as_y, 38, 3, 0x85b7eb, 0.35f + 0.25f * sinf(g_time * 10));
	}
	for (int i = 0; i < as_lives; i++)
		as_shipdraw(GBW - 50 - i * 36, 44, 0, 0.55f, 0);
	snprintf(s, sizeof(s), "Wave %d", as_wave);
	T(&font_small, 40, 28, s, GREY);
	if (!g_over && as_wave == 1 && g_time < 6)
		T(&font_small, -1, GBH - 80, "Left / Right turn, Up to fly, X to shoot", GREY);
}

/* ---- 5. 2048 ---------------------------------------------------------------- */

#define TL_SLIDE 0.1f
#define TL_POP 0.14f
static int tl[4][4], tl_moved, tl_best;
static int tl_pop[4][4], tl_nx = -1, tl_ny;
static struct { int fx, fy, tx, ty, v; } tl_mv[16];
static int tl_nmv;
static float tl_at = 1;

static void tl_add(void)
{
	int free_[16], n = 0;

	tl_nx = -1;
	for (int i = 0; i < 16; i++)
		if (!tl[i / 4][i % 4])
			free_[n++] = i;
	if (n) {
		int k = free_[irand(n)];

		tl[k / 4][k % 4] = frand() < 0.9f ? 2 : 4;
		tl_nx = k % 4;
		tl_ny = k / 4;
	}
}

static void tl_start(void)
{
	memset(tl, 0, sizeof(tl));
	memset(tl_pop, 0, sizeof(tl_pop));
	tl_nmv = 0;
	tl_add();
	tl_add();
	tl_at = TL_SLIDE;
}

static void tl_move(int dir)
{
	int pop[4][4] = { { 0 } }, nmv = 0, gain = 0;
	__typeof__(tl_mv) mv;

	tl_moved = 0;
	for (int k = 0; k < 4; k++) {
		int cx[4], cy[4], v[4], src[4], n = 0, out[4] = { 0 }, m = 0;

		for (int i = 0; i < 4; i++) {
			cx[i] = dir == 0 ? i : dir == 1 ? 3 - i : k;
			cy[i] = dir == 2 ? i : dir == 3 ? 3 - i : k;
			if (tl[cy[i]][cx[i]]) {
				v[n] = tl[cy[i]][cx[i]];
				src[n++] = i;
			}
		}
		for (int i = 0; i < n; i++) {
			mv[nmv].fx = cx[src[i]];
			mv[nmv].fy = cy[src[i]];
			mv[nmv].tx = cx[m];
			mv[nmv].ty = cy[m];
			mv[nmv++].v = v[i];
			if (i + 1 < n && v[i] == v[i + 1]) {
				mv[nmv].fx = cx[src[i + 1]];
				mv[nmv].fy = cy[src[i + 1]];
				mv[nmv].tx = cx[m];
				mv[nmv].ty = cy[m];
				mv[nmv++].v = v[i + 1];
				out[m] = v[i] * 2;
				gain += v[i] * 2;
				pop[cy[m]][cx[m]] = 1;
				i++;
			} else {
				out[m] = v[i];
			}
			m++;
		}
		for (int i = 0; i < 4; i++) {
			if (tl[cy[i]][cx[i]] != out[i])
				tl_moved = 1;
			tl[cy[i]][cx[i]] = out[i];
		}
	}
	if (!tl_moved)
		return;
	memcpy(tl_mv, mv, sizeof(mv));
	memcpy(tl_pop, pop, sizeof(pop));
	tl_nmv = nmv;
	tl_at = 0;
	g_score += gain;
	tone(W_NOISE, 2600, 900, 0.07f, 0.18f, 0);
	if (gain) {
		float f = 260 * powf(2, log2f((float)gain) / 4);

		tone(W_SINE, f, f * 1.5f, 0.12f, 0.5f, 0.05f);
		tone(W_TRI, f * 2, f * 2, 0.08f, 0.2f, 0.05f);
	}
	if (g_score > tl_best)
		tl_best = g_score;
	if (gain) {
		char s[16];

		snprintf(s, sizeof(s), "+%d", gain);
		pop_add(GBW / 2.0f - 120 + irand(240), 70, 0xfac775, s);
	}
	tl_add();
}

static int tl_can(void)
{
	for (int y = 0; y < 4; y++)
		for (int x = 0; x < 4; x++) {
			if (!tl[y][x])
				return 1;
			if (x < 3 && tl[y][x] == tl[y][x + 1])
				return 1;
			if (y < 3 && tl[y][x] == tl[y + 1][x])
				return 1;
		}
	return 0;
}

static void tl_update(float dt)
{
	int dir = kpr[K_L] ? 0 : kpr[K_R] ? 1 : kpr[K_U] ? 2 : kpr[K_D] ? 3 : -1;

	tl_at += dt;
	if (dir < 0)
		return;
	tl_move(dir);
	if (!tl_can())
		g_over = 1;
}

static uint32_t tl_col(int v)
{
	static const uint32_t c[] = { 0xfaeeda, 0xf5d7a8, 0xfac775, 0xef9f27, 0xe8833a, 0xd85a30,
				      0xf0c24b, 0xedb83f, 0xe5a92b, 0xdd9a1c, 0xd4af37 };
	int k = 0;

	while (v > 2 && k < 10) {
		v >>= 1;
		k++;
	}
	return v > 2 ? 0x993c1d : c[k];
}

#define TL_TS 200.0f
#define TL_GAP 18.0f
#define TL_BW (4 * TL_TS + 5 * TL_GAP)
#define TL_OX ((GBW - TL_BW) / 2)
#define TL_OY ((GBH - TL_BW) / 2 + 30)

static void tl_bg(void)
{
	RRX(TL_OX + 4, TL_OY + 10, TL_BW, TL_BW, 24, 0x05070a, 0x05070a, 0.6f);
	RRX(TL_OX, TL_OY, TL_BW, TL_BW, 24, 0x222a35, 0x171d26, 1);
	for (int y = 0; y < 4; y++)
		for (int x = 0; x < 4; x++)
			RRX(TL_OX + TL_GAP + x * (TL_TS + TL_GAP), TL_OY + TL_GAP + y * (TL_TS + TL_GAP), TL_TS, TL_TS, 16,
			    0x1a2029, 0x28303c, 1);
}

static void tl_tile(float cx, float cy, float k, int v)
{
	float s = TL_TS * k, x = cx - s / 2, y = cy - s / 2;
	uint32_t c = tl_col(v);
	char t[16];

	if (v >= 128)
		GLW(cx, cy, s * 0.85f, c, 0.22f + 0.08f * sinf(g_time * 3));
	RRX(x, y + 7, s, s, 16 * k, 0x05070a, 0x05070a, 0.45f);
	RRX(x, y, s, s, 16 * k, mix(c, WHITE, 0.16f), mix(c, 0x000000, 0.1f), 1);
	RRX(x + 10 * k, y + 6 * k, s - 20 * k, 10 * k, 5 * k, WHITE, WHITE, 0.16f);
	if (k > 0.5f) {
		const struct font *f = v < 1024 ? &font_title : &font_bold;

		snprintf(t, sizeof(t), "%d", v);
		TC(f, cx, cy - f->height / GS / 2, t, v <= 8 ? 0x4a2c0a : WHITE);
	}
}

static void tl_draw(void)
{
	char s[32];

	if (tl_at < TL_SLIDE && tl_nmv) {
		float k = ease(tl_at / TL_SLIDE);

		for (int i = 0; i < tl_nmv; i++) {
			float fx = TL_OX + TL_GAP + tl_mv[i].fx * (TL_TS + TL_GAP) + TL_TS / 2;
			float fy = TL_OY + TL_GAP + tl_mv[i].fy * (TL_TS + TL_GAP) + TL_TS / 2;
			float tx = TL_OX + TL_GAP + tl_mv[i].tx * (TL_TS + TL_GAP) + TL_TS / 2;
			float ty = TL_OY + TL_GAP + tl_mv[i].ty * (TL_TS + TL_GAP) + TL_TS / 2;

			tl_tile(fx + (tx - fx) * k, fy + (ty - fy) * k, 1, tl_mv[i].v);
		}
	} else {
		float q = clampf((tl_at - TL_SLIDE) / TL_POP);

		for (int y = 0; y < 4; y++)
			for (int x = 0; x < 4; x++) {
				float k = 1;

				if (!tl[y][x])
					continue;
				if (tl_pop[y][x] && q < 1)
					k = 1 + 0.14f * sinf(3.14159f * q);
				if (x == tl_nx && y == tl_ny && q < 1)
					k = 0.2f + 0.8f * ease(q);
				tl_tile(TL_OX + TL_GAP + x * (TL_TS + TL_GAP) + TL_TS / 2,
					TL_OY + TL_GAP + y * (TL_TS + TL_GAP) + TL_TS / 2, k, tl[y][x]);
			}
	}
	snprintf(s, sizeof(s), "Best  %d", tl_best);
	TR(&font_small, TL_OX + TL_BW, TL_OY - 44, s, GREY);
	T(&font_small, TL_OX, TL_OY - 44, "Join the numbers to reach 2048", GREY);
}

/* ---- 6. mines ----------------------------------------------------------------- */

#define MN_W 16
#define MN_H 12
#define MN_N 30
#define MN_C 70
#define MN_OX ((GBW - MN_W * MN_C) / 2.0f)
#define MN_OY 100.0f
static int mn_mine[MN_H][MN_W], mn_open[MN_H][MN_W], mn_flag[MN_H][MN_W], mn_cx, mn_cy, mn_first, mn_won;
static int mn_bx = -1, mn_by;
static float mn_t[MN_H][MN_W], mn_clock, mn_end;

static void mn_bg(void)
{
	RRX(MN_OX - 14, MN_OY - 14, MN_W * MN_C + 28, MN_H * MN_C + 28, 16, 0x1f2833, 0x151b23, 1);
}

static void mn_start(void)
{
	memset(mn_mine, 0, sizeof(mn_mine));
	memset(mn_open, 0, sizeof(mn_open));
	memset(mn_flag, 0, sizeof(mn_flag));
	mn_cx = MN_W / 2;
	mn_cy = MN_H / 2;
	mn_first = 1;
	mn_won = 0;
	mn_bx = -1;
	mn_clock = mn_end = 0;
}

static int mn_count(int x, int y)
{
	int n = 0;

	for (int j = -1; j <= 1; j++)
		for (int i = -1; i <= 1; i++)
			if (x + i >= 0 && x + i < MN_W && y + j >= 0 && y + j < MN_H)
				n += mn_mine[y + j][x + i];
	return n;
}

/* Opens cells outward from (ox, oy): each a little later, like a wave. */
static void mn_reveal(int x, int y, int ox, int oy)
{
	if (x < 0 || y < 0 || x >= MN_W || y >= MN_H || mn_open[y][x] || mn_flag[y][x])
		return;
	mn_open[y][x] = 1;
	mn_t[y][x] = g_time + 0.03f * (float)(abs(x - ox) > abs(y - oy) ? abs(x - ox) : abs(y - oy));
	g_score++;
	if (!mn_mine[y][x] && !mn_count(x, y))
		for (int j = -1; j <= 1; j++)
			for (int i = -1; i <= 1; i++)
				mn_reveal(x + i, y + j, ox, oy);
}

static void mn_update(float dt)
{
	if (!mn_first)
		mn_clock += dt;
	if (kpr[K_L] && mn_cx > 0) mn_cx--;
	if (kpr[K_R] && mn_cx < MN_W - 1) mn_cx++;
	if (kpr[K_U] && mn_cy > 0) mn_cy--;
	if (kpr[K_D] && mn_cy < MN_H - 1) mn_cy++;
	if ((kpr[K_TRI] || kpr[K_SQ]) && !mn_open[mn_cy][mn_cx]) {
		mn_flag[mn_cy][mn_cx] ^= 1;
		tone(W_SQUARE, mn_flag[mn_cy][mn_cx] ? 700 : 500, mn_flag[mn_cy][mn_cx] ? 1050 : 400, 0.06f, 0.25f, 0);
	}
	if (kpr[K_X] && !mn_flag[mn_cy][mn_cx] && !mn_open[mn_cy][mn_cx]) {
		if (mn_first) {		/* the first opened cell and its neighbours are safe */
			for (int k = 0; k < MN_N;) {
				int x = irand(MN_W), y = irand(MN_H);

				if (mn_mine[y][x] || (abs(x - mn_cx) <= 1 && abs(y - mn_cy) <= 1))
					continue;
				mn_mine[y][x] = 1;
				k++;
			}
			mn_first = 0;
		}
		if (mn_mine[mn_cy][mn_cx]) {
			mn_bx = mn_cx;
			mn_by = mn_cy;
			for (int y = 0; y < MN_H; y++)
				for (int x = 0; x < MN_W; x++)
					if (mn_mine[y][x] && !mn_open[y][x]) {
						float d = hypotf((float)(x - mn_cx), (float)(y - mn_cy));

						mn_open[y][x] = 1;
						mn_t[y][x] = g_time + 0.05f * d;
					}
			float cx = MN_OX + mn_cx * MN_C + MN_C / 2.0f, cy = MN_OY + mn_cy * MN_C + MN_C / 2.0f;

			p_emit(cx, cy, 40, 0xef9f27, 420, 4.5f, 0.9f, 0, 1);
			p_emit(cx, cy, 24, 0x5c6672, 300, 5, 1.1f, 500, 0);
			g_shake = 18;
			sfx_boom(1);
			g_over = 1;
			return;
		}
		{
			int before = g_score;

			mn_reveal(mn_cx, mn_cy, mn_cx, mn_cy);
			if (g_score - before > 1) {
				static const float f[] = { 523.3f, 659.3f, 784 };

				notes(W_TRI, f, 3, 0.04f, 0.07f, 0.35f);
			} else {
				tone(W_SQUARE, 1150, 1150, 0.03f, 0.25f, 0);
			}
		}
		int closed = 0;

		for (int y = 0; y < MN_H; y++)
			for (int x = 0; x < MN_W; x++)
				closed += !mn_open[y][x];
		if (closed == MN_N) {
			mn_won = 1;
			g_msg = "You won";
			g_score += 100;
			g_over = 1;
			for (int i = 0; i < 6; i++)
				p_emit(200 + i * 180, 300, 18, i & 1 ? 0x5dcaa5 : 0xfac775, 420, 4, 1.6f, 500, 0);
		}
	}
}

static void mn_closed(float px, float py, float k)
{
	float m = (1 - k) * 30;

	RRX(px + 3 + m, py + 3 + m, MN_C - 6 - 2 * m, MN_C - 6 - 2 * m, 9, 0x2a313c, 0x2a313c, 1);
	RRX(px + 3 + m, py + 3 + m, MN_C - 9 - 2 * m, MN_C - 9 - 2 * m, 9, 0x667182, 0x434d5b, 1);
	if (k > 0.8f)
		RRX(px + 9, py + 7, MN_C - 21, 4, 2, WHITE, WHITE, 0.14f);
}

static void mn_flagdraw(float cx, float cy, int wrong)
{
	float f[6] = { cx - 3, cy - 19, cx + 17, cy - 11, cx - 3, cy - 3 };

	RRX(cx - 15, cy + 14, 26, 6, 3, 0xc9d1d9, 0x8b949e, 1);
	LINE(cx - 4, cy - 20, cx - 4, cy + 15, 3.5f, 0xd6dde6);
	FILLPOLY(f, 3, 0xe24b4a, 1);
	POLYLINE(f, 3, 1.5f, 0xb8302f, 1);
	if (wrong) {
		LINE(cx - 18, cy - 18, cx + 18, cy + 18, 4, 0xff6b6b);
		LINE(cx - 18, cy + 18, cx + 18, cy - 18, 4, 0xff6b6b);
	}
}

static void mn_bomb(float cx, float cy)
{
	for (int i = 0; i < 4; i++) {
		float a = i * 0.785398f;

		LINE(cx - cosf(a) * 21, cy - sinf(a) * 21, cx + cosf(a) * 21, cy + sinf(a) * 21, 4, 0x15181c);
	}
	CIRC(cx, cy, 14, 0x1d2126);
	CIRCA(cx - 5, cy - 5, 4.5f, WHITE, 0.75f);
}

static void mn_draw(void)
{
	static const uint32_t nc[9] = { 0, 0x6fa8ff, 0x8fd65a, 0xff6b6b, 0xb9a4ff, 0xff9a52,
					0x5dcaa5, 0xf2f4f8, 0x8b949e };
	char s[32];

	for (int y = 0; y < MN_H; y++)
		for (int x = 0; x < MN_W; x++) {
			float px = MN_OX + x * MN_C, py = MN_OY + y * MN_C, cx = px + MN_C / 2.0f, cy = py + MN_C / 2.0f;
			float q = mn_open[y][x] ? (g_time - mn_t[y][x]) / 0.15f : -1;

			if (q >= 0) {
				if (mn_mine[y][x]) {
					int boom = x == mn_bx && y == mn_by;

					RRX(px + 3, py + 3, MN_C - 6, MN_C - 6, 8, boom ? 0xd6453d : 0x3a1f22, boom ? 0x8f2420 : 0x2c181a, 1);
					if (boom)
						GLW(cx, cy, 60, 0xff6b3d, 0.4f);
					mn_bomb(cx, cy);
				} else {
					int n = mn_count(x, y);

					RRX(px + 3, py + 3, MN_C - 6, MN_C - 6, 7, 0x161c24, 0x1c232c, 1);
					if (n) {
						snprintf(s, sizeof(s), "%d", n);
						TC(&font_title, cx, cy - font_title.height / GS / 2, s, nc[n]);
					}
				}
				if (q < 1)
					mn_closed(px, py, 1 - q);
			} else {
				mn_closed(px, py, 1);
				if (mn_flag[y][x])
					mn_flagdraw(cx, cy, g_over && !mn_won && !mn_mine[y][x]);
			}
		}
	if (!g_over) {
		float cx = MN_OX + mn_cx * MN_C + MN_C / 2.0f, cy = MN_OY + mn_cy * MN_C + MN_C / 2.0f;
		float pl = 0.5f + 0.5f * sinf(g_time * 6);

		GLW(cx, cy, 70, ACCENT, 0.18f + 0.1f * pl);
		RINGA(cx, cy, MN_C / 2.0f - 2, 4, mix(ACCENT, WHITE, 0.3f * pl), 1);
	}
	{
		int flags = 0;

		for (int y = 0; y < MN_H; y++)
			for (int x = 0; x < MN_W; x++)
				flags += mn_flag[y][x];
		mn_bomb(MN_OX + 20, 50);
		snprintf(s, sizeof(s), "%d", MN_N - flags);
		T(&font_bold, MN_OX + 50, 33, s, WHITE);
		int t = (int)mn_clock;

		snprintf(s, sizeof(s), "%d:%02d", t / 60, t % 60);
		TR(&font_bold, MN_OX + MN_W * MN_C, 33, s, WHITE);
		if (!g_over)
			T(&font_small, -1, GBH - 40, "X to open,  Triangle to flag", GREY);
	}
}

/* ---- 7. invaders ------------------------------------------------------------- */

#define IV_R 5
#define IV_C 9
#define IV_B 6
#define IV_PX 6.0f		/* pixel size of the pictures */
#define IV_SH 16		/* shield cells: 22 x 16 */
static int iv_on[IV_R][IV_C], iv_left, iv_dir, iv_lives, iv_wave, iv_frame;
static float iv_ox, iv_oy, iv_px, iv_sx, iv_sy, iv_cool, iv_step, iv_dead, iv_ufo_t, iv_ufo_x;
static int iv_shot, iv_ufo;
static float ib_x[IV_B], ib_y[IV_B];
static int ib_on[IV_B];
static unsigned char iv_sh[4][IV_SH][22];
static float iv_boom_x[8], iv_boom_y[8], iv_boom_t[8];

static const char *const iv_a[2][8] = {
	{ "...XXXXX...", ".XXXXXXXXX.", "XX.XXXXX.XX", "XXXXXXXXXXX", "..XX...XX..", ".XX.XXX.XX.", "XX.......XX", "..........." },
	{ "...XXXXX...", ".XXXXXXXXX.", "XX.XXXXX.XX", "XXXXXXXXXXX", "..XX...XX..", "..XX.X.XX..", ".X..X.X..X.", "..........." },
};
static const char *const iv_b[2][8] = {
	{ "X..X...X..X", ".X.XXXXX.X.", "..XXXXXXX..", ".XX.XXX.XX.", "XXXXXXXXXXX", "X.XXXXXXX.X", "X.X.....X.X", "...XX.XX..." },
	{ "...X...X...", "X..XXXXX..X", "X.XXXXXXX.X", "XXX.XXX.XXX", "XXXXXXXXXXX", ".XXXXXXXXX.", "..X.....X..", ".X.......X." },
};
static const char *const iv_c[2][8] = {
	{ "....XXX....", "..XXXXXXX..", ".XXXXXXXXX.", "XX..XXX..XX", "XXXXXXXXXXX", "..XX.X.XX..", ".X.X...X.X.", "X.X.....X.X" },
	{ "....XXX....", "..XXXXXXX..", ".XXXXXXXXX.", "XX..XXX..XX", "XXXXXXXXXXX", "...X.X.X...", "..X.X.X.X..", ".X.......X." },
};
static const char *const iv_ship[8] = {
	"......X......", ".....XXX.....", "....XXXXX....", "..X.XXXXX.X..", ".XXXXXXXXXXX.", "XXXXX.X.XXXXX", "XXXXXXXXXXXXX", "XX.........XX",
};
static const char *const iv_ufo_p[7] = {
	".....XXXXXX.....", "...XXXXXXXXXX...", "..XXXXXXXXXXXX..", ".XX.XX.XX.XX.XX.", "XXXXXXXXXXXXXXXX", "..XXX..XX..XXX..", "...X........X...",
};
static const char *const iv_boom[7] = {
	"X...X...X", ".X..X..X.", "..X...X..", "XX.....XX", "..X...X..", ".X..X..X.", "X...X...X",
};

static void iv_bg(void)
{
	stars(180, 0x1d3b2a, 0x16324f);
	R(30, 948, GBW - 60, 3, 0x4c6b2c);
}

static float iv_shx(int b) { return GBW * (b + 1) / 5.0f - 11 * IV_PX; }
#define IV_SHY 760.0f

static void iv_shields(void)
{
	for (int b = 0; b < 4; b++)
		for (int y = 0; y < IV_SH; y++)
			for (int x = 0; x < 22; x++) {
				int corner = y < 4 && (x + y < 4 || 21 - x + y < 4);

				iv_sh[b][y][x] = !corner && !(y >= 11 && x >= 6 && x < 16);
			}
}

/* Bullet at (x, y) into a shield: knocks out a small ragged hole. */
static int iv_shield_hit(float x, float y)
{
	for (int b = 0; b < 4; b++) {
		int cx = (int)floorf((x - iv_shx(b)) / IV_PX), cy = (int)floorf((y - IV_SHY) / IV_PX);

		if (cx < 0 || cx >= 22 || cy < 0 || cy >= IV_SH || !iv_sh[b][cy][cx])
			continue;
		for (int j = -2; j <= 2; j++)
			for (int i = -2; i <= 2; i++)
				if (cy + j >= 0 && cy + j < IV_SH && cx + i >= 0 && cx + i < 22 && abs(i) + abs(j) <= 2 + irand(2))
					iv_sh[b][cy + j][cx + i] = 0;
		p_emit(x, y, 6, 0x6fa83a, 160, 2.5f, 0.4f, 0, 0);
		return 1;
	}
	return 0;
}

static void iv_newwave(void)
{
	iv_wave++;
	iv_left = 0;
	for (int r = 0; r < IV_R; r++)
		for (int c = 0; c < IV_C; c++)
			iv_left += iv_on[r][c] = 1;
	iv_ox = 150;
	iv_oy = 90 + (iv_wave - 1) * 20;
	if (iv_oy > 250)
		iv_oy = 250;
	iv_dir = 1;
	memset(ib_on, 0, sizeof(ib_on));
	if (iv_wave > 1)
		pop_add(GBW / 2.0f, 600, WHITE, "Next wave");
}

static void iv_start(void)
{
	iv_lives = 3;
	iv_wave = 0;
	iv_px = GBW / 2.0f;
	iv_shot = 0;
	iv_dead = 0;
	iv_ufo = 0;
	iv_ufo_t = 12 + frand() * 10;
	memset(iv_boom_t, 0, sizeof(iv_boom_t));
	iv_shields();
	iv_newwave();
}

static void iv_burst(float x, float y)
{
	int k = 0;

	for (int i = 1; i < 8; i++)
		if (iv_boom_t[i] < iv_boom_t[k])
			k = i;
	iv_boom_x[k] = x;
	iv_boom_y[k] = y;
	iv_boom_t[k] = 0.18f;
}

static uint32_t iv_col(int r)
{
	return r == 0 ? 0xd7ef9a : r < 3 ? 0x97c459 : 0x6fa83a;
}

static void iv_update(float dt)
{
	float sp = (40 + (IV_R * IV_C - iv_left) * 7.0f) * (1 + 0.15f * (iv_wave - 1));
	float minx = 1e9f, maxx = -1e9f, maxy = 0;

	for (int i = 0; i < 8; i++)
		iv_boom_t[i] -= dt;
	iv_step += dt * sp / 60;
	if (iv_step > 1) {
		static const float march[4] = { 98, 87.3f, 77.8f, 73.4f };
		static int beat;

		iv_step = 0;
		iv_frame ^= 1;
		tone(W_SQUARE, march[beat & 3], march[beat & 3] * 0.97f, 0.09f, 0.4f, 0);
		beat++;
	}
	if (iv_dead > 0) {
		iv_dead -= dt;
	} else {
		iv_px += ((kheld[K_R] ? 1 : 0) - (kheld[K_L] ? 1 : 0)) * 800 * dt;
		iv_px = fmaxf(70, fminf(GBW - 70, iv_px));
		if (kpr[K_X] && !iv_shot) {
			tone_duty_next = 0.25f;
			tone(W_SQUARE, 1100, 300, 0.13f, 0.25f, 0);
			iv_shot = 1;
			iv_sx = iv_px;
			iv_sy = 880;
		}
	}
	if (iv_shot) {
		iv_sy -= 1300 * dt;
		if (iv_sy < 40 || iv_shield_hit(iv_sx, iv_sy))
			iv_shot = 0;
	}
	/* the bonus ship across the top */
	if (!iv_ufo && (iv_ufo_t -= dt) <= 0) {
		iv_ufo = frand() < 0.5f ? 1 : -1;
		for (int i = 0; i < 6; i++)
			tone(W_SINE, 700, 1100, 0.15f, 0.18f, i * 0.15f);
		iv_ufo_x = iv_ufo > 0 ? -100 : GBW + 4;
	}
	if (iv_ufo) {
		iv_ufo_x += iv_ufo * 260 * dt;
		if (iv_shot && iv_sy < 80 && iv_sx > iv_ufo_x && iv_sx < iv_ufo_x + 16 * IV_PX) {
			int pts = 50 * (1 + irand(6));
			char s[16];

			snprintf(s, sizeof(s), "+%d", pts);
			g_score += pts;
			pop_add(iv_ufo_x + 48, 110, 0xff6b6b, s);
			sfx_boom(0.5f);
			{
				static const float f[] = { 784, 1046.5f, 1318.5f };

				notes(W_SQUARE, f, 3, 0.07f, 0.1f, 0.25f);
			}
			p_emit(iv_ufo_x + 48, 60, 30, 0xff6b6b, 320, 4, 0.8f, 0, 1);
			iv_shot = 0;
			iv_ufo = 0;
		}
		if (iv_ufo_x < -120 || iv_ufo_x > GBW + 20)
			iv_ufo = 0;
		if (!iv_ufo)
			iv_ufo_t = 15 + frand() * 12;
	}
	for (int r = 0; r < IV_R; r++)
		for (int c = 0; c < IV_C; c++)
			if (iv_on[r][c]) {
				float x = iv_ox + c * 100, y = iv_oy + r * 70;

				minx = fminf(minx, x);
				maxx = fmaxf(maxx, x + 66);
				maxy = fmaxf(maxy, y + 48);
				if (iv_shot && iv_sx > x && iv_sx < x + 66 && iv_sy > y && iv_sy < y + 48) {
					iv_on[r][c] = 0;
					iv_left--;
					iv_shot = 0;
					g_score += 10 * (IV_R - r);
					iv_burst(x + 6, y + 3);
					tone(W_NOISE, 3200, 600, 0.16f, 0.4f, 0);
					p_emit(x + 33, y + 24, 14, iv_col(r), 260, 4, 0.6f, 0, 1);
				}
				/* invaders walking through a shield wear it away */
				if (y + 48 > IV_SHY)
					for (int b = 0; b < 4; b++)
						for (int yy = 0; yy < IV_SH; yy++)
							for (int xx = 0; xx < 22; xx++) {
								float sx = iv_shx(b) + xx * IV_PX, sy = IV_SHY + yy * IV_PX;

								if (sx + IV_PX > x && sx < x + 66 && sy + IV_PX > y && sy < y + 48)
									iv_sh[b][yy][xx] = 0;
							}
			}
	iv_ox += iv_dir * sp * dt;
	if ((iv_dir > 0 && maxx > GBW - 40) || (iv_dir < 0 && minx < 40)) {
		iv_dir = -iv_dir;
		iv_oy += 30;
	}
	if (iv_left && maxy > 880) {
		g_over = 1;
		return;
	}
	if (iv_cool <= 0 && iv_left) {
		int k = irand(IV_C);

		for (int r = IV_R - 1; r >= 0; r--)
			if (iv_on[r][k]) {
				for (int b = 0; b < IV_B; b++)
					if (!ib_on[b]) {
						ib_on[b] = 1;
						ib_x[b] = iv_ox + k * 100 + 33;
						ib_y[b] = iv_oy + r * 70 + 48;
						break;
					}
				break;
			}
		iv_cool = fmaxf(0.35f, 1.1f - 0.1f * iv_wave) * (0.5f + frand());
	}
	iv_cool -= dt;
	for (int b = 0; b < IV_B; b++)
		if (ib_on[b]) {
			ib_y[b] += 480 * dt;
			if (ib_y[b] > 940) {
				ib_on[b] = 0;
				p_emit(ib_x[b], 945, 4, 0xef9f27, 120, 2, 0.3f, 0, 1);
			} else if (iv_shield_hit(ib_x[b], ib_y[b] + 20)) {
				ib_on[b] = 0;
			} else if (iv_dead <= 0 && ib_y[b] + 20 > 890 && ib_y[b] < 938 && fabsf(ib_x[b] - iv_px) < 39) {
				ib_on[b] = 0;
				p_emit(iv_px, 910, 40, WHITE, 360, 4, 1, 0, 1);
				p_emit(iv_px, 910, 20, 0xef9f27, 280, 3, 0.8f, 0, 1);
				g_shake = 14;
				sfx_boom(0.8f);
				if (--iv_lives <= 0) {
					iv_dead = 99;
					g_over = 1;
					return;
				}
				iv_dead = 1.2f;
			}
		}
	if (!iv_left)
		iv_newwave();
}

static void iv_draw(void)
{
	for (int b = 0; b < 4; b++)
		for (int y = 0; y < IV_SH; y++)
			for (int x = 0; x < 22; x++)
				if (iv_sh[b][y][x])
					R(iv_shx(b) + x * IV_PX, IV_SHY + y * IV_PX, IV_PX, IV_PX, y < 2 ? 0x8fd65a : 0x5b8f2e);
	for (int r = 0; r < IV_R; r++)
		for (int c = 0; c < IV_C; c++)
			if (iv_on[r][c]) {
				const char *const *p = r == 0 ? iv_c[iv_frame] : r < 3 ? iv_b[iv_frame] : iv_a[iv_frame];

				PIX(p, 8, iv_ox + c * 100, iv_oy + r * 70, IV_PX, iv_col(r));
			}
	for (int i = 0; i < 8; i++)
		if (iv_boom_t[i] > 0)
			PIX(iv_boom, 7, iv_boom_x[i], iv_boom_y[i], IV_PX, WHITE);
	if (iv_ufo) {
		GLW(iv_ufo_x + 48, 60, 80, 0xff6b6b, 0.25f);
		PIX(iv_ufo_p, 7, iv_ufo_x, 40, IV_PX, 0xff6b6b);
	}
	for (int b = 0; b < IV_B; b++)
		if (ib_on[b]) {
			float x = ib_x[b], y = ib_y[b];
			int ph = (int)(g_time * 20) & 1;

			GLW(x, y + 10, 18, 0xef9f27, 0.35f);
			LINE(x - (ph ? 4 : -4), y, x + (ph ? 4 : -4), y + 7, 3, 0xfac775);
			LINE(x + (ph ? 4 : -4), y + 7, x - (ph ? 4 : -4), y + 14, 3, 0xfac775);
			LINE(x - (ph ? 4 : -4), y + 14, x, y + 20, 3, 0xfac775);
		}
	if (iv_shot) {
		GLW(iv_sx, iv_sy + 12, 22, 0x9fd8ff, 0.5f);
		R(iv_sx - 2.5f, iv_sy, 5, 24, WHITE);
	}
	if (iv_dead <= 0)
		PIX(iv_ship, 8, iv_px - 39, 890, IV_PX, WHITE);
	for (int i = 0; i < iv_lives - (iv_dead <= 0 ? 1 : 0) && i < 5; i++)
		PIX(iv_ship, 8, 40 + i * 50, 960, 3, 0xc9d1d9);
	{
		char s[24];

		snprintf(s, sizeof(s), "Wave %d", iv_wave);
		TR(&font_small, GBW - 40, 958, s, GREY);
	}
}

/* ---- 8. pong ------------------------------------------------------------------ */

#define PG_PH 160
#define PG_TRAIL 12
static float pg_ly, pg_ry, pg_bx, pg_by, pg_vx, pg_vy, pg_wait, pg_lf, pg_rf;
static float pg_tx[PG_TRAIL], pg_ty[PG_TRAIL];
static int pg_ls, pg_rs;

static void pg_bg(void)
{
	RRX(30, 30, GBW - 60, GBH - 60, 22, 0x0f151c, 0x0c1117, 1);
	RINGA(GBW / 2.0f, GBH / 2.0f, 110, 3, 0x232a35, 1);
	R(30, 30, GBW - 60, 3, 0x232a35);
	R(30, GBH - 33, GBW - 60, 3, 0x232a35);
	for (float y = 40; y < GBH - 40; y += 44)
		R(GBW / 2.0f - 3, y, 6, 24, 0x232a35);
}

static void pg_serve(int dir)
{
	float a = (frand() - 0.5f) * 0.9f;

	pg_bx = GBW / 2.0f;
	pg_by = GBH / 2.0f;
	pg_vx = dir * 620 * cosf(a);
	pg_vy = 620 * sinf(a);
	pg_wait = 1;
	for (int i = 0; i < PG_TRAIL; i++) {
		pg_tx[i] = pg_bx;
		pg_ty[i] = pg_by;
	}
}

static void pg_start(void)
{
	pg_ly = pg_ry = GBH / 2.0f - PG_PH / 2;
	pg_ls = pg_rs = 0;
	pg_serve(1);
}

static void pg_update(float dt)
{
	float target = pg_by - PG_PH / 2, aimax = 470 + 25 * pg_rs;

	pg_lf = fmaxf(0, pg_lf - dt * 3);
	pg_rf = fmaxf(0, pg_rf - dt * 3);
	pg_ly += ((kheld[K_D] ? 1 : 0) - (kheld[K_U] ? 1 : 0)) * 950 * dt;
	pg_ly = fmaxf(40, fminf(GBH - 40 - PG_PH, pg_ly));
	if (pg_vx > 0)
		pg_ry += fmaxf(-aimax * dt, fminf(aimax * dt, target - pg_ry));
	pg_ry = fmaxf(40, fminf(GBH - 40 - PG_PH, pg_ry));
	if (pg_wait > 0) {
		pg_wait -= dt;
		return;
	}
	pg_bx += pg_vx * dt;
	pg_by += pg_vy * dt;
	if (pg_by < 46 || pg_by > GBH - 46) {
		pg_vy = -pg_vy;
		pg_by = fmaxf(46, fminf(GBH - 46, pg_by));
		p_emit(pg_bx, pg_by < GBH / 2 ? 36 : GBH - 36, 5, 0xc9d1d9, 160, 2, 0.3f, 0, 1);
		sfx_blip(240, 0.35f);
	}
	if (pg_vx < 0 && pg_bx < 90 && pg_bx > 50 && pg_by > pg_ly - 10 && pg_by < pg_ly + PG_PH + 10) {
		float k = (pg_by - (pg_ly + PG_PH / 2)) / (PG_PH / 2), sp = fminf(hypotf(pg_vx, pg_vy) + 40, 1400);

		pg_vx = sp * cosf(k * 0.9f);
		pg_vy = sp * sinf(k * 0.9f);
		pg_lf = 1;
		g_score++;
		p_emit(84, pg_by, 14, 0x6fa8ff, 300, 3, 0.45f, 0, 1);
		sfx_blip(480, 0.4f);
	}
	if (pg_vx > 0 && pg_bx > GBW - 90 && pg_bx < GBW - 50 && pg_by > pg_ry - 10 && pg_by < pg_ry + PG_PH + 10) {
		float k = (pg_by - (pg_ry + PG_PH / 2)) / (PG_PH / 2), sp = fminf(hypotf(pg_vx, pg_vy) + 40, 1400);

		pg_vx = -sp * cosf(k * 0.9f);
		pg_vy = sp * sinf(k * 0.9f);
		pg_rf = 1;
		p_emit(GBW - 84, pg_by, 14, 0xff6b6b, 300, 3, 0.45f, 0, 1);
		sfx_blip(440, 0.4f);
	}
	for (int i = PG_TRAIL - 1; i > 0; i--) {
		pg_tx[i] = pg_tx[i - 1];
		pg_ty[i] = pg_ty[i - 1];
	}
	pg_tx[0] = pg_bx;
	pg_ty[0] = pg_by;
	if (pg_bx < 0) {
		pg_rs++;
		tone(W_TRI, 330, 110, 0.35f, 0.45f, 0);
		p_emit(40, pg_by, 30, 0xff6b6b, 380, 4, 0.8f, 0, 1);
		g_shake = 12;
		pg_serve(1);
	}
	if (pg_bx > GBW) {
		pg_ls++;
		g_score += 10;
		sfx_chime(659.3f);
		p_emit(GBW - 40, pg_by, 30, 0x6fa8ff, 380, 4, 0.8f, 0, 1);
		g_shake = 12;
		pg_serve(-1);
	}
	if (pg_ls >= 7 || pg_rs >= 7) {
		g_over = 1;
		g_msg = pg_ls >= 7 ? "You won" : "PS4 won";
	}
}

static void pg_paddle(float x, float y, uint32_t glow, float flash)
{
	GLW(x + 11, y + PG_PH / 2, 120, glow, 0.22f + 0.4f * flash);
	RRX(x, y, 22, PG_PH, 11, mix(WHITE, glow, 0.15f + 0.4f * flash), mix(0xb7c0cc, glow, 0.3f), 1);
	RRX(x + 5, y + 8, 5, PG_PH - 16, 2.5f, WHITE, WHITE, 0.5f);
}

static void pg_draw(void)
{
	char s[8];
	float sp = hypotf(pg_vx, pg_vy), hot = clampf((sp - 700) / 600);
	uint32_t bc = mix(WHITE, 0xfac775, hot);

	snprintf(s, sizeof(s), "%d", pg_ls);
	TC(&font_title, GBW / 2.0f - 120, 60, s, 0x9fc3ff);
	T(&font_small, GBW / 2.0f - 120 - text_w(&font_small, "You") / GS / 2, 125, "You", GREY);
	snprintf(s, sizeof(s), "%d", pg_rs);
	TC(&font_title, GBW / 2.0f + 120, 60, s, 0xffa3a3);
	T(&font_small, GBW / 2.0f + 120 - text_w(&font_small, "PS4") / GS / 2, 125, "PS4", GREY);
	pg_paddle(60, pg_ly, 0x367bf0, pg_lf);
	pg_paddle(GBW - 82, pg_ry, 0xe24b4a, pg_rf);
	if (pg_wait <= 0)
		for (int i = PG_TRAIL - 1; i > 0; i--)
			CIRCA(pg_tx[i], pg_ty[i], 12 - i * 0.7f, bc, 0.3f * (1 - i / (float)PG_TRAIL));
	if (pg_bx > 20 && pg_bx < GBW - 20) {
		GLW(pg_bx, pg_by, 56, bc, 0.3f + 0.25f * hot);
		CIRC(pg_bx, pg_by, 13, bc);
		CIRCA(pg_bx - 4, pg_by - 4, 4.5f, WHITE, 0.9f);
	}
	if (!g_over && pg_ls + pg_rs == 0 && g_time < 6)
		T(&font_small, -1, GBH - 80, "Up / Down to move, first to 7", GREY);
}

/* ---- 9. sudoku --------------------------------------------------------------- */

#define SU_C 98
#define SU_OX 56.0f
#define SU_OY 54.0f
#define SU_GIVENS 30
static signed char su_sol[81], su_cell[81], su_given[81], su_hint[81], su_got[81];
static int su_cx, su_cy, su_pad, su_pv, su_hints, su_mist;
static float su_t[81], su_clock, su_bad_t = -9;

static int su_mask(const signed char *g, int i)
{
	int r = i / 9, c = i % 9, br = r / 3 * 3, bc = c / 3 * 3, m = 0x3fe;

	for (int k = 0; k < 9; k++) {
		m &= ~(1 << g[r * 9 + k]);
		m &= ~(1 << g[k * 9 + c]);
		m &= ~(1 << g[(br + k / 3) * 9 + bc + k % 3]);
	}
	return m & 0x3fe;
}

/* Solves g in place (random order when rnd), most constrained cell first.
 * Returns the number of solutions found, at most lim. */
static int su_solve(signed char *g, int lim, int rnd)
{
	int best = -1, bm = 0, bn = 10, tot = 0, ord[9];

	for (int i = 0; i < 81; i++)
		if (!g[i]) {
			int m = su_mask(g, i), n = __builtin_popcount(m);

			if (!n)
				return 0;
			if (n < bn) {
				bn = n;
				best = i;
				bm = m;
				if (n == 1)
					break;
			}
		}
	if (best < 0)
		return 1;
	for (int k = 0; k < 9; k++)
		ord[k] = k + 1;
	if (rnd)
		for (int k = 8; k > 0; k--) {
			int j = irand(k + 1), t = ord[k];

			ord[k] = ord[j];
			ord[j] = t;
		}
	for (int k = 0; k < 9 && tot < lim; k++)
		if (bm & (1 << ord[k])) {
			g[best] = (signed char)ord[k];
			tot += su_solve(g, lim - tot, rnd);
			if (tot && lim == 1)
				return tot;	/* keep the solution */
		}
	g[best] = 0;
	return tot;
}

static void su_start(void)
{
	signed char tmp[81];
	int ord[81], givens = 81;

	memset(su_sol, 0, sizeof(su_sol));
	su_solve(su_sol, 1, 1);
	memcpy(su_cell, su_sol, sizeof(su_cell));
	for (int i = 0; i < 81; i++)
		ord[i] = i;
	for (int i = 80; i > 0; i--) {
		int j = irand(i + 1), t = ord[i];

		ord[i] = ord[j];
		ord[j] = t;
	}
	/* Take numbers away while the puzzle keeps exactly one solution. */
	for (int k = 0; k < 81 && givens > SU_GIVENS; k++) {
		int i = ord[k], v = su_cell[i];

		su_cell[i] = 0;
		memcpy(tmp, su_cell, sizeof(tmp));
		if (su_solve(tmp, 2, 0) != 1)
			su_cell[i] = (signed char)v;
		else
			givens--;
	}
	for (int i = 0; i < 81; i++) {
		su_given[i] = su_cell[i] != 0;
		su_t[i] = -9;
	}
	memset(su_hint, 0, sizeof(su_hint));
	memset(su_got, 0, sizeof(su_got));
	su_cx = su_cy = 4;
	su_pad = 0;
	su_pv = 4;
	su_hints = su_mist = 0;
	su_clock = 0;
	su_bad_t = -9;
}

static float su_x(int c) { return SU_OX + c * SU_C + SU_C / 2.0f; }
static float su_y(int r) { return SU_OY + r * SU_C + SU_C / 2.0f; }

static void su_check_done(void)
{
	for (int i = 0; i < 81; i++)
		if (su_cell[i] != su_sol[i])
			return;
	g_over = 1;
	g_msg = "Solved!";
	g_score += 300 > (int)su_clock / 4 ? 300 - (int)su_clock / 4 : 0;
	for (int r = 0; r < 9; r++)
		for (int c = 0; c < 9; c++)
			su_t[r * 9 + c] = g_time + 0.04f * (r + c);
	for (int i = 0; i < 6; i++)
		p_emit(140 + i * 150, 260, 18, i & 1 ? 0x5dcaa5 : 0xfac775, 420, 4, 1.6f, 500, 0);
}

static void su_put(int i, int v)
{
	su_cell[i] = (signed char)v;
	su_t[i] = g_time;
	if (!v) {
		tone(W_NOISE, 2200, 1200, 0.05f, 0.25f, 0);
		return;
	}
	if (v != su_sol[i]) {
		sfx_buzz();
		su_mist++;
		su_bad_t = g_time;
		g_shake = 6;
		return;
	}
	if (!su_got[i]) {
		su_got[i] = 1;
		g_score += 10;
	}
	p_emit(su_x(i % 9), su_y(i / 9), 12, 0x79b8ff, 200, 3, 0.45f, 0, 1);
	tone(W_TRI, 880, 880, 0.09f, 0.4f, 0);
	tone(W_SINE, 1760, 1760, 0.12f, 0.15f, 0);
	/* A finished row, column or box sparkles. */
	{
		int r = i / 9, c = i % 9, br = r / 3 * 3, bc = c / 3 * 3, okr = 1, okc = 1, okb = 1;

		for (int k = 0; k < 9; k++) {
			okr &= su_cell[r * 9 + k] == su_sol[r * 9 + k];
			okc &= su_cell[k * 9 + c] == su_sol[k * 9 + c];
			okb &= su_cell[(br + k / 3) * 9 + bc + k % 3] == su_sol[(br + k / 3) * 9 + bc + k % 3];
		}
		for (int k = 0; k < 9; k++) {
			if (okr) su_t[r * 9 + k] = g_time + 0.03f * abs(k - c);
			if (okc) su_t[k * 9 + c] = g_time + 0.03f * abs(k - r);
			if (okb) su_t[(br + k / 3) * 9 + bc + k % 3] = g_time + 0.03f * k;
		}
		if (okr || okc || okb) {
			static const float f[] = { 659.3f, 784, 1046.5f };

			g_score += 20 * (okr + okc + okb);
			notes(W_SINE, f, 3, 0.07f, 0.25f, 0.4f);
		}
	}
	su_check_done();
}

static void su_update(float dt)
{
	int i = su_cy * 9 + su_cx;

	su_clock += dt;
	if (su_pad) {
		if (kpr[K_L] && su_pv % 3) su_pv--;
		if (kpr[K_R] && su_pv % 3 < 2) su_pv++;
		if (kpr[K_U] && su_pv >= 3) su_pv -= 3;
		if (kpr[K_D] && su_pv < 6) su_pv += 3;
		if (kpr[K_SQ] || kpr[K_TRI])
			su_pad = 0;
		if (kpr[K_X]) {
			su_pad = 0;
			su_put(i, su_pv + 1);
		}
		return;
	}
	if (kpr[K_L] && su_cx > 0) su_cx--;
	if (kpr[K_R] && su_cx < 8) su_cx++;
	if (kpr[K_U] && su_cy > 0) su_cy--;
	if (kpr[K_D] && su_cy < 8) su_cy++;
	i = su_cy * 9 + su_cx;
	if (su_given[i] || su_hint[i])
		return;
	if (kpr[K_X]) {
		sfx_blip(700, 0.2f);
		su_pad = 1;
		if (su_cell[i])
			su_pv = su_cell[i] - 1;
	} else if (kpr[K_SQ] && su_cell[i]) {
		su_put(i, 0);
	} else if (kpr[K_TRI] && su_cell[i] != su_sol[i]) {
		su_hint[i] = 1;
		su_hints++;
		sfx_chime(523.3f);
		su_got[i] = 1;
		su_cell[i] = su_sol[i];
		su_t[i] = g_time;
		p_emit(su_x(su_cx), su_y(su_cy), 16, 0x5dcaa5, 220, 3, 0.5f, 0, 1);
		su_check_done();
	}
}

static void su_bg(void)
{
	float w = 9 * SU_C;

	RRX(SU_OX - 18, SU_OY - 18, w + 36, w + 36, 18, 0x2a3341, 0x1a212b, 1);
	RRX(SU_OX - 6, SU_OY - 6, w + 12, w + 12, 10, 0x0b0f14, 0x0b0f14, 1);
	for (int r = 0; r < 9; r++)
		for (int c = 0; c < 9; c++) {
			int alt = ((r / 3) + (c / 3)) & 1;

			RRX(SU_OX + c * SU_C + 2, SU_OY + r * SU_C + 2, SU_C - 4, SU_C - 4, 6,
			    alt ? 0x1d2530 : 0x19212b, alt ? 0x18202a : 0x151c25, 1);
		}
	RRX(980, SU_OY - 18, 300, w + 36, 16, 0x161d26, 0x121820, 1);
}

static void su_draw(void)
{
	static const uint32_t bars[9] = { 0x6fa8ff, 0x8fd65a, 0xff6b6b, 0xb9a4ff, 0xff9a52,
					  0x5dcaa5, 0xfac775, 0xf08fc0, 0x7fd3e6 };
	int ci = su_cy * 9 + su_cx, cv = su_cell[ci], left[10] = { 0 };
	float pulse = 0.5f + 0.5f * sinf(g_time * 5);
	char s[48];

	for (int i = 0; i < 81; i++)
		if (su_cell[i] == su_sol[i])
			left[su_sol[i]]++;
	/* highlights: row, column, box of the cursor, and the same number */
	for (int i = 0; i < 81; i++) {
		int r = i / 9, c = i % 9;
		float x = SU_OX + c * SU_C + 2, y = SU_OY + r * SU_C + 2;
		int near = !g_over && (r == su_cy || c == su_cx || (r / 3 == su_cy / 3 && c / 3 == su_cx / 3));

		if (near)
			RRX(x, y, SU_C - 4, SU_C - 4, 6, 0x24324a, 0x1f2b40, 0.75f);
		if (!g_over && cv && su_cell[i] == cv && i != ci)
			RRX(x, y, SU_C - 4, SU_C - 4, 6, 0x2d4f86, 0x26446f, 0.85f);
		if (su_cell[i] && su_cell[i] != su_sol[i])
			RRX(x, y, SU_C - 4, SU_C - 4, 6, 0x5a2328, 0x431b1f, 0.9f);
		float q = (g_time - su_t[i]) / 0.5f;

		if (q >= 0 && q < 1 && su_cell[i] == su_sol[i])
			RRX(x, y, SU_C - 4, SU_C - 4, 6, 0x6fa8ff, 0x367bf0, 0.45f * (1 - q));
	}
	/* box lines */
	for (int k = 1; k < 3; k++) {
		R(SU_OX + k * 3 * SU_C - 3, SU_OY, 6, 9 * SU_C, 0x5b6b82);
		R(SU_OX, SU_OY + k * 3 * SU_C - 3, 9 * SU_C, 6, 0x5b6b82);
	}
	for (int i = 0; i < 81; i++) {
		int v = su_cell[i];
		uint32_t col;

		if (!v)
			continue;
		col = su_given[i] ? 0xe6edf3 : su_hint[i] ? 0x5dcaa5 : v != su_sol[i] ? 0xff6b6b : 0x79b8ff;
		if (g_over)
			col = mix(col, bars[v - 1], clampf((g_time - su_t[i]) / 0.3f) * 0.8f);
		s[0] = (char)('0' + v);
		s[1] = 0;
		TC(&font_title, su_x(i % 9), su_y(i / 9) - font_title.height / GS / 2, s, col);
	}
	if (!g_over) {
		float x = SU_OX + su_cx * SU_C, y = SU_OY + su_cy * SU_C;
		uint32_t c = mix(ACCENT, WHITE, 0.3f * pulse);

		GLW(x + SU_C / 2.0f, y + SU_C / 2.0f, 80, ACCENT, 0.12f + 0.08f * pulse);
		R(x, y, SU_C, 5, c);
		R(x, y + SU_C - 5, SU_C, 5, c);
		R(x, y, 5, SU_C, c);
		R(x + SU_C - 5, y, 5, SU_C, c);
	}
	/* number pad next to the cell */
	if (su_pad && !g_over) {
		float pw = 3 * 76 + 24, px = su_x(su_cx) + SU_C / 2.0f + 14, py = su_y(su_cy) - pw / 2;

		if (px + pw > 9 * SU_C + SU_OX + 10)
			px = su_x(su_cx) - SU_C / 2.0f - 14 - pw;
		py = fmaxf(SU_OY - 10, fminf(py, SU_OY + 9 * SU_C + 10 - pw));
		RRX(px + 8, py + 12, pw, pw, 22, 0x000000, 0x000000, 0.45f);
		RRX(px - 3, py - 3, pw + 6, pw + 6, 24, 0x4b5a70, 0x2f3a4a, 1);
		RRX(px, py, pw, pw, 22, 0x1f2836, 0x161d27, 1);
		for (int k = 0; k < 9; k++) {
			float bx = px + 12 + (k % 3) * 76, by = py + 12 + (k / 3) * 76;
			int sel = k == su_pv, full = left[k + 1] >= 9;

			if (sel) {
				GLW(bx + 36, by + 36, 60, ACCENT, 0.3f);
				RRX(bx, by, 72, 72, 14, mix(ACCENT, WHITE, 0.2f), ACCENT, 1);
			} else {
				RRX(bx, by, 72, 72, 14, 0x2b3646, 0x232c3a, 1);
			}
			s[0] = (char)('1' + k);
			s[1] = 0;
			TC(&font_title, bx + 36, by + 36 - font_title.height / GS / 2, s,
			   sel ? WHITE : full ? 0x4a5566 : 0xc9d1d9);
		}
	}
	/* side card */
	{
		int t = (int)su_clock;
		float y = SU_OY + 8;

		T(&font_bold, 1004, y, "Sudoku", WHITE);
		snprintf(s, sizeof(s), "%d:%02d", t / 60, t % 60);
		TR(&font_bold, 1256, y, s, 0xc9d1d9);
		y += 70;
		snprintf(s, sizeof(s), "Mistakes  %d", su_mist);
		T(&font_small, 1004, y, s, g_time - su_bad_t < 0.6f ? 0xff6b6b : GREY);
		snprintf(s, sizeof(s), "Hints  %d", su_hints);
		TR(&font_small, 1256, y, s, GREY);
		y += 64;
		for (int k = 0; k < 9; k++) {
			float bx = 1004 + (k % 3) * 86, by = y + (k / 3) * 104;
			int n = left[k + 1];

			RRX(bx, by, 76, 90, 14, n >= 9 ? 0x17301f : 0x1e2733, n >= 9 ? 0x132619 : 0x1a222d, 1);
			s[0] = (char)('1' + k);
			s[1] = 0;
			TC(&font_bold, bx + 38, by + 10, s, n >= 9 ? 0x5dcaa5 : WHITE);
			RR(bx + 12, by + 66, 52, 8, 4, 0x2a3341);
			if (n)
				RR(bx + 12, by + 66, 52 * n / 9.0f, 8, 4, n >= 9 ? 0x5dcaa5 : bars[k]);
		}
		y += 3 * 104 + 30;
		if (!g_over) {
			const char *h[4] = { "X  write a number", "Square  rub out", "Triangle  hint", "" };

			if (su_pad) {
				h[0] = "X  put it in";
				h[1] = "Square  close";
				h[2] = "";
			}
			for (int k = 0; k < 3; k++)
				if (*h[k])
					TC(&font_small, 1130, y + k * 34, h[k], GREY);
		}
	}
}

/* ---- 10. checkers ------------------------------------------------------------ */

/* English rules: men move forward one square, kings both ways; jumping is a
 * must and goes on as long as it can; a man that reaches the far row becomes a
 * king and the move ends there. You are red at the bottom, the PS4 is black. */
#define KC_S 104
#define KC_OX 86
#define KC_OY 79
typedef struct { signed char p[13], np, c[12], nc; } KMove;
static signed char kc_b[64];		/* 1 your man, 2 your king, 3 PS4 man, 4 PS4 king */
static KMove kc_mv[64];
static int kc_n, kc_side, kc_cx, kc_cy, kc_quiet, kc_lf = -1, kc_lt = -1;
static signed char kc_sel[13];
static int kc_seln;
static KMove kc_am;			/* the move being shown */
static signed char kc_ap, kc_acap[12];
static float kc_at = 99, kc_wait;

static int kc_own(int p) { return p ? (p <= 2 ? 1 : 2) : 0; }
static int kc_isking(int p) { return p == 2 || p == 4; }
static float kc_x(int sq) { return KC_OX + (sq & 7) * KC_S + KC_S / 2.0f; }
static float kc_y(int sq) { return KC_OY + (sq >> 3) * KC_S + KC_S / 2.0f; }

static void kc_jumps(signed char *b, int sq, int p, KMove *cur, KMove *out, int *n)
{
	static const int dr[4] = { -1, -1, 1, 1 }, df[4] = { -1, 1, -1, 1 };
	int me = kc_own(p), found = 0;

	for (int d = 0; d < 4; d++) {
		int r = sq >> 3, f = sq & 7, tr = r + 2 * dr[d], tf = f + 2 * df[d];

		if (!kc_isking(p) && dr[d] != (me == 1 ? -1 : 1))
			continue;
		if (tr < 0 || tr > 7 || tf < 0 || tf > 7)
			continue;
		int m = (r + dr[d]) * 8 + f + df[d], t = tr * 8 + tf;

		if (kc_own(b[m]) != 3 - me || b[t])
			continue;
		found = 1;
		signed char cp = b[m];
		int promo = !kc_isking(p) && tr == (me == 1 ? 0 : 7), np = promo ? p + 1 : p;

		b[m] = 0;
		b[sq] = 0;
		b[t] = (signed char)np;
		cur->p[(int)cur->np++] = (signed char)t;
		cur->c[(int)cur->nc++] = (signed char)m;
		if (promo || cur->nc >= 12) {
			if (*n < 64)
				out[(*n)++] = *cur;
		} else {
			kc_jumps(b, t, np, cur, out, n);
		}
		cur->np--;
		cur->nc--;
		b[t] = 0;
		b[sq] = (signed char)p;
		b[m] = cp;
	}
	if (!found && cur->nc && *n < 64)
		out[(*n)++] = *cur;
}

static int kc_gen(signed char *b, int side, KMove *out)
{
	int n = 0;

	for (int sq = 0; sq < 64; sq++)
		if (kc_own(b[sq]) == side) {
			KMove cur = { { (signed char)sq }, 1, { 0 }, 0 };

			kc_jumps(b, sq, b[sq], &cur, out, &n);
		}
	if (n)
		return n;
	for (int sq = 0; sq < 64; sq++) {
		int p = b[sq], r = sq >> 3, f = sq & 7;

		if (kc_own(p) != side)
			continue;
		for (int d = 0; d < 4; d++) {
			int dr = d < 2 ? -1 : 1, df = d & 1 ? 1 : -1;

			if (!kc_isking(p) && dr != (side == 1 ? -1 : 1))
				continue;
			if (r + dr < 0 || r + dr > 7 || f + df < 0 || f + df > 7 || b[(r + dr) * 8 + f + df])
				continue;
			if (n < 64) {
				KMove m = { { (signed char)sq, (signed char)((r + dr) * 8 + f + df) }, 2, { 0 }, 0 };

				out[n++] = m;
			}
		}
	}
	return n;
}

static void kc_apply(signed char *b, const KMove *m)
{
	int p = b[(int)m->p[0]], t = m->p[m->np - 1];

	b[(int)m->p[0]] = 0;
	for (int i = 0; i < m->nc; i++)
		b[(int)m->c[i]] = 0;
	if (!kc_isking(p) && (t >> 3) == (kc_own(p) == 1 ? 0 : 7))
		p++;
	b[t] = (signed char)p;
}

static int kc_eval(const signed char *b, int me)
{
	int s = 0;

	for (int sq = 0; sq < 64; sq++) {
		int p = b[sq], r = sq >> 3, f = sq & 7, v;

		if (!p)
			continue;
		if (kc_isking(p))
			v = 165 + (f > 1 && f < 6 && r > 1 && r < 6 ? 6 : 0);
		else
			v = 100 + 4 * (kc_own(p) == 1 ? 7 - r : r) + (r == (kc_own(p) == 1 ? 7 : 0) ? 8 : 0);
		s += kc_own(p) == me ? v : -v;
	}
	return s;
}

static double kc_deadline;
static long kc_nodes;
static int kc_abort;

static int kc_search(signed char *b, int me, int depth, int a, int be, int ply)
{
	KMove mv[64];
	int n;

	if ((++kc_nodes & 511) == 0 && now_s() > kc_deadline)
		kc_abort = 1;
	if (kc_abort)
		return 0;
	n = kc_gen(b, me, mv);
	if (!n)
		return -100000 + ply;
	if ((depth <= 0 && !mv[0].nc) || ply > 40)
		return kc_eval(b, me);
	for (int i = 0; i < n; i++) {
		signed char c[64];

		memcpy(c, b, 64);
		kc_apply(c, &mv[i]);
		int v = -kc_search(c, 3 - me, depth - 1, -be, -a, ply + 1);

		if (v > a)
			a = v;
		if (a >= be)
			break;
	}
	return a;
}

/* Deeper and deeper until 0.9 s are used; the last full depth decides. */
static int kc_best(const signed char *b0, KMove *best)
{
	KMove mv[64];
	signed char b[64];
	int n;

	memcpy(b, b0, 64);
	n = kc_gen(b, 2, mv);
	if (!n)
		return 0;
	*best = mv[irand(n)];
	kc_abort = 0;
	kc_nodes = 0;
	kc_deadline = now_s() + 0.9;
	for (int depth = 1; depth <= 24 && n > 1; depth++) {
		int bi = -1, bv = -10000000;

		for (int i = 0; i < n && !kc_abort; i++) {
			signed char c[64];

			memcpy(c, b, 64);
			kc_apply(c, &mv[i]);
			int v = -kc_search(c, 1, depth - 1, -1000000, 1000000, 1) * 4 + irand(4);

			if (v > bv) {
				bv = v;
				bi = i;
			}
		}
		if (kc_abort)
			break;
		*best = mv[bi];
		if (bv > 4 * 90000)
			break;		/* a sure win */
	}
	return 1;
}

static pthread_t kc_th;
static volatile int kc_busy, kc_ready;
static signed char kc_tb[64];
static KMove kc_tmove;
static int kc_tok, kc_gen_n, kc_tgen;

static void *kc_think(void *arg)
{
	(void)arg;
	kc_tok = kc_best(kc_tb, &kc_tmove);
	kc_ready = 1;
	kc_busy = 0;
	return NULL;
}

static void kc_start(void)
{
	memset(kc_b, 0, sizeof(kc_b));
	for (int sq = 0; sq < 64; sq++)
		if (((sq >> 3) + (sq & 7)) & 1) {
			if (sq < 24)
				kc_b[sq] = 3;
			else if (sq >= 40)
				kc_b[sq] = 1;
		}
	kc_side = 1;
	kc_n = kc_gen(kc_b, 1, kc_mv);
	kc_cx = 2;
	kc_cy = 5;
	kc_seln = 0;
	kc_quiet = 0;
	kc_lf = kc_lt = -1;
	kc_at = 99;
	kc_wait = 0;
	kc_gen_n++;
	kc_ready = 0;
}

static float kc_anim_len(void) { return kc_at < 99 ? 0.2f * (kc_am.np - 1) : 0; }

static void kc_play(const KMove *m, int show)
{
	int p = kc_b[(int)m->p[0]], t = m->p[m->np - 1], was_king = kc_isking(p);

	kc_am = *m;
	kc_ap = (signed char)p;
	for (int i = 0; i < m->nc; i++) {
		kc_acap[i] = kc_b[(int)m->c[i]];
		p_emit(kc_x(m->c[i]), kc_y(m->c[i]), 22, kc_own(kc_acap[i]) == 1 ? 0xd2433a : 0x3a3f48,
		       260, 4.5f, 0.7f, 0, 0);
	}
	kc_at = show ? 0 : 99;
	if (show) {			/* one click per step of the shown move */
		for (int i = 1; i < m->np; i++) {
			tone(W_NOISE, 5200, 2400, 0.025f, 0.5f, 0.2f * i - 0.02f);
			tone(W_SINE, 210, 90, 0.07f, 0.8f, 0.2f * i - 0.02f);
		}
	} else {
		sfx_click();
	}
	for (int i = 0; i < m->nc; i++)
		tone(W_NOISE, 2600, 500, 0.14f, 0.4f, (show ? 0.2f * (i + 1) : 0.05f + 0.08f * i));
	kc_apply(kc_b, m);
	kc_lf = m->p[0];
	kc_lt = t;
	kc_seln = 0;
	kc_quiet = m->nc || !kc_isking(p) ? 0 : kc_quiet + 1;
	if (kc_side == 1) {
		g_score += 10 * m->nc;
		if (m->nc >= 2) {
			char s[16];

			snprintf(s, sizeof(s), "x%d", m->nc);
			pop_add(kc_x(t), kc_y(t) - 50, 0xfac775, s);
		}
	}
	if (!was_king && kc_isking(kc_b[t])) {
		p_emit(kc_x(t), kc_y(t), 20, 0xf2c84b, 240, 3, 0.7f, 0, 1);
		pop_add(kc_x(t), kc_y(t) - 50, 0xf2c84b, "King");
		sfx_chime(987.8f);
		if (kc_side == 1)
			g_score += 20;
	}
	kc_side = 3 - kc_side;
	kc_n = kc_gen(kc_b, kc_side, kc_mv);
	kc_wait = 0.35f;
	if (!kc_n) {
		g_over = 1;
		g_msg = kc_side == 2 ? "You won" : "PS4 won";
		if (kc_side == 2) {
			g_score += 100;
			for (int i = 0; i < 6; i++)
				p_emit(140 + i * 150, 260, 18, i & 1 ? 0x5dcaa5 : 0xfac775, 420, 4, 1.6f, 500, 0);
		}
	} else if (kc_quiet >= 50) {
		g_over = 1;
		g_msg = "Draw";
	}
}

static void kc_update(float dt)
{
	if (kc_at < 99)
		kc_at += dt;
	kc_wait = fmaxf(0, kc_wait - dt);
	if (kc_ready) {
		kc_ready = 0;
		if (kc_tgen == kc_gen_n && kc_side == 2 && !g_over && kc_tok)
			kc_play(&kc_tmove, 1);
	}
	if (kc_side == 2) {
		if (!kc_busy && !kc_ready && !g_over && kc_wait <= 0 && kc_at >= kc_anim_len()) {
			pthread_attr_t at;

			memcpy(kc_tb, kc_b, 64);
			kc_tgen = kc_gen_n;
			kc_busy = 1;
			pthread_attr_init(&at);
			pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
			if (pthread_create(&kc_th, &at, kc_think, NULL)) {
				KMove m;

				kc_busy = 0;
				if (kc_best(kc_b, &m))
					kc_play(&m, 1);
			}
			pthread_attr_destroy(&at);
		}
		return;
	}
	if (kc_at < kc_anim_len())
		return;
	if (kpr[K_L] && kc_cx > 0) kc_cx--;
	if (kpr[K_R] && kc_cx < 7) kc_cx++;
	if (kpr[K_U] && kc_cy > 0) kc_cy--;
	if (kpr[K_D] && kc_cy < 7) kc_cy++;
	if (kpr[K_SQ] || kpr[K_TRI])
		kc_seln = 0;
	if (!kpr[K_X])
		return;
	int sq = kc_cy * 8 + kc_cx, starts = 0, steps = 0;

	for (int i = 0; i < kc_n; i++)
		starts += kc_mv[i].p[0] == sq;
	if (kc_seln <= 1 && kc_own(kc_b[sq]) == 1) {
		if (starts) {
			kc_seln = kc_seln == 1 && kc_sel[0] == sq ? 0 : 1;
			sfx_blip(kc_seln ? 760 : 500, 0.2f);
			kc_sel[0] = (signed char)sq;
		} else {
			kc_seln = 0;
			g_shake = 4;
			sfx_buzz();
			if (kc_n && kc_mv[0].nc)
				pop_add(kc_x(sq), kc_y(sq) - 50, 0xff6b6b, "You must jump");
		}
		return;
	}
	if (!kc_seln)
		return;
	for (int i = 0; i < kc_n; i++) {
		const KMove *m = &kc_mv[i];

		if (m->np <= kc_seln || memcmp(m->p, kc_sel, kc_seln) || m->p[kc_seln] != sq)
			continue;
		steps++;
		if (m->np == kc_seln + 1) {
			kc_play(m, 0);
			return;
		}
	}
	if (steps) {
		kc_sel[kc_seln++] = (signed char)sq;	/* more jumps to come */
		sfx_click();
		tone(W_NOISE, 2600, 500, 0.14f, 0.4f, 0.05f);
		p_emit(kc_x(sq), kc_y(sq), 10, 0xfac775, 200, 3, 0.4f, 0, 1);
	} else {
		g_shake = 4;
	}
}

static void kc_bg(void)
{
	RRX(KC_OX - 22, KC_OY - 22, 8 * KC_S + 44, 8 * KC_S + 44, 14, 0x5a3b24, 0x2e1d10, 1);
	R(KC_OX - 4, KC_OY - 4, 8 * KC_S + 8, 8 * KC_S + 8, 0x1c120a);
	for (int sq = 0; sq < 64; sq++) {
		float x = KC_OX + (sq & 7) * KC_S, y = KC_OY + (sq >> 3) * KC_S;

		if (((sq >> 3) + (sq & 7)) & 1)
			RRX(x, y, KC_S, KC_S, 0, 0x2f6a4a, 0x235a3d, 1);
		else
			RRX(x, y, KC_S, KC_S, 0, 0xf1e6cd, 0xe2d3b3, 1);
	}
	RRX(980, KC_OY - 22, 300, 8 * KC_S + 44, 16, 0x161d26, 0x121820, 1);
}

static void kc_piece(float cx, float cy, float r, int p)
{
	int me = kc_own(p);
	uint32_t top = me == 1 ? 0xd2433a : 0x2b2f36, side = me == 1 ? 0x8a221c : 0x101215;
	uint32_t rim = me == 1 ? 0xec6f64 : 0x50565f;

	CIRCA(cx + 3, cy + 10, r, 0x000000, 0.35f);
	CIRC(cx, cy + 6, r, side);
	CIRC(cx, cy, r, top);
	RINGA(cx, cy, r - 7, 3, rim, 0.9f);
	RINGA(cx, cy, r - 15, 2, side, 0.6f);
	GLW(cx - r * 0.35f, cy - r * 0.4f, r * 0.6f, WHITE, me == 1 ? 0.2f : 0.12f);
	if (kc_isking(p)) {
		float k = r / 42, c[14] = { cx - 18 * k, cy + 6 * k, cx - 21 * k, cy - 12 * k, cx - 9 * k, cy - 2 * k,
					   cx, cy - 17 * k, cx + 9 * k, cy - 2 * k, cx + 21 * k, cy - 12 * k,
					   cx + 18 * k, cy + 6 * k };

		FILLPOLY(c, 7, 0xf2c84b, 1);
		RRX(cx - 18 * k, cy + 5 * k, 36 * k, 8 * k, 2 * k, 0xf2c84b, 0xc99a2e, 1);
		CIRC(cx - 21 * k, cy - 13 * k, 3 * k, 0xffe08a);
		CIRC(cx, cy - 18 * k, 3 * k, 0xffe08a);
		CIRC(cx + 21 * k, cy - 13 * k, 3 * k, 0xffe08a);
	}
}

static void kc_side_card(const char *who, int me, float y)
{
	char s[16];
	int n = 0, k = 0;

	for (int i = 0; i < 64; i++)
		if (kc_own(kc_b[i]) == me) {
			n++;
			k += kc_isking(kc_b[i]);
		}
	kc_piece(1024, y + 22, 20, me == 1 ? 1 : 3);
	T(&font_bold, 1056, y, who, WHITE);
	snprintf(s, sizeof(s), "%d", n);
	TR(&font_title, 1256, y - 12, s, WHITE);
	if (k) {
		snprintf(s, sizeof(s), "%d king%s", k, k > 1 ? "s" : "");
		T(&font_small, 1056, y + 44, s, 0xf2c84b);
	}
}

static void kc_draw(void)
{
	float pulse = 0.5f + 0.5f * sinf(g_time * 5), al = kc_anim_len();
	int anim = kc_at < al, from = kc_seln ? kc_sel[0] : -1, at = kc_seln ? kc_sel[kc_seln - 1] : -1;
	int jumped[64] = { 0 };

	if (kc_lf >= 0 && !g_over) {
		RA(KC_OX + (kc_lf & 7) * KC_S, KC_OY + (kc_lf >> 3) * KC_S, KC_S, KC_S, 0xf2c84b, 0.25f);
		RA(KC_OX + (kc_lt & 7) * KC_S, KC_OY + (kc_lt >> 3) * KC_S, KC_S, KC_S, 0xf2c84b, 0.35f);
	}
	/* pieces already jumped in a move you are still making */
	for (int i = 0; i < kc_n && kc_seln > 1; i++)
		if (!memcmp(kc_mv[i].p, kc_sel, kc_seln))
			for (int j = 0; j < kc_seln - 1; j++)
				jumped[(int)kc_mv[i].c[j]] = 1;
	if (kc_seln)
		RA(KC_OX + (at & 7) * KC_S, KC_OY + (at >> 3) * KC_S, KC_S, KC_S, 0x367bf0, 0.45f);
	for (int sq = 0; sq < 64; sq++) {
		if (!kc_b[sq] || sq == from || (anim && sq == kc_am.p[kc_am.np - 1]))
			continue;
		kc_piece(kc_x(sq), kc_y(sq), 40, kc_b[sq]);
		if (jumped[sq])
			CIRCA(kc_x(sq), kc_y(sq), 44, 0x235a3d, 0.6f);
	}
	if (kc_seln)
		kc_piece(kc_x(at), kc_y(at) - 6, 42, kc_b[from]);
	if (anim) {
		float u = kc_at / 0.2f;
		int seg = (int)u;
		float k = ease(u - seg);
		int a = kc_am.p[seg], b = kc_am.p[seg + 1];

		for (int i = seg; i < kc_am.nc; i++)
			kc_piece(kc_x(kc_am.c[i]), kc_y(kc_am.c[i]), 40, kc_acap[i]);
		kc_piece(kc_x(a) + (kc_x(b) - kc_x(a)) * k, kc_y(a) + (kc_y(b) - kc_y(a)) * k - sinf(k * 3.14159f) * 22,
			 42, kc_ap);
	}
	/* where the picked-up piece can go, or which pieces can move */
	if (!g_over && kc_side == 1 && !anim) {
		for (int i = 0; i < kc_n; i++) {
			const KMove *m = &kc_mv[i];

			if (kc_seln && m->np > kc_seln && !memcmp(m->p, kc_sel, kc_seln))
				CIRCA(kc_x(m->p[kc_seln]), kc_y(m->p[kc_seln]), 14, 0x0e2a1c, 0.6f);
			else if (!kc_seln)
				RINGA(kc_x(m->p[0]), kc_y(m->p[0]) - 1, 43, 3, m->nc ? 0xfac775 : ACCENT, 0.35f + 0.3f * pulse);
		}
		float x = KC_OX + kc_cx * KC_S, y = KC_OY + kc_cy * KC_S;
		uint32_t c = mix(ACCENT, WHITE, 0.3f * pulse);

		R(x, y, KC_S, 5, c);
		R(x, y + KC_S - 5, KC_S, 5, c);
		R(x, y, 5, KC_S, c);
		R(x + KC_S - 5, y, 5, KC_S, c);
	}
	kc_side_card("PS4", 2, KC_OY + 4);
	kc_side_card("You", 1, KC_OY + 8 * KC_S - 80);
	{
		int must = !g_over && kc_side == 1 && kc_n && kc_mv[0].nc;
		const char *st = g_over ? "Game over" : kc_side == 2 ? "PS4 is thinking" : must ? "You must jump" : "Your move";
		uint32_t dot = g_over ? GREY : kc_side == 2 ? 0xfac775 : must ? 0xff9a52 : 0x5dcaa5;
		float y = KC_OY + 130;

		RRX(1000, y, 260, 62, 14, 0x1e2733, 0x1a222d, 1);
		CIRC(1030, y + 31, 8, dot);
		if (kc_side == 2 && !g_over)
			GLW(1030, y + 31, 26, dot, 0.4f * pulse);
		T(&font_body, 1050, y + 13, st, WHITE);
		if (!g_over) {
			TC(&font_small, 1130, KC_OY + 8 * KC_S - 230, "X  pick up / move", GREY);
			TC(&font_small, 1130, KC_OY + 8 * KC_S - 196, "Square  cancel", GREY);
		}
	}
}

/* ---- the list -------------------------------------------------------------- */

struct game {
	const char *name;
	void (*start)(void);
	void (*update)(float);
	void (*draw)(void);
	void (*bg)(void);	/* drawn once into the cached background */
};

static const struct game games[10] = {
	{ "Snake", sn_start, sn_update, sn_draw, sn_bg },
	{ "Brick breaker", bk_start, bk_update, bk_draw, bk_bg },
	{ "Chess", ch_start, ch_update, ch_draw, ch_bg },
	{ "Asteroids", as_start, as_update, as_draw, as_bg },
	{ "2048 tiles", tl_start, tl_update, tl_draw, tl_bg },
	{ "Mines", mn_start, mn_update, mn_draw, mn_bg },
	{ "Invaders", iv_start, iv_update, iv_draw, iv_bg },
	{ "Pong", pg_start, pg_update, pg_draw, pg_bg },
	{ "Sudoku", su_start, su_update, su_draw, su_bg },
	{ "Checkers", kc_start, kc_update, kc_draw, kc_bg },
};

/* Static parts of the playing screen: background, game box, panel texts. */
static uint32_t *g_static;
static int g_static_ok = 0, g_static_game = -1;

static void build_static(void)
{
	g_origin(0, 0, 1920);
	fill_bg();
	RR(GBX - 3, GBY - 3, GBW + 6, GBH + 6, 38, 0x2a3341);
	RR(GBX, GBY, GBW, GBH, 35, BG);
	TWRAP(&font_bold, PCX, 400, PW, title_text, WHITE);
	TWRAP(&font_small, PCX, 900, PW, "O  Back to the games", GREY);
	TWRAP(&font_small, PCX, 945, PW, "Please do not turn off your PS4", GREY);
	g_origin(GBX, GBY, GBW);
	if (games[g_game].bg)
		games[g_game].bg();
	g_origin(0, 0, 1920);
	if (!g_static)
		g_static = malloc((size_t)W * H * 4);
	if (g_static) {
		memcpy(g_static, bb, (size_t)W * H * 4);
		g_static_ok = 1;
		g_static_game = g_game;
	}
}

/* Puts back everything outside the game box (things drawn past its edge). */
static void clip_box(void)
{
	int x0 = GOX + (int)lrintf(GBX * GS), y0 = GOY + (int)lrintf(GBY * GS);
	int x1 = GOX + (int)lrintf((GBX + GBW) * GS), y1 = GOY + (int)lrintf((GBY + GBH) * GS);
	float rr = 35 * GS;
	int ri = (int)ceilf(rr);

	if (!g_static_ok)
		return;
	for (int y = 0; y < H; y++) {
		size_t o = (size_t)y * W;

		if (y < y0 || y >= y1) {
			memcpy(bb + o, g_static + o, (size_t)W * 4);
			continue;
		}
		if (x0 > 0)
			memcpy(bb + o, g_static + o, (size_t)x0 * 4);
		if (x1 < W)
			memcpy(bb + o + x1, g_static + o + x1, (size_t)(W - x1) * 4);
		if (y >= y0 + ri && y < y1 - ri)
			continue;
		for (int k = 0; k < 2; k++)
			for (int x = k ? x1 - ri : x0; x < (k ? x1 : x0 + ri); x++) {
				float cx = k ? x1 - rr : x0 + rr, cy = y < y0 + ri ? y0 + rr : y1 - rr;
				float a = clampf(rr + 0.5f - hypotf(x + 0.5f - cx, y + 0.5f - cy));

				if (a < 1 && x >= 0 && x < W)
					bb[o + x] = mix(g_static[o + x], bb[o + x], a);
			}
	}
}

static void panel(int pm)
{
	char s[96];
	float y;

	g_origin(0, 0, 1920);
	panel_ring(PCX, 220, 150, pm >= 0 ? pm / 1000.0f : -1);
	small_logo(PCX, 220, 230, 190);
	y = TWRAP(&font_body, PCX, 490, PW, g_label, WHITE);
	if (pm >= 0) {
		RR(PCX - PW / 2, y + 20, PW, 14, 7, TRACK);
		if (PW * pm / 1000 >= 14)
			RR(PCX - PW / 2, y + 20, PW * pm / 1000.0f, 14, 7, ACCENT);
		time_left(pm, s, sizeof(s));
		TC(&font_small, PCX, y + 56, s, GREY);
	}
	snprintf(s, sizeof(s), "Score %d", g_score);
	TC(&font_bold, PCX, 800, s, 0xc9d1d9);
}

/* "Game over" card in the middle of the box. */
static void over_text(const char *msg)
{
	RRX(GBW / 2 - 330, GBH / 2 - 100, 660, 220, 26, 0x000000, 0x000000, 0.45f);
	RRX(GBW / 2 - 334, GBH / 2 - 114, 668, 228, 28, 0x3a4554, 0x2a3341, 1);
	RRX(GBW / 2 - 330, GBH / 2 - 110, 660, 220, 26, 0x1c2430, 0x141a22, 1);
	T(&font_title, -1, GBH / 2 - 80, msg, WHITE);
	T(&font_small, -1, GBH / 2 + 20, "X to play again", GREY);
}

/* Picker card icons, centred at (cx, cy). */
static void icon(int k, float cx, float cy)
{
	switch (k) {
	case 0:
		for (int j = 0; j < 6; j++)
			LINE(cx - 95 + j * 24, cy, cx - 71 + j * 24, cy, 20 - j, mix(0x1f7a5e, 0x6fdcb5, j / 5.0f));
		CIRC(cx + 50, cy, 12, 0x8fe8c6);
		CIRC(cx + 53, cy - 4, 3, WHITE);
		CIRC(cx + 53, cy + 4, 3, WHITE);
		sn_apple(cx + 105, cy, 0.9f);
		break;
	case 1:
		for (int r = 0; r < 3; r++)
			for (int j = 0; j < 5; j++)
				RRX(cx - 112 + j * 45, cy - 55 + r * 24, 38, 17, 5, mix(bk_col(r * 2), WHITE, 0.25f),
				    mix(bk_col(r * 2), 0x0d1117, 0.3f), 1);
		RRX(cx - 38, cy + 45, 76, 10, 5, WHITE, 0x7d8794, 1);
		GLW(cx + 14, cy + 22, 22, WHITE, 0.3f);
		CIRC(cx + 14, cy + 22, 7, WHITE);
		break;
	case 2:
		pc_get(&pc_icon, 120);
		pc_blit(&pc_icon, 2, cx - 42, cy - 8);
		pc_blit(&pc_icon, 9, cx + 48, cy + 6);
		break;
	case 3: {
		float p[16];

		for (int i = 0; i < 8; i++) {
			float a = i * 0.785f, r = 30 * (0.8f + 0.25f * ((i * 37) % 5) / 4);

			p[2 * i] = cx - 80 + cosf(a) * r;
			p[2 * i + 1] = cy - 20 + sinf(a) * r;
		}
		FILLPOLY(p, 8, 0x2f333a, 1);
		POLYLINE(p, 8, 3, 0xb4b2a9, 1);
		CIRC(cx + 95, cy + 30, 18, 0x2f333a);
		RING(cx + 95, cy + 30, 18, 3, 0xb4b2a9);
		as_shipdraw(cx + 10, cy + 10, 0.5f, 1.1f, 1);
		GLW(cx + 60, cy - 40, 14, 0xfac775, 0.6f);
		CIRC(cx + 60, cy - 40, 3.5f, 0xfff2c4);
		break;
	}
	case 4: {
		static const int v[9] = { 2, 4, 8, 16, 0, 2, 4, 8, 16 };

		for (int r = 0; r < 3; r++)
			for (int j = 0; j < 3; j++)
				RRX(cx - 75 + j * 52, cy - 70 + r * 48, 46, 42, 7,
				    v[r * 3 + j] ? mix(tl_col(v[r * 3 + j]), WHITE, 0.15f) : 0x262e3a,
				    v[r * 3 + j] ? tl_col(v[r * 3 + j]) : 0x262e3a, 1);
		break;
	}
	case 5:
		for (int r = 0; r < 3; r++)
			for (int j = 0; j < 5; j++) {
				float x = cx - 120 + j * 48, y = cy - 60 + r * 42;

				if ((r * 5 + j) % 3)
					RRX(x, y, 45, 39, 6, 0x161c24, 0x1c232c, 1);
				else
					RRX(x, y, 45, 39, 6, 0x667182, 0x434d5b, 1);
			}
		TC(&font_bold, cx - 97, cy - 60, "1", 0x6fa8ff);
		TC(&font_bold, cx + 39, cy - 18, "2", 0x8fd65a);
		mn_bomb(cx + 87, cy + 44);
		break;
	case 6:
		for (int j = 0; j < 3; j++)
			PIX(iv_b[0], 8, cx - 120 + j * 80, cy - 62, 5, 0x97c459);
		PIX(iv_ship, 8, cx - 33, cy + 30, 5, WHITE);
		GLW(cx, cy, 14, 0x9fd8ff, 0.5f);
		R(cx - 2, cy - 8, 4, 18, WHITE);
		break;
	case 7:
		GLW(cx - 130, cy - 20, 50, 0x367bf0, 0.35f);
		GLW(cx + 130, cy + 15, 50, 0xe24b4a, 0.35f);
		RRX(cx - 135, cy - 50, 10, 60, 5, WHITE, 0xb7c0cc, 1);
		RRX(cx + 125, cy - 15, 10, 60, 5, WHITE, 0xb7c0cc, 1);
		GLW(cx, cy, 30, WHITE, 0.3f);
		CIRC(cx, cy, 8, WHITE);
		for (float y = cy - 60; y < cy + 60; y += 21)
			R(cx - 2, y, 4, 11, 0x30363d);
		break;
	case 8: {
		static const char d[] = "53 6 98 1";

		RRX(cx - 72, cy - 72, 144, 144, 10, 0x2a3341, 0x1a212b, 1);
		for (int k = 0; k < 9; k++) {
			float x = cx - 66 + (k % 3) * 44, y = cy - 66 + (k / 3) * 44;
			char s[2] = { d[k], 0 };

			RRX(x, y, 40, 40, 5, k == 4 ? 0x2d4f86 : 0x1d2530, k == 4 ? 0x26446f : 0x18202a, 1);
			if (s[0] != ' ')
				TC(&font_bold, x + 20, y + 4, s, k == 4 ? 0x79b8ff : 0xe6edf3);
		}
		break;
	}
	case 9:
		for (int k = 0; k < 9; k++)
			RRX(cx - 81 + (k % 3) * 54, cy - 81 + (k / 3) * 54, 54, 54, 0,
			    k & 1 ? 0x2f6a4a : 0xf1e6cd, k & 1 ? 0x235a3d : 0xe2d3b3, 1);
		kc_piece(cx, cy - 58, 21, 3);
		kc_piece(cx + 54, cy - 4, 21, 4);
		kc_piece(cx, cy + 50, 21, 1);
		break;
	}
}

#define PK_W 336
#define PK_H 290
#define PK_GAP 30
#define PK_COLS 5

static uint32_t *pk_static;
static int pk_cached = -1;

static void build_picker(void)
{
	float x0 = (1920 - PK_COLS * PK_W - (PK_COLS - 1) * PK_GAP) / 2.0f;

	g_origin(0, 0, 1920);
	fill_bg();
	T(&font_title, -1, 80, "Play while you wait", WHITE);
	for (int k = 0; k < 10; k++) {
		float x = x0 + (k % PK_COLS) * (PK_W + PK_GAP), y = 300 + (k / PK_COLS) * (PK_H + PK_GAP);
		int sel = k == g_sel;

		if (sel)
			GLW(x + PK_W / 2, y + PK_H / 2, 300, ACCENT, 0.12f);
		RR(x, y, PK_W, PK_H, 28, sel ? ACCENT : 0x2a3341);
		RRX(x + 3, y + 3, PK_W - 6, PK_H - 6, 25, sel ? 0x22304a : 0x19202a, sel ? 0x1a2436 : 0x12171e, 1);
		icon(k, x + PK_W / 2, y + 115);
		TC(&font_bold, x + PK_W / 2, y + 210, games[k].name, sel ? WHITE : 0xc9d1d9);
	}
	T(&font_small, -1, 990, "D-pad to choose, X to play, O to go back", GREY);
	if (!pk_static)
		pk_static = malloc((size_t)W * H * 4);
	if (pk_static)
		memcpy(pk_static, bb, (size_t)W * H * 4);
	pk_cached = g_sel;
}

static void picker(int pm)
{
	char s[96];

	if (pk_cached != g_sel || !pk_static)
		build_picker();
	else
		memcpy(bb, pk_static, (size_t)W * H * 4);
	g_origin(0, 0, 1920);
	if (pm >= 0) {
		RR(580, 190, 760, 14, 7, TRACK);
		if (760 * pm / 1000 >= 14)
			RR(580, 190, 760 * pm / 1000.0f, 14, 7, ACCENT);
		time_left(pm, s, sizeof(s));
		T(&font_small, -1, 222, s, GREY);
	} else {
		T(&font_small, -1, 190, g_label, GREY);
	}
}

/* ---- one frame -------------------------------------------------------------- */

static void games_setup(const char *label)
{
	GS = fminf(W / 1920.0f, H / 1080.0f);
	GOX = (int)((W - 1920 * GS) / 2);
	GOY = (int)((H - 1080 * GS) / 2);
	g_label = label;
	g_t0 = now_s();
}

static void g_begin(void)
{
	g_over = 0;
	g_score = 0;
	fx_reset();
	games[g_game].start();
}

/*
 * Called by the progress / busy drawing loops each frame, after the waiting
 * page was put in bb. Returns 1 when it drew its own screen over it.
 */
static int games_frame(int pm)
{
	static double last;
	double t = now_s();
	float dt = last > 0 ? (float)(t - last) : 0;

	last = t;
	if (dt > 0.05f)
		dt = 0.05f;
	if (g_pm0 < 0 && pm >= 0)
		g_pm0 = pm;
	gpoll();
	switch (g_mode) {
	case 0:
		if (!kpr[K_X])
			return 0;
		g_mode = 1;		/* the same X must not also start a game */
		picker(pm);
		return 1;
	case 1:
		if (kpr[K_L] || kpr[K_R] || kpr[K_U] || kpr[K_D])
			sfx_blip(620, 0.15f);
		if (kpr[K_X])
			sfx_blip(940, 0.25f);
		if (kpr[K_L] && g_sel % PK_COLS) g_sel--;
		if (kpr[K_R] && g_sel % PK_COLS < PK_COLS - 1) g_sel++;
		if (kpr[K_U] && g_sel >= PK_COLS) g_sel -= PK_COLS;
		if (kpr[K_D] && g_sel < PK_COLS) g_sel += PK_COLS;
		if (kpr[K_O]) {
			g_mode = 0;
			return 0;
		}
		if (!kpr[K_X]) {
			picker(pm);
			return 1;
		}
		g_game = g_sel;
		g_begin();
		g_mode = 2;
		kpr[K_X] = 0;
		/* fall through */
	default:
		if (kpr[K_O]) {
			g_mode = 1;
			picker(pm);
			return 1;
		}
		g_time += dt;
		if (g_over) {
			if (kpr[K_X])
				g_begin();
		} else {
			games[g_game].update(dt);
			if (g_over) {		/* the game just ended */
				const char *m = g_msg ? g_msg : "";

				if ((!strncmp(m, "You won", 7)) || !strncmp(m, "Solved", 6))
					sfx_win();
				else if (strncmp(m, "Draw", 4))
					sfx_lose();
				else
					sfx_chime(523.3f);
			}
		}
		p_update(dt);
		pop_update(dt);
		g_shake = fmaxf(0, g_shake - dt * 40);
		if (!g_static_ok || g_static_game != g_game)
			build_static();
		memcpy(bb, g_static, (size_t)W * H * 4);
		{
			float sx = g_shake > 0 ? (frand() - 0.5f) * g_shake : 0;
			float sy = g_shake > 0 ? (frand() - 0.5f) * g_shake : 0;

			g_origin(GBX + sx, GBY + sy, GBW);
			games[g_game].draw();
			p_draw();
			pop_draw();
		}
		g_origin(GBX, GBY, GBW);
		if (g_over)
			over_text(g_msg ? g_msg : "Game over");
		clip_box();
		panel(pm);
		return 1;
	}
}
