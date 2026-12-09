/* Copyright (C) 2026 Chokri Hammedi (blue0x1) <https://github.com/blue0x1> */
/*
 * Small games for the long waits (progress and busy pages), included by
 * fbui.c. X on the waiting page opens a picker of 8 games; a game runs on the
 * left of the screen while the right panel keeps showing the logo, the
 * progress and the time left. O goes back (game -> picker -> waiting page).
 * When the wait ends the game just closes with the page.
 *
 * Everything is laid out on a 1920x1080 grid and scaled to the screen.
 */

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

/* Rounded rectangle: straight fill inside, anti-aliased corners only. */
static void RR(float x, float y, float w, float h, float r, uint32_t c)
{
	int x0 = gx_(x), y0 = gy_(y), x1 = gx_(x + w), y1 = gy_(y + h);
	float rr = r * GS;
	int ri = (int)ceilf(rr);

	for (int yy = y0 < 0 ? 0 : y0; yy < y1 && yy < H; yy++)
		for (int xx = x0 < 0 ? 0 : x0; xx < x1 && xx < W; xx++) {
			if ((xx >= x0 + ri && xx < x1 - ri) || (yy >= y0 + ri && yy < y1 - ri)) {
				bb[(size_t)yy * W + xx] = c;
				continue;
			}
			float cx = xx < x0 + ri ? x0 + rr : x1 - rr;
			float cy = yy < y0 + ri ? y0 + rr : y1 - rr;
			float d = hypotf(xx + 0.5f - cx, yy + 0.5f - cy);

			blend(xx, yy, c, clampf(rr + 0.5f - d));
		}
}

static void CIRC(float cx, float cy, float r, uint32_t c)
{
	float sx = gx_(cx), sy = gy_(cy), sr = r * GS;

	for (int yy = (int)(sy - sr - 1); yy <= (int)(sy + sr + 1); yy++)
		for (int xx = (int)(sx - sr - 1); xx <= (int)(sx + sr + 1); xx++)
			blend(xx, yy, c, clampf(sr + 0.5f - hypotf(xx + 0.5f - sx, yy + 0.5f - sy)));
}

static void RING(float cx, float cy, float r, float th, uint32_t c)
{
	float sx = gx_(cx), sy = gy_(cy), sr = r * GS, st = th * GS / 2;

	for (int yy = (int)(sy - sr - st - 1); yy <= (int)(sy + sr + st + 1); yy++)
		for (int xx = (int)(sx - sr - st - 1); xx <= (int)(sx + sr + st + 1); xx++)
			blend(xx, yy, c, clampf(st + 0.5f - fabsf(hypotf(xx + 0.5f - sx, yy + 0.5f - sy) - sr)));
}

static void LINE(float ax, float ay, float bx, float by, float th, uint32_t c)
{
	float x0 = gx_(ax), y0 = gy_(ay), x1 = gx_(bx), y1 = gy_(by), t = th * GS / 2;
	float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;

	for (int yy = (int)(fminf(y0, y1) - t - 1); yy <= (int)(fmaxf(y0, y1) + t + 1); yy++)
		for (int xx = (int)(fminf(x0, x1) - t - 1); xx <= (int)(fmaxf(x0, x1) + t + 1); xx++) {
			float px = xx + 0.5f - x0, py = yy + 0.5f - y0;
			float k = l2 > 0 ? clampf((px * dx + py * dy) / l2) : 0;

			blend(xx, yy, c, clampf(t + 0.5f - hypotf(px - k * dx, py - k * dy)));
		}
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
static double g_t0;
static int g_pm0 = -1;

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

/* Static parts of the playing screen: background, game box, panel texts. */
static uint32_t *g_static;
static int g_static_ok;

static void build_static(void)
{
	g_origin(0, 0, 1920);
	fill_bg();
	RR(GBX - 3, GBY - 3, GBW + 6, GBH + 6, 38, 0x2a3341);
	RR(GBX, GBY, GBW, GBH, 35, BG);
	TWRAP(&font_bold, PCX, 400, PW, title_text, WHITE);
	TWRAP(&font_small, PCX, 900, PW, "O  Back to the games", GREY);
	TWRAP(&font_small, PCX, 945, PW, "Please do not turn off your PS4", GREY);
	if (!g_static)
		g_static = malloc((size_t)W * H * 4);
	if (g_static) {
		memcpy(g_static, bb, (size_t)W * H * 4);
		g_static_ok = 1;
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

/* "Game over" in the middle of the box. */
static void over_text(const char *msg)
{
	RR(GBW / 2 - 330, GBH / 2 - 110, 660, 220, 26, 0x161b23);
	T(&font_title, -1, GBH / 2 - 80, msg, WHITE);
	T(&font_small, -1, GBH / 2 + 20, "X to play again", GREY);
}

/* ---- 1. snake --------------------------------------------------------------- */

#define SN_C 30
#define SN_W 42
#define SN_H 30
static int sn_x[SN_W * SN_H], sn_y[SN_W * SN_H], sn_n, sn_dx, sn_dy, sn_ndx, sn_ndy, sn_fx, sn_fy;
static float sn_acc, sn_step;

static void sn_food(void)
{
	for (int tries = 0; tries < 5000; tries++) {
		int x = irand(SN_W), y = irand(SN_H), hit = 0;

		for (int i = 0; i < sn_n; i++)
			hit |= sn_x[i] == x && sn_y[i] == y;
		if (!hit) {
			sn_fx = x;
			sn_fy = y;
			return;
		}
	}
}

static void sn_start(void)
{
	sn_n = 4;
	for (int i = 0; i < sn_n; i++) {
		sn_x[i] = 10 - i;
		sn_y[i] = SN_H / 2;
	}
	sn_dx = sn_ndx = 1;
	sn_dy = sn_ndy = 0;
	sn_step = 0.12f;
	sn_acc = 0;
	sn_food();
}

static void sn_update(float dt)
{
	if (kpr[K_L] && sn_dx == 0) { sn_ndx = -1; sn_ndy = 0; }
	if (kpr[K_R] && sn_dx == 0) { sn_ndx = 1; sn_ndy = 0; }
	if (kpr[K_U] && sn_dy == 0) { sn_ndx = 0; sn_ndy = -1; }
	if (kpr[K_D] && sn_dy == 0) { sn_ndx = 0; sn_ndy = 1; }
	for (sn_acc += dt; sn_acc >= sn_step; sn_acc -= sn_step) {
		sn_dx = sn_ndx;
		sn_dy = sn_ndy;
		int nx = sn_x[0] + sn_dx, ny = sn_y[0] + sn_dy, grow = nx == sn_fx && ny == sn_fy;

		if (nx < 0 || ny < 0 || nx >= SN_W || ny >= SN_H) {
			g_over = 1;
			return;
		}
		for (int i = 0; i < sn_n - !grow; i++)
			if (sn_x[i] == nx && sn_y[i] == ny) {
				g_over = 1;
				return;
			}
		if (grow && sn_n < SN_W * SN_H)
			sn_n++;
		for (int i = sn_n - 1; i > 0; i--) {
			sn_x[i] = sn_x[i - 1];
			sn_y[i] = sn_y[i - 1];
		}
		sn_x[0] = nx;
		sn_y[0] = ny;
		if (grow) {
			g_score += 10;
			sn_food();
			if (sn_step > 0.06f)
				sn_step -= 0.002f;
		}
	}
}

static void sn_draw(void)
{
	float ox = (GBW - SN_W * SN_C) / 2.0f, oy = 60;

	R(ox, oy, SN_W * SN_C, SN_H * SN_C, 0x10151c);
	RR(ox + sn_fx * SN_C + 4, oy + sn_fy * SN_C + 4, SN_C - 8, SN_C - 8, 11, 0xe24b4a);
	for (int i = sn_n - 1; i >= 0; i--)
		RR(ox + sn_x[i] * SN_C + 2, oy + sn_y[i] * SN_C + 2, SN_C - 4, SN_C - 4, 6,
		   i ? 0x5dcaa5 : 0x9fe1cb);
}

/* ---- 2. brick breaker ------------------------------------------------------- */

#define BK_C 10
#define BK_R 6
static int bk_on[BK_R][BK_C], bk_left, bk_lives, bk_stuck;
static float bk_px, bk_bx, bk_by, bk_vx, bk_vy, bk_sp;
#define BK_BW ((GBW - 80) / (float)BK_C)
#define BK_BH 34
#define BK_TOP 110
#define BK_PW 200
#define BK_PY 920

static void bk_wave(void)
{
	bk_left = 0;
	for (int r = 0; r < BK_R; r++)
		for (int c = 0; c < BK_C; c++)
			bk_left += bk_on[r][c] = 1;
}

static void bk_serve(void)
{
	bk_stuck = 1;
	bk_sp = bk_sp > 0 ? bk_sp : 640;
}

static void bk_start(void)
{
	bk_lives = 3;
	bk_px = GBW / 2.0f - BK_PW / 2;
	bk_sp = 640;
	bk_wave();
	bk_serve();
}

static int bk_hit(float x, float y)
{
	int c = (int)floorf((x - 40) / BK_BW), r = (int)floorf((y - BK_TOP) / (BK_BH + 10));

	if (c < 0 || c >= BK_C || r < 0 || r >= BK_R || !bk_on[r][c])
		return 0;
	if (y - BK_TOP - r * (BK_BH + 10) > BK_BH)
		return 0;
	bk_on[r][c] = 0;
	bk_left--;
	g_score += 10 * (BK_R - r);
	return 1;
}

static void bk_update(float dt)
{
	const float br = 11;

	bk_px += ((kheld[K_R] ? 1 : 0) - (kheld[K_L] ? 1 : 0)) * 1100 * dt;
	bk_px = fmaxf(20, fminf(GBW - 20 - BK_PW, bk_px));
	if (bk_stuck) {
		bk_bx = bk_px + BK_PW / 2;
		bk_by = BK_PY - br - 1;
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
		if (bk_by < 60 + br) {
			bk_vy = fabsf(bk_vy);
		}
		if (bk_hit(bk_bx, bk_by + (bk_vy > 0 ? br : -br)))
			bk_vy = -bk_vy;
		if (bk_vy > 0 && bk_by + br >= BK_PY && bk_by + br <= BK_PY + 24 &&
		    bk_bx >= bk_px - br && bk_bx <= bk_px + BK_PW + br) {
			float k = (bk_bx - (bk_px + BK_PW / 2)) / (BK_PW / 2 + br);	/* -1..1 */

			bk_sp = fminf(bk_sp + 12, 1150);
			bk_vx = bk_sp * sinf(k * 1.05f);
			bk_vy = -bk_sp * cosf(k * 1.05f);
		}
		if (bk_by > GBH) {
			if (--bk_lives <= 0) {
				g_over = 1;
				return;
			}
			bk_serve();
			return;
		}
	}
	if (!bk_left) {
		bk_sp = fminf(bk_sp + 60, 1150);
		bk_wave();
		bk_serve();
	}
}

static void bk_draw(void)
{
	char s[32];

	for (int r = 0; r < BK_R; r++)
		for (int c = 0; c < BK_C; c++)
			if (bk_on[r][c])
				RR(40 + c * BK_BW + 4, BK_TOP + r * (BK_BH + 10), BK_BW - 8, BK_BH, 7,
				   mix(0xd6dde6, 0x5c6672, r / (float)(BK_R - 1)));
	RR(bk_px, BK_PY, BK_PW, 20, 10, WHITE);
	CIRC(bk_bx, bk_by, 11, WHITE);
	snprintf(s, sizeof(s), "Lives  %d", bk_lives);
	T(&font_small, GBW - 40 - text_w(&font_small, s) / GS, 30, s, GREY);
	if (bk_stuck && !g_over)
		T(&font_small, -1, 700, "X to launch", GREY);
}

/* ---- 3. runner -------------------------------------------------------------- */

#define RN_GROUND 820
#define RN_MAX 6
static float rn_y, rn_vy, rn_sp, rn_dist, rn_next, rn_ox[RN_MAX], rn_ow[RN_MAX], rn_oh[RN_MAX];
static int rn_on[RN_MAX];

static void rn_start(void)
{
	rn_y = 0;
	rn_vy = 0;
	rn_sp = 560;
	rn_dist = 0;
	rn_next = 600;
	memset(rn_on, 0, sizeof(rn_on));
}

static void rn_update(float dt)
{
	if ((kpr[K_X] || kpr[K_U]) && rn_y >= 0) {
		rn_vy = -1250;
		rn_y = -0.01f;
	}
	if (rn_y < 0) {
		rn_vy += (kheld[K_X] || kheld[K_U] ? 2600 : 4200) * dt;
		rn_y += rn_vy * dt;
		if (rn_y >= 0)
			rn_y = rn_vy = 0;
	}
	rn_sp = fminf(rn_sp + 14 * dt, 1350);
	rn_dist += rn_sp * dt;
	g_score = (int)(rn_dist / 50);
	rn_next -= rn_sp * dt;
	if (rn_next <= 0) {
		for (int i = 0; i < RN_MAX; i++)
			if (!rn_on[i]) {
				rn_on[i] = 1;
				rn_ox[i] = GBW;
				rn_ow[i] = 36 + irand(40);
				rn_oh[i] = 50 + irand(80);
				break;
			}
		rn_next = 420 + irand(500) + rn_sp * 0.25f;
	}
	for (int i = 0; i < RN_MAX; i++) {
		if (!rn_on[i])
			continue;
		rn_ox[i] -= rn_sp * dt;
		if (rn_ox[i] + rn_ow[i] < 0)
			rn_on[i] = 0;
		/* player: x 200..250, y RN_GROUND-70+rn_y .. RN_GROUND+rn_y */
		if (rn_ox[i] < 244 && rn_ox[i] + rn_ow[i] > 206 && RN_GROUND + rn_y > RN_GROUND - rn_oh[i] + 6)
			g_over = 1;
	}
}

static void rn_draw(void)
{
	R(30, RN_GROUND, GBW - 60, 4, 0x6e7681);
	for (float x = -fmodf(rn_dist, 120); x < GBW - 60; x += 120)
		if (x >= 0)
			R(30 + x, RN_GROUND + 30, 50, 4, 0x30363d);
	for (int i = 0; i < RN_MAX; i++)
		if (rn_on[i] && rn_ox[i] > 20 && rn_ox[i] + rn_ow[i] < GBW - 20)
			RR(rn_ox[i], RN_GROUND - rn_oh[i], rn_ow[i], rn_oh[i], 6, 0xe24b4a);
	RR(200, RN_GROUND - 70 + rn_y, 50, 70, 10, 0xfac775);
	R(230, RN_GROUND - 55 + rn_y, 10, 10, 0x412402);
	if (!g_over && rn_dist < 1500)
		T(&font_small, -1, 400, "X to jump (hold for higher)", GREY);
}

/* ---- 4. asteroids ------------------------------------------------------------ */

#define AS_ROCKS 40
#define AS_SHOTS 8
static float as_x, as_y, as_vx, as_vy, as_a, as_inv, as_cool;
static int as_lives, as_wave;
static float rk_x[AS_ROCKS], rk_y[AS_ROCKS], rk_vx[AS_ROCKS], rk_vy[AS_ROCKS], rk_r[AS_ROCKS];
static int rk_on[AS_ROCKS];
static float sh_x[AS_SHOTS], sh_y[AS_SHOTS], sh_vx[AS_SHOTS], sh_vy[AS_SHOTS], sh_t[AS_SHOTS];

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
			return;
		}
}

static void as_ship(void)
{
	as_x = GBW / 2.0f;
	as_y = GBH / 2.0f;
	as_vx = as_vy = 0;
	as_a = 0;
	as_inv = 2;
}

static void as_newwave(void)
{
	as_wave++;
	for (int i = 0; i < 3 + as_wave && i < 10; i++) {
		float x = frand() < 0.5f ? 80 : GBW - 80;

		as_rock(x, 100 + frand() * (GBH - 200), 75);
	}
}

static void as_start(void)
{
	memset(rk_on, 0, sizeof(rk_on));
	memset(sh_t, 0, sizeof(sh_t));
	as_lives = 3;
	as_wave = 0;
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

	as_a += ((kheld[K_R] ? 1 : 0) - (kheld[K_L] ? 1 : 0)) * 4.2f * dt;
	if (kheld[K_U]) {
		as_vx += sinf(as_a) * 520 * dt;
		as_vy -= cosf(as_a) * 520 * dt;
	}
	as_vx *= 1 - 0.6f * dt;
	as_vy *= 1 - 0.6f * dt;
	as_x = wrapf(as_x + as_vx * dt, GBW);
	as_y = wrapf(as_y + as_vy * dt, GBH);
	as_inv -= dt;
	as_cool -= dt;
	if ((kpr[K_X] || (kheld[K_X] && as_cool <= 0)) && as_cool <= 0)
		for (int i = 0; i < AS_SHOTS; i++)
			if (sh_t[i] <= 0) {
				sh_t[i] = 0.9f;
				sh_x[i] = as_x + sinf(as_a) * 26;
				sh_y[i] = as_y - cosf(as_a) * 26;
				sh_vx[i] = sinf(as_a) * 950 + as_vx;
				sh_vy[i] = -cosf(as_a) * 950 + as_vy;
				as_cool = 0.18f;
				break;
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
		for (int j = 0; j < AS_SHOTS; j++)
			if (sh_t[j] > 0 && hypotf(sh_x[j] - rk_x[i], sh_y[j] - rk_y[i]) < rk_r[i]) {
				float r = rk_r[i];

				sh_t[j] = 0;
				rk_on[i] = 0;
				g_score += r > 50 ? 20 : r > 25 ? 50 : 100;
				if (r > 25) {
					as_rock(rk_x[i], rk_y[i], r / 2);
					as_rock(rk_x[i], rk_y[i], r / 2);
				}
				break;
			}
		if (rk_on[i] && as_inv <= 0 && hypotf(as_x - rk_x[i], as_y - rk_y[i]) < rk_r[i] + 16) {
			if (--as_lives <= 0) {
				g_over = 1;
				return;
			}
			as_ship();
		}
	}
	if (!any)
		as_newwave();
}

static void as_draw(void)
{
	char s[32];
	float c = cosf(as_a), sn = sinf(as_a);
	float tx = as_x + sn * 28, ty = as_y - c * 28;
	float lx = as_x - sn * 18 - c * 18, ly = as_y + c * 18 - sn * 18;
	float rx = as_x - sn * 18 + c * 18, ry = as_y + c * 18 + sn * 18;

	for (int i = 0; i < AS_ROCKS; i++)
		if (rk_on[i] && rk_x[i] > rk_r[i] && rk_x[i] < GBW - rk_r[i] && rk_y[i] > rk_r[i] && rk_y[i] < GBH - rk_r[i])
			RING(rk_x[i], rk_y[i], rk_r[i], 4, 0xb4b2a9);
	for (int i = 0; i < AS_SHOTS; i++)
		if (sh_t[i] > 0 && sh_x[i] > 10 && sh_x[i] < GBW - 10 && sh_y[i] > 10 && sh_y[i] < GBH - 10)
			CIRC(sh_x[i], sh_y[i], 4, 0xfac775);
	if (as_x > 40 && as_x < GBW - 40 && as_y > 40 && as_y < GBH - 40 &&
	    (as_inv <= 0 || fmod(now_s(), 0.3) < 0.15)) {
		LINE(tx, ty, lx, ly, 4, WHITE);
		LINE(tx, ty, rx, ry, 4, WHITE);
		LINE(lx, ly, rx, ry, 4, WHITE);
		if (kheld[K_U])
			CIRC(as_x - sn * 26, as_y + c * 26, 6, 0xef9f27);
	}
	snprintf(s, sizeof(s), "Lives  %d", as_lives);
	T(&font_small, GBW - 40 - text_w(&font_small, s) / GS, 30, s, GREY);
	if (!g_over && as_wave == 1 && g_score == 0)
		T(&font_small, -1, GBH - 80, "Left / Right turn, Up to fly, X to shoot", GREY);
}

/* ---- 5. 2048 ---------------------------------------------------------------- */

static int tl[4][4], tl_moved;

static void tl_add(void)
{
	int free_[16], n = 0;

	for (int i = 0; i < 16; i++)
		if (!tl[i / 4][i % 4])
			free_[n++] = i;
	if (n) {
		int k = free_[irand(n)];

		tl[k / 4][k % 4] = frand() < 0.9f ? 2 : 4;
	}
}

static void tl_start(void)
{
	memset(tl, 0, sizeof(tl));
	tl_add();
	tl_add();
}

/* Slides one line of 4 toward index 0. */
static void tl_line(int *a[4])
{
	int v[4], n = 0;

	for (int i = 0; i < 4; i++)
		if (*a[i])
			v[n++] = *a[i];
	int out[4] = { 0 }, m = 0;

	for (int i = 0; i < n; i++) {
		if (i + 1 < n && v[i] == v[i + 1]) {
			out[m++] = v[i] * 2;
			g_score += v[i] * 2;
			i++;
		} else {
			out[m++] = v[i];
		}
	}
	for (int i = 0; i < 4; i++) {
		if (*a[i] != out[i])
			tl_moved = 1;
		*a[i] = out[i];
	}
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

	(void)dt;
	if (dir < 0)
		return;
	tl_moved = 0;
	for (int k = 0; k < 4; k++) {
		int *a[4];

		for (int i = 0; i < 4; i++)
			a[i] = dir == 0 ? &tl[k][i] : dir == 1 ? &tl[k][3 - i] :
			       dir == 2 ? &tl[i][k] : &tl[3 - i][k];
		tl_line(a);
	}
	if (tl_moved)
		tl_add();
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

static void tl_draw(void)
{
	const float ts = 200, gap = 18, bw = 4 * ts + 5 * gap;
	float ox = (GBW - bw) / 2, oy = (GBH - bw) / 2 + 10;
	char s[16];

	RR(ox, oy, bw, bw, 22, 0x161b23);
	for (int y = 0; y < 4; y++)
		for (int x = 0; x < 4; x++) {
			float px = ox + gap + x * (ts + gap), py = oy + gap + y * (ts + gap);
			int v = tl[y][x];

			RR(px, py, ts, ts, 14, v ? tl_col(v) : TRACK);
			if (v) {
				const struct font *f = v < 1024 ? &font_title : &font_bold;

				snprintf(s, sizeof(s), "%d", v);
				TC(f, px + ts / 2, py + ts / 2 - f->height / GS / 2, s, v <= 8 ? 0x412402 : WHITE);
			}
		}
}

/* ---- 6. mines ----------------------------------------------------------------- */

#define MN_W 16
#define MN_H 12
#define MN_N 30
#define MN_C 70
static int mn_mine[MN_H][MN_W], mn_open[MN_H][MN_W], mn_flag[MN_H][MN_W], mn_cx, mn_cy, mn_first, mn_won;

static void mn_start(void)
{
	memset(mn_mine, 0, sizeof(mn_mine));
	memset(mn_open, 0, sizeof(mn_open));
	memset(mn_flag, 0, sizeof(mn_flag));
	mn_cx = MN_W / 2;
	mn_cy = MN_H / 2;
	mn_first = 1;
	mn_won = 0;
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

static void mn_reveal(int x, int y)
{
	if (x < 0 || y < 0 || x >= MN_W || y >= MN_H || mn_open[y][x] || mn_flag[y][x])
		return;
	mn_open[y][x] = 1;
	g_score++;
	if (!mn_mine[y][x] && !mn_count(x, y))
		for (int j = -1; j <= 1; j++)
			for (int i = -1; i <= 1; i++)
				mn_reveal(x + i, y + j);
}

static void mn_update(float dt)
{
	(void)dt;
	if (kpr[K_L] && mn_cx > 0) mn_cx--;
	if (kpr[K_R] && mn_cx < MN_W - 1) mn_cx++;
	if (kpr[K_U] && mn_cy > 0) mn_cy--;
	if (kpr[K_D] && mn_cy < MN_H - 1) mn_cy++;
	if ((kpr[K_TRI] || kpr[K_SQ]) && !mn_open[mn_cy][mn_cx])
		mn_flag[mn_cy][mn_cx] ^= 1;
	if (kpr[K_X] && !mn_flag[mn_cy][mn_cx]) {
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
			for (int y = 0; y < MN_H; y++)
				for (int x = 0; x < MN_W; x++)
					if (mn_mine[y][x])
						mn_open[y][x] = 1;
			g_over = 1;
			return;
		}
		mn_reveal(mn_cx, mn_cy);
		int closed = 0;

		for (int y = 0; y < MN_H; y++)
			for (int x = 0; x < MN_W; x++)
				closed += !mn_open[y][x];
		if (closed == MN_N) {
			mn_won = 1;
			g_score += 100;
			g_over = 1;
		}
	}
}

static void mn_draw(void)
{
	static const uint32_t nc[9] = { 0, 0x85b7eb, 0x97c459, 0xe24b4a, 0xafa9ec, 0xd85a30,
					0x5dcaa5, 0xf2f4f8, 0x8b949e };
	float ox = (GBW - MN_W * MN_C) / 2.0f, oy = 60;
	char s[4];

	for (int y = 0; y < MN_H; y++)
		for (int x = 0; x < MN_W; x++) {
			float px = ox + x * MN_C, py = oy + y * MN_C;

			if (!mn_open[y][x]) {
				RR(px + 3, py + 3, MN_C - 6, MN_C - 6, 8, 0x46505f);
				if (mn_flag[y][x]) {
					R(px + 30, py + 16, 5, 40, 0xc9d1d9);
					R(px + 35, py + 16, 18, 14, 0xe24b4a);
				}
			} else if (mn_mine[y][x]) {
				RR(px + 3, py + 3, MN_C - 6, MN_C - 6, 8, 0x3a1d1d);
				CIRC(px + MN_C / 2, py + MN_C / 2, 15, 0xe24b4a);
			} else {
				int n = mn_count(x, y);

				RR(px + 3, py + 3, MN_C - 6, MN_C - 6, 8, TRACK);
				if (n) {
					snprintf(s, sizeof(s), "%d", n);
					TC(&font_bold, px + MN_C / 2, py + MN_C / 2 - font_bold.height / GS / 2, s, nc[n]);
				}
			}
		}
	RING(ox + mn_cx * MN_C + MN_C / 2, oy + mn_cy * MN_C + MN_C / 2, MN_C / 2 - 1, 4, ACCENT);
	if (!g_over)
		T(&font_small, -1, GBH - 52, "X to open, Triangle to flag", GREY);
}

/* ---- 7. invaders ------------------------------------------------------------- */

#define IV_R 5
#define IV_C 9
#define IV_B 6
static int iv_on[IV_R][IV_C], iv_left, iv_dir, iv_lives, iv_wave;
static float iv_ox, iv_oy, iv_px, iv_sx, iv_sy, iv_cool;
static int iv_shot;
static float ib_x[IV_B], ib_y[IV_B];
static int ib_on[IV_B];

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
}

static void iv_start(void)
{
	iv_lives = 3;
	iv_wave = 0;
	iv_px = GBW / 2.0f;
	iv_shot = 0;
	iv_newwave();
}

static void iv_update(float dt)
{
	float sp = (40 + (IV_R * IV_C - iv_left) * 7.0f) * (1 + 0.15f * (iv_wave - 1));
	float minx = 1e9f, maxx = -1e9f, maxy = 0;

	iv_px += ((kheld[K_R] ? 1 : 0) - (kheld[K_L] ? 1 : 0)) * 800 * dt;
	iv_px = fmaxf(70, fminf(GBW - 70, iv_px));
	iv_cool -= dt;
	if (kpr[K_X] && !iv_shot) {
		iv_shot = 1;
		iv_sx = iv_px;
		iv_sy = 890;
	}
	if (iv_shot) {
		iv_sy -= 1300 * dt;
		if (iv_sy < 50)
			iv_shot = 0;
	}
	for (int r = 0; r < IV_R; r++)
		for (int c = 0; c < IV_C; c++)
			if (iv_on[r][c]) {
				float x = iv_ox + c * 100, y = iv_oy + r * 70;

				minx = fminf(minx, x);
				maxx = fmaxf(maxx, x + 60);
				maxy = fmaxf(maxy, y + 40);
				if (iv_shot && iv_sx > x && iv_sx < x + 60 && iv_sy > y && iv_sy < y + 40) {
					iv_on[r][c] = 0;
					iv_left--;
					iv_shot = 0;
					g_score += 10 * (IV_R - r);
				}
			}
	iv_ox += iv_dir * sp * dt;
	if ((iv_dir > 0 && maxx > GBW - 40) || (iv_dir < 0 && minx < 40)) {
		iv_dir = -iv_dir;
		iv_oy += 30;
	}
	if (iv_left && maxy > 860) {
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
						ib_x[b] = iv_ox + k * 100 + 30;
						ib_y[b] = iv_oy + r * 70 + 40;
						break;
					}
				break;
			}
		iv_cool = fmaxf(0.35f, 1.1f - 0.1f * iv_wave) * (0.5f + frand());
	}
	for (int b = 0; b < IV_B; b++)
		if (ib_on[b]) {
			ib_y[b] += 480 * dt;
			if (ib_y[b] > GBH - 30)
				ib_on[b] = 0;
			else if (ib_y[b] > 900 && ib_y[b] < 940 && fabsf(ib_x[b] - iv_px) < 48) {
				ib_on[b] = 0;
				if (--iv_lives <= 0) {
					g_over = 1;
					return;
				}
			}
		}
	if (!iv_left)
		iv_newwave();
}

static void iv_draw(void)
{
	char s[32];

	for (int r = 0; r < IV_R; r++)
		for (int c = 0; c < IV_C; c++)
			if (iv_on[r][c]) {
				float x = iv_ox + c * 100, y = iv_oy + r * 70;

				RR(x, y, 60, 30, 8, 0x97c459);
				R(x + 4, y + 26, 10, 14, 0x97c459);
				R(x + 46, y + 26, 10, 14, 0x97c459);
				R(x + 16, y + 9, 8, 8, BG);
				R(x + 36, y + 9, 8, 8, BG);
			}
	for (int b = 0; b < IV_B; b++)
		if (ib_on[b])
			R(ib_x[b] - 3, ib_y[b], 6, 20, 0xef9f27);
	if (iv_shot)
		R(iv_sx - 3, iv_sy, 6, 24, WHITE);
	RR(iv_px - 45, 910, 90, 26, 6, WHITE);
	R(iv_px - 6, 892, 12, 20, WHITE);
	snprintf(s, sizeof(s), "Lives  %d", iv_lives);
	T(&font_small, GBW - 40 - text_w(&font_small, s) / GS, 30, s, GREY);
}

/* ---- 8. pong ------------------------------------------------------------------ */

static float pg_ly, pg_ry, pg_bx, pg_by, pg_vx, pg_vy, pg_wait;
static int pg_ls, pg_rs;
#define PG_PH 160

static void pg_serve(int dir)
{
	float a = (frand() - 0.5f) * 0.9f;

	pg_bx = GBW / 2.0f;
	pg_by = GBH / 2.0f;
	pg_vx = dir * 620 * cosf(a);
	pg_vy = 620 * sinf(a);
	pg_wait = 1;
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

	pg_ly += ((kheld[K_D] ? 1 : 0) - (kheld[K_U] ? 1 : 0)) * 950 * dt;
	pg_ly = fmaxf(30, fminf(GBH - 30 - PG_PH, pg_ly));
	if (pg_vx > 0)
		pg_ry += fmaxf(-aimax * dt, fminf(aimax * dt, target - pg_ry));
	pg_ry = fmaxf(30, fminf(GBH - 30 - PG_PH, pg_ry));
	if (pg_wait > 0) {
		pg_wait -= dt;
		return;
	}
	pg_bx += pg_vx * dt;
	pg_by += pg_vy * dt;
	if (pg_by < 40 || pg_by > GBH - 40) {
		pg_vy = -pg_vy;
		pg_by = fmaxf(40, fminf(GBH - 40, pg_by));
	}
	if (pg_vx < 0 && pg_bx < 90 && pg_bx > 50 && pg_by > pg_ly - 10 && pg_by < pg_ly + PG_PH + 10) {
		float k = (pg_by - (pg_ly + PG_PH / 2)) / (PG_PH / 2), sp = fminf(hypotf(pg_vx, pg_vy) + 40, 1400);

		pg_vx = sp * cosf(k * 0.9f);
		pg_vy = sp * sinf(k * 0.9f);
		g_score++;
	}
	if (pg_vx > 0 && pg_bx > GBW - 90 && pg_bx < GBW - 50 && pg_by > pg_ry - 10 && pg_by < pg_ry + PG_PH + 10) {
		float k = (pg_by - (pg_ry + PG_PH / 2)) / (PG_PH / 2), sp = fminf(hypotf(pg_vx, pg_vy) + 40, 1400);

		pg_vx = -sp * cosf(k * 0.9f);
		pg_vy = sp * sinf(k * 0.9f);
	}
	if (pg_bx < 0) {
		pg_rs++;
		pg_serve(1);
	}
	if (pg_bx > GBW) {
		pg_ls++;
		g_score += 10;
		pg_serve(-1);
	}
	if (pg_ls >= 7 || pg_rs >= 7)
		g_over = 1;
}

static void pg_draw(void)
{
	char s[8];

	for (float y = 40; y < GBH - 40; y += 50)
		R(GBW / 2.0f - 3, y, 6, 26, 0x30363d);
	snprintf(s, sizeof(s), "%d", pg_ls);
	TC(&font_title, GBW / 2.0f - 120, 50, s, 0xc9d1d9);
	snprintf(s, sizeof(s), "%d", pg_rs);
	TC(&font_title, GBW / 2.0f + 120, 50, s, 0xc9d1d9);
	RR(60, pg_ly, 22, PG_PH, 8, WHITE);
	RR(GBW - 82, pg_ry, 22, PG_PH, 8, WHITE);
	if (pg_bx > 20 && pg_bx < GBW - 20)
		CIRC(pg_bx, pg_by, 13, WHITE);
	if (!g_over && pg_ls + pg_rs == 0 && g_score == 0)
		T(&font_small, -1, GBH - 80, "Up / Down to move, first to 7", GREY);
}

/* ---- the list ---------------------------------------------------------------- */

struct game {
	const char *name;
	void (*start)(void);
	void (*update)(float);
	void (*draw)(void);
};

static const struct game games[8] = {
	{ "Snake", sn_start, sn_update, sn_draw },
	{ "Brick breaker", bk_start, bk_update, bk_draw },
	{ "Runner", rn_start, rn_update, rn_draw },
	{ "Asteroids", as_start, as_update, as_draw },
	{ "2048 tiles", tl_start, tl_update, tl_draw },
	{ "Mines", mn_start, mn_update, mn_draw },
	{ "Invaders", iv_start, iv_update, iv_draw },
	{ "Pong", pg_start, pg_update, pg_draw },
};

/* Picker card icons, centred at (cx, cy). */
static void icon(int k, float cx, float cy)
{
	switch (k) {
	case 0:
		for (int j = 0; j < 6; j++)
			RR(cx - 90 + j * 24, cy - 10, 20, 20, 5, 0x5dcaa5);
		CIRC(cx + 90, cy, 10, 0xe24b4a);
		break;
	case 1:
		for (int r = 0; r < 3; r++)
			for (int j = 0; j < 5; j++)
				RR(cx - 112 + j * 45, cy - 55 + r * 24, 38, 17, 5, mix(0xd6dde6, 0x5c6672, r / 3.0f));
		RR(cx - 38, cy + 45, 76, 9, 4, WHITE);
		CIRC(cx + 14, cy + 22, 7, WHITE);
		break;
	case 2:
		R(cx - 135, cy + 45, 270, 4, 0x6e7681);
		RR(cx - 90, cy, 24, 45, 5, 0xfac775);
		RR(cx + 30, cy + 15, 18, 30, 4, 0xe24b4a);
		break;
	case 3:
		LINE(cx, cy - 25, cx - 18, cy + 22, 3, WHITE);
		LINE(cx, cy - 25, cx + 18, cy + 22, 3, WHITE);
		LINE(cx - 18, cy + 22, cx + 18, cy + 22, 3, WHITE);
		RING(cx - 90, cy - 30, 24, 3, 0xb4b2a9);
		RING(cx + 85, cy - 22, 18, 3, 0xb4b2a9);
		RING(cx + 90, cy + 40, 27, 3, 0xb4b2a9);
		CIRC(cx, cy - 50, 4, 0xfac775);
		break;
	case 4: {
		static const int v[9] = { 2, 4, 8, 16, 0, 2, 4, 8, 16 };

		for (int r = 0; r < 3; r++)
			for (int j = 0; j < 3; j++)
				RR(cx - 75 + j * 52, cy - 70 + r * 48, 46, 42, 7,
				   v[r * 3 + j] ? tl_col(v[r * 3 + j]) : TRACK);
		break;
	}
	case 5:
		for (int r = 0; r < 3; r++)
			for (int j = 0; j < 5; j++)
				R(cx - 120 + j * 48, cy - 60 + r * 42, 45, 39, (r * 5 + j) % 3 ? TRACK : 0x46505f);
		TC(&font_bold, cx - 97, cy - 60, "1", 0x85b7eb);
		TC(&font_bold, cx + 39, cy - 18, "2", 0x97c459);
		R(cx + 80, cy + 30, 14, 14, 0xe24b4a);
		break;
	case 6:
		for (int j = 0; j < 5; j++)
			RR(cx - 120 + j * 51, cy - 55, 34, 22, 5, 0x97c459);
		R(cx - 3, cy - 5, 6, 16, WHITE);
		R(cx - 24, cy + 30, 48, 15, WHITE);
		break;
	default:
		R(cx - 135, cy - 50, 9, 60, WHITE);
		R(cx + 126, cy - 15, 9, 60, WHITE);
		CIRC(cx, cy, 8, WHITE);
		for (float y = cy - 60; y < cy + 60; y += 21)
			R(cx - 2, y, 4, 11, 0x6e7681);
	}
}

#define PK_W 380
#define PK_H 290
#define PK_GAP 40

static uint32_t *pk_static;
static int pk_cached = -1;

static void build_picker(void)
{
	float x0 = (1920 - 4 * PK_W - 3 * PK_GAP) / 2.0f;

	g_origin(0, 0, 1920);
	fill_bg();
	T(&font_title, -1, 80, "Play while you wait", WHITE);
	for (int k = 0; k < 8; k++) {
		float x = x0 + (k % 4) * (PK_W + PK_GAP), y = 300 + (k / 4) * (PK_H + PK_GAP);
		int sel = k == g_sel;

		RR(x, y, PK_W, PK_H, 28, sel ? ACCENT : 0x2a3341);
		RR(x + 3, y + 3, PK_W - 6, PK_H - 6, 25, sel ? 0x1e283a : 0x161b23);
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

/* No games while Windows installs: it unpacks in seconds. */
static int g_off;

/* Returns 1 when the "Play a game" button should be shown. */
static int games_setup(const char *label)
{
	const char *t = getenv("FBUI_TITLE");

	g_off = t && strstr(t, "Windows");
	GS = fminf(W / 1920.0f, H / 1080.0f);
	GOX = (int)((W - 1920 * GS) / 2);
	GOY = (int)((H - 1080 * GS) / 2);
	g_label = label;
	g_t0 = now_s();
	return !g_off;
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
	if (g_off)
		return 0;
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
		if (kpr[K_L] && g_sel % 4) g_sel--;
		if (kpr[K_R] && g_sel % 4 < 3) g_sel++;
		if (kpr[K_U] && g_sel >= 4) g_sel -= 4;
		if (kpr[K_D] && g_sel < 4) g_sel += 4;
		if (kpr[K_O]) {
			g_mode = 0;
			return 0;
		}
		if (!kpr[K_X]) {
			picker(pm);
			return 1;
		}
		g_game = g_sel;
		g_over = 0;
		g_score = 0;
		games[g_game].start();
		g_mode = 2;
		kpr[K_X] = 0;
		/* fall through */
	default:
		if (kpr[K_O]) {
			g_mode = 1;
			picker(pm);
			return 1;
		}
		if (g_over) {
			if (kpr[K_X]) {
				g_over = 0;
				g_score = 0;
				games[g_game].start();
			}
		} else {
			games[g_game].update(dt);
		}
		if (!g_static_ok)
			build_static();
		memcpy(bb, g_static, (size_t)W * H * 4);
		g_origin(GBX, GBY, GBW);
		games[g_game].draw();
		if (g_over)
			over_text(g_game == 5 && mn_won ? "You won" : g_game == 7 ? (pg_ls >= 7 ? "You won" : "PS4 won") : "Game over");
		panel(pm);
		return 1;
	}
}
