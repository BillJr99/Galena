// SPDX-License-Identifier: GPL-3.0-or-later
// ---- Games: Snake, Tetris, Flappy and Pac-Man, the same four the UV-32 has. Included by ui.c (it shares its
// statics: app_title, status_bar, the fonts). The menu lists them; OK or 1-4 starts one, Back goes back to the menu.
// Times are in ms from ui_tick. Everything draws in place (only what moved), so nothing flickers.

enum { GM_MENU = -1, GM_SNAKE, GM_TETRIS, GM_FLAPPY, GM_PAC, GM_N };
static int gm_cur = GM_MENU, gm_sel, gm_dead;
static uint32_t gm_seed = 12345, gm_acc, gm_acc2;
static uint16_t gm_best[GM_N];
static const char *const gm_name[GM_N] = { "Snake", "Tetris", "Flappy", "Pac-Man" };
static const char *const gm_help[GM_N] = { "Steer with the arrows or 2 4 6 8", "4 6 move  2 turn  8 drop  0 slam",
	"Any key flaps", "Steer with the arrows or 2 4 6 8" };
static const color_t gm_col[GM_N] = { C_GREEN, C_PURPLE, C_YELLOW, RGB(255, 204, 0) };

static uint32_t gm_rand(uint32_t n) { gm_seed = gm_seed * 1103515245u + 12345u + board_ticks(); return (gm_seed >> 16) % n; }
static int gm_dir(int k)		// 0 up 1 right 2 down 3 left, -1 none
{
	if (k == K_UP || k == K_2) return 0;
	if (k == K_P2 || k == K_6) return 1;
	if (k == K_DOWN || k == K_8) return 2;
	if (k == K_P1 || k == K_4) return 3;
	return -1;
}
static void gm_head(const char *title, uint32_t score)	// the title on the left, the score on the right
{
	char t[80];
	gfx_fill(0, 22, SAFE_W, 26, C_BG);
	gfx_text(&f_med, 4, 23, title, C_TEXT, C_BG);
	put_u(t, score, 1, ' ');
	gfx_text_r(&f_med, SAFE_W - 4, 23, t, gm_col[gm_cur], C_BG);
}
static void gm_page(void) { gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG); status_bar(); }
static void gm_over(uint32_t score)
{
	char t[80], *p;
	gm_dead = 1;
	if (score > gm_best[gm_cur]) gm_best[gm_cur] = (uint16_t)(score > 65535 ? 65535 : score);
	gfx_round(30, 120, 160, 70, 14, C_GROUP, C_GROUP);
	gfx_text_c(&f_med, SAFE_W / 2, 128, "Game over", C_TEXT, C_GROUP);
	p = put_s(t, "Best "); put_u(p, gm_best[gm_cur], 1, ' ');
	gfx_text_c(&f_tiny, SAFE_W / 2, 152, t, C_DIM, C_GROUP);
	gfx_text_c(&f_tiny, SAFE_W / 2, 168, "OK to play again", C_DIM, C_GROUP);
}

// ---- Snake: 20 x 20 cells of 11 pixels ----
#define SN_W 20
#define SN_H 20
#define SN_MAX 400
#define SN_Y 50
static uint16_t sn_body[SN_MAX];
static int sn_head, sn_len, sn_dir, sn_want, sn_food, sn_score;
static void sn_cell(int c, color_t col) { gfx_fill((c % SN_W) * 11, SN_Y + (c / SN_W) * 11, 10, 10, col); }
static int sn_on(int c) { for (int i = 0; i < sn_len; i++) if (sn_body[(sn_head + SN_MAX - i) % SN_MAX] == c) return 1; return 0; }
static void sn_food_put(void) { do sn_food = (int)gm_rand(SN_W * SN_H); while (sn_on(sn_food)); sn_cell(sn_food, C_RED); }
static void sn_new(void)
{
	gm_page();
	gfx_fill(0, SN_Y, SN_W * 11, SN_H * 11, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 276, gm_help[GM_SNAKE], C_DIM, C_BG);
	sn_len = 4; sn_head = 3; sn_dir = sn_want = 1; sn_score = 0; gm_dead = 0;
	for (int i = 0; i < 4; i++) { sn_body[i] = (uint16_t)(10 * SN_W + 6 + i); sn_cell(sn_body[i], C_GREEN); }
	sn_cell(sn_body[3], RGB(140, 255, 160));
	sn_food_put();
	gm_head("Snake", 0);
}
static void sn_step(void)
{
	int h = sn_body[sn_head], x = h % SN_W, y = h / SN_W, c;
	if (((sn_want + 2) & 3) != sn_dir) sn_dir = sn_want;	// no turning straight back into itself
	if ((sn_dir == 0 && y == 0) || (sn_dir == 2 && y == SN_H - 1) || (sn_dir == 3 && x == 0) || (sn_dir == 1 && x == SN_W - 1)) { gm_over((uint32_t)sn_score); return; }
	c = sn_dir == 0 ? h - SN_W : sn_dir == 2 ? h + SN_W : sn_dir == 1 ? h + 1 : h - 1;
	if (c != sn_food) { sn_cell(sn_body[(sn_head + SN_MAX - (sn_len - 1)) % SN_MAX], C_CARD); sn_len--; }	// the tail moves on
	if (sn_on(c)) { gm_over((uint32_t)sn_score); return; }
	sn_cell(h, C_GREEN);
	sn_head = (sn_head + 1) % SN_MAX; sn_body[sn_head] = (uint16_t)c; sn_len++;
	sn_cell(c, RGB(140, 255, 160));			// the head, lighter
	if (c == sn_food) { sn_score++; gm_head("Snake", (uint32_t)sn_score); if (sn_len < SN_MAX - 1) sn_food_put(); }
}
static void sn_tick(uint32_t ms) { uint32_t pace = sn_len < 44 ? 150u - (uint32_t)sn_len * 2u : 62u; if ((gm_acc += ms) >= pace) { gm_acc = 0; sn_step(); } }
static void sn_key(int k) { int d = gm_dir(k); if (d >= 0) sn_want = d; }

// ---- Tetris: a 10 x 20 well of 12-pixel cells ----
#define TR_X 6
#define TR_Y 50
static uint16_t tr_well[20];
static uint8_t tr_c[20][10];
static int tr_p, tr_r, tr_x, tr_y, tr_nx, tr_fast;
static uint32_t tr_score, tr_lines;
static const uint16_t tr_shape[7] = { 0x0F00, 0x0660, 0x0E40, 0x0C60, 0x06C0, 0x0E80, 0x0E20 };	// I O T Z S L J
static const color_t tr_col[7] = { RGB(0, 220, 255), RGB(255, 214, 10), RGB(191, 90, 242), RGB(255, 69, 58), RGB(48, 209, 88), RGB(255, 159, 10), RGB(10, 132, 255) };
static uint32_t tr_bits(int p, int r)
{
	uint32_t b = tr_shape[p];
	if (p == 1) return b;
	while (r--) {
		uint32_t n = 0;
		for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) if (b & (0x8000u >> (y * 4 + x))) n |= 0x8000u >> (x * 4 + (3 - y));
		b = n;
		while (!(b & 0xF000u)) b <<= 4;
		while (!(b & 0x8888u)) b <<= 1;
	}
	return b;
}
static int tr_fits(int r, int px, int py)
{
	uint32_t b = tr_bits(tr_p, r);
	for (int i = 0; i < 16; i++) if (b & (0x8000u >> i)) {
		int x = px + (i & 3), y = py + (i >> 2);
		if (x < 0 || x >= 10 || y >= 20 || (y >= 0 && (tr_well[y] >> x) & 1)) return 0;
	}
	return 1;
}
static void tr_cell(int x, int y, color_t c) { gfx_fill(TR_X + x * 12, TR_Y + y * 12, 11, 11, c); }
static void tr_piece(int on)
{
	uint32_t b = tr_bits(tr_p, tr_r);
	for (int i = 0; i < 16; i++) if (b & (0x8000u >> i)) { int y = tr_y + (i >> 2); if (y >= 0) tr_cell(tr_x + (i & 3), y, on ? tr_col[tr_p] : C_CARD); }
}
static void tr_well_draw(void) { for (int y = 0; y < 20; y++) for (int x = 0; x < 10; x++) tr_cell(x, y, (tr_well[y] >> x) & 1 ? tr_col[tr_c[y][x]] : C_CARD); }
static void tr_side(void)
{
	char t[80];
	gfx_fill(136, 70, 84, 26, C_BG); put_u(t, tr_lines, 1, ' '); gfx_text(&f_med, 136, 70, t, C_TEXT, C_BG);
	gm_head("Tetris", tr_score);
}
static void tr_next(void)
{
	tr_p = tr_nx; tr_nx = (int)gm_rand(7);
	gfx_fill(136, 130, 52, 28, C_BG);
	for (int i = 0; i < 8; i++) if (tr_shape[tr_nx] & (0x8000u >> i)) gfx_fill(136 + (i & 3) * 12, 130 + (i >> 2) * 12, 11, 11, tr_col[tr_nx]);
	tr_r = 0; tr_x = 3; tr_y = 0; tr_fast = 0;
	if (!tr_fits(0, 3, 0)) gm_over(tr_score); else tr_piece(1);
}
static void tr_new(void)
{
	gm_page();
	gfx_fill(TR_X - 2, TR_Y - 2, 124, 244, C_GROUP);
	gfx_text(&f_tiny, 136, 54, "LINES", C_DIM, C_BG);
	gfx_text(&f_tiny, 136, 112, "NEXT", C_DIM, C_BG);
	gfx_text(&f_tiny, 136, 200, "4 6  move", C_DIM, C_BG);
	gfx_text(&f_tiny, 136, 216, "2 OK  turn", C_DIM, C_BG);
	gfx_text(&f_tiny, 136, 232, "8  faster", C_DIM, C_BG);
	gfx_text(&f_tiny, 136, 248, "0  drop", C_DIM, C_BG);
	memset(tr_well, 0, sizeof tr_well); tr_score = tr_lines = 0; gm_dead = 0;
	tr_nx = (int)gm_rand(7);
	tr_well_draw(); tr_side(); tr_next();
}
static void tr_land(void)
{
	uint32_t b = tr_bits(tr_p, tr_r), got = 0;
	for (int i = 0; i < 16; i++) if (b & (0x8000u >> i) && tr_y + (i >> 2) >= 0) {
		tr_well[tr_y + (i >> 2)] |= (uint16_t)(1u << (tr_x + (i & 3)));
		tr_c[tr_y + (i >> 2)][tr_x + (i & 3)] = (uint8_t)tr_p;
	}
	for (int y = 19; y >= 0; y--) if (tr_well[y] == 0x3FF) {	// a full line goes; everything above drops
		for (int k = y; k > 0; k--) { tr_well[k] = tr_well[k - 1]; memcpy(tr_c[k], tr_c[k - 1], 10); }
		tr_well[0] = 0; got++; y++;
	}
	if (got) { tr_lines += got; tr_score += got * got * 100; tr_well_draw(); }
	tr_score++;
	tr_side(); tr_next();
}
static void tr_tick(uint32_t ms)
{
	uint32_t pace = tr_fast ? 20u : tr_lines < 40 ? 600u - tr_lines * 12u : 120u;
	if ((gm_acc += ms) < pace) return;
	gm_acc = 0;
	if (tr_fits(tr_r, tr_x, tr_y + 1)) { tr_piece(0); tr_y++; tr_piece(1); } else tr_land();
}
static void tr_key(int k)
{
	int nr = (tr_r + 1) & 3;
	if (k == K_0 || k == K_HASH) { tr_piece(0); while (tr_fits(tr_r, tr_x, tr_y + 1)) { tr_y++; tr_score++; } tr_piece(1); tr_land(); return; }
	tr_piece(0);
	if ((k == K_P1 || k == K_4) && tr_fits(tr_r, tr_x - 1, tr_y)) tr_x--;
	else if ((k == K_P2 || k == K_6) && tr_fits(tr_r, tr_x + 1, tr_y)) tr_x++;
	else if (k == K_UP || k == K_OK || k == K_2 || k == K_5) {
		if (tr_fits(nr, tr_x, tr_y)) tr_r = nr;
		else if (tr_fits(nr, tr_x - 1, tr_y)) { tr_r = nr; tr_x--; }	// off the wall
		else if (tr_fits(nr, tr_x + 1, tr_y)) { tr_r = nr; tr_x++; }
	} else if (k == K_DOWN || k == K_8) tr_fast = 1;
	tr_piece(1);
}

// ---- Flappy: any key flaps. Positions in 1/16 pixel, a frame every 20 ms ----
#define FL_TOP 48
#define FL_GND 272
#define FL_SKY RGB(78, 192, 202)
#define FL_PIPE RGB(94, 208, 80)
#define FL_LIP RGB(72, 160, 48)
#define FL_DIRT RGB(222, 214, 150)
#define FL_GAP 80
#define FL_BX 44
static int32_t fl_y, fl_v;
static int fl_px, fl_gap, fl_score, fl_go, fl_passed;
static void fl_bird(int on)
{
	int y = fl_y >> 4;
	if (!on) { gfx_fill(FL_BX, y, 22, 16, FL_SKY); return; }
	gfx_round(FL_BX, y, 18, 15, 6, RGB(255, 214, 0), FL_SKY);
	gfx_fill(FL_BX + 2, y + 7, 8, 5, RGB(255, 250, 200));
	gfx_fill(FL_BX + 11, y + 3, 4, 4, C_TEXT);
	gfx_fill(FL_BX + 13, y + 4, 2, 2, C_BG);
	gfx_fill(FL_BX + 16, y + 8, 6, 4, RGB(255, 80, 0));
}
static void fl_pipe(int x, int full)	// the pipe at x (44 wide: lips 44, body 40); only the 2-pixel edges unless full
{
	int t = fl_gap - 14, b = fl_gap + FL_GAP;
	if (full) {
		gfx_fill(x + 44, FL_TOP, 4, FL_GND - FL_TOP, FL_SKY);
		gfx_fill(x + 2, FL_TOP, 40, t - FL_TOP, FL_PIPE); gfx_fill(x, t, 44, 14, FL_LIP);
		gfx_fill(x, b, 44, 14, FL_LIP); gfx_fill(x + 2, b + 14, 40, FL_GND - b - 14, FL_PIPE);
		return;
	}
	gfx_fill(x + 2, FL_TOP, 2, t - FL_TOP, FL_PIPE); gfx_fill(x + 42, FL_TOP, 2, t - FL_TOP, FL_SKY);
	gfx_fill(x, t, 2, 14, FL_LIP); gfx_fill(x + 44, t, 2, 14, FL_SKY);
	gfx_fill(x, b, 2, 14, FL_LIP); gfx_fill(x + 44, b, 2, 14, FL_SKY);
	gfx_fill(x + 2, b + 14, 2, FL_GND - b - 14, FL_PIPE); gfx_fill(x + 42, b + 14, 2, FL_GND - b - 14, FL_SKY);
}
static void fl_show(void)
{
	char t[80], *p;
	gm_head("Flappy", (uint32_t)fl_score);
	p = put_s(t, "Best "); put_u(p, gm_best[GM_FLAPPY], 1, ' ');
	gfx_fill(0, 286, SAFE_W, 18, FL_DIRT);
	gfx_text_c(&f_tiny, SAFE_W / 2, 288, t, RGB(138, 68, 16), FL_DIRT);
}
static void fl_new(void)
{
	gm_page();
	gfx_fill(0, FL_TOP, SAFE_W, FL_GND - FL_TOP, FL_SKY);
	gfx_fill(0, FL_GND, SAFE_W, 5, FL_LIP);
	gfx_fill(0, FL_GND + 5, SAFE_W, SAFE_H - FL_GND - 5, FL_DIRT);
	fl_y = 140 << 4; fl_v = 0; fl_px = 260; fl_gap = 120; fl_score = 0; fl_go = 0; fl_passed = 0; gm_dead = 0;
	fl_show(); fl_bird(1);
	gfx_text_c(&f_small, SAFE_W / 2, 200, "Press any key", C_TEXT, FL_SKY);
}
static void fl_frame(void)
{
	fl_bird(0);
	fl_v += 9; if (fl_v > 110) fl_v = 110;	// gravity
	fl_y += fl_v;
	fl_px -= 2;
	if (fl_px < -46) { fl_px = SAFE_W; fl_gap = 64 + (int)gm_rand(100); fl_passed = 0; }
	if (fl_px < SAFE_W) fl_pipe(fl_px, fl_px + 48 > SAFE_W);
	if (!fl_passed && fl_px + 44 < FL_BX) { fl_passed = 1; fl_score++; fl_show(); }
	fl_bird(1);
	int y = fl_y >> 4;
	if (fl_y < (FL_TOP << 4) || y + 15 > FL_GND || (fl_px < FL_BX + 22 && fl_px + 44 > FL_BX && (y < fl_gap || y + 15 > fl_gap + FL_GAP))) gm_over((uint32_t)fl_score);
}
static void fl_tick(uint32_t ms) { if (!fl_go) return; gm_acc += ms; while (gm_acc >= 20 && !gm_dead) { gm_acc -= 20; fl_frame(); } }
static void fl_key(int k)
{
	(void)k;
	if (!fl_go) { fl_go = 1; gm_acc = 0; gfx_fill(0, 196, SAFE_W, 24, FL_SKY); }
	fl_v = -95;				// flap
}

// ---- Pac-Man: a 19 x 21 maze of 11-pixel tiles, three ghosts ----
// The maze is its left half (columns 0-9, 9 the middle), mirrored. '#' wall, '.' dot, 'o' power pill,
// '-' the ghost-house door (ghosts only). Row 9 wraps round at the sides.
#define PM_W 19
#define PM_H 21
#define PM_X 5
#define PM_Y 50
static const char pm_map[PM_H][11] = {
	"##########", "#........#", "#o##.###.#", "#.........", "#.##.#.###", "#....#...#", "####.### #",
	"   #.#    ", "####.# ##-", "    .  #  ", "####.# ###", "   #.#    ", "####.# ###", "#........#",
	"#.##.###.#", "#o.#......", "##.#.#.###", "#....#...#", "#.######.#", "#.........", "##########" };
static uint32_t pm_dots[PM_H];
static uint8_t pm_x[4], pm_y[4], pm_d[4];		// 0 Pac-Man, 1-3 ghosts; direction 0 up 1 right 2 down 3 left
static int pm_want, pm_fright, pm_lives, pm_left, pm_pace, pm_tseed;
static uint32_t pm_score;
static const color_t pm_col[4] = { RGB(255, 230, 0), RGB(255, 40, 40), RGB(255, 140, 200), RGB(0, 230, 255) };
static const uint8_t pm_disc[9] = { 3, 7, 9, 9, 9, 9, 9, 7, 3 };
#define PM_WALL RGB(33, 40, 190)
#define PM_DOT RGB(255, 184, 174)
static char pm_at(int x, int y) { return pm_map[y][x < 10 ? x : 18 - x]; }
static int pm_wall(int x, int y, int ghost) { char c = pm_at(x, y); return c == '#' || (c == '-' && !ghost); }
static void pm_cell(int x, int y)
{
	int px = PM_X + x * 11, py = PM_Y + y * 11;
	char c = pm_at(x, y);
	if (c == '#') {				// walls as rounded outlines: fill, then cut the inside where the neighbours are walls too
		gfx_fill(px, py, 11, 11, C_BG);
		int up = y > 0 && pm_at(x, y - 1) == '#', dn = y < PM_H - 1 && pm_at(x, y + 1) == '#';
		int lf = x > 0 && pm_at(x - 1, y) == '#', rt = x < PM_W - 1 && pm_at(x + 1, y) == '#';
		gfx_fill(px + (lf ? 0 : 3), py + 3, 11 - (lf ? 0 : 3) - (rt ? 0 : 3), 5, PM_WALL);
		gfx_fill(px + 3, py + (up ? 0 : 3), 5, 11 - (up ? 0 : 3) - (dn ? 0 : 3), PM_WALL);
		return;
	}
	gfx_fill(px, py, 11, 11, C_BG);
	if (c == '-') gfx_fill(px, py + 5, 11, 2, RGB(255, 140, 200));
	if ((pm_dots[y] >> x) & 1) {
		if (c == 'o') gfx_round(px + 1, py + 1, 9, 9, 4, PM_DOT, C_BG);
		else gfx_fill(px + 4, py + 4, 3, 3, PM_DOT);
	}
}
static void pm_actor(int i)
{
	int px = PM_X + 1 + pm_x[i] * 11, py = PM_Y + 1 + pm_y[i] * 11;
	color_t c = i && pm_fright ? RGB(33, 33, 255) : pm_col[i];
	for (int r = 0; r < 9; r++) { int w = i && r > 3 ? 9 : pm_disc[r]; gfx_fill(px + ((9 - w) >> 1), py + r, w, 1, c); }
	if (!i) {				// the mouth, towards where it is going
		int d = pm_d[0];
		gfx_fill(d == 1 ? px + 5 : d == 3 ? px : px + 3, d == 0 ? py : d == 2 ? py + 5 : py + 3, d & 1 ? 4 : 3, d & 1 ? 3 : 4, C_BG);
	} else {
		gfx_fill(px + 1, py + 8, 2, 1, C_BG); gfx_fill(px + 6, py + 8, 2, 1, C_BG);
		gfx_fill(px + 1, py + 2, 3, 3, C_TEXT); gfx_fill(px + 5, py + 2, 3, 3, C_TEXT);
		gfx_fill(px + 2, py + 3, 1, 2, RGB(0, 0, 160)); gfx_fill(px + 6, py + 3, 1, 2, RGB(0, 0, 160));
	}
}
static void pm_show(void)
{
	gm_head("Pac-Man", pm_score);
	gfx_fill(0, 284, SAFE_W, 14, C_BG);
	for (int i = 0; i < pm_lives; i++) { int x = 8 + i * 16; for (int r = 0; r < 9; r++) gfx_fill(x + ((9 - pm_disc[r]) >> 1), 286 + r, pm_disc[r], 1, pm_col[0]); gfx_fill(x + 5, 289, 4, 3, C_BG); }
}
static void pm_home(void)
{
	static const uint8_t sx[4] = { 9, 9, 8, 10 }, sy[4] = { 15, 7, 9, 9 };
	for (int i = 0; i < 4; i++) { pm_cell(pm_x[i], pm_y[i]); pm_x[i] = sx[i]; pm_y[i] = sy[i]; pm_d[i] = i ? 0 : 3; }
	pm_want = 3; pm_fright = 0;
	for (int i = 0; i < 4; i++) pm_actor(i);
}
static void pm_level(void)
{
	pm_left = 0;
	for (int y = 0; y < PM_H; y++) {
		pm_dots[y] = 0;
		for (int x = 0; x < PM_W; x++) { char c = pm_at(x, y); if (c == '.' || c == 'o') { pm_dots[y] |= 1u << x; pm_left++; } pm_cell(x, y); }
	}
	pm_home();
}
static void pm_new(void)
{
	gm_page();
	pm_score = 0; pm_lives = 3; pm_pace = 150; gm_dead = 0; gm_acc2 = 0;
	pm_level(); pm_show();
}
static int pm_next(int i, int d, int *nx, int *ny)
{
	int x = pm_x[i], y = pm_y[i];
	if (d == 1) x = x == PM_W - 1 ? 0 : x + 1;
	else if (d == 3) x = x ? x - 1 : PM_W - 1;
	else if (d == 0) y--; else y++;
	*nx = x; *ny = y;
	return y >= 0 && y < PM_H && !pm_wall(x, y, i);
}
static void pm_hit(void)
{
	for (int g = 1; g < 4; g++) {
		if (pm_x[g] != pm_x[0] || pm_y[g] != pm_y[0]) continue;
		if (pm_fright) { pm_cell(pm_x[g], pm_y[g]); pm_x[g] = 9; pm_y[g] = 9; pm_score += 200; pm_show(); pm_actor(0); pm_actor(g); }
		else {
			if (pm_lives) pm_lives--;
			pm_show();
			if (!pm_lives) { gm_over(pm_score); return; }
			pm_home();
			return;
		}
	}
}
static void pm_move_pac(void)
{
	int nx, ny;
	if (pm_next(0, pm_want, &nx, &ny)) pm_d[0] = (uint8_t)pm_want;
	if (pm_next(0, pm_d[0], &nx, &ny)) {
		pm_cell(pm_x[0], pm_y[0]);
		pm_x[0] = (uint8_t)nx; pm_y[0] = (uint8_t)ny;
		if ((pm_dots[ny] >> nx) & 1) {
			pm_dots[ny] &= ~(1u << nx); pm_left--;
			if (pm_at(nx, ny) == 'o') { pm_score += 50; pm_fright = 40; } else pm_score += 10;
			gm_head("Pac-Man", pm_score);
			if (!pm_left) { if (pm_pace > 100) pm_pace -= 10; pm_level(); return; }
		}
	}
	pm_actor(0);
	pm_hit();
}
static void pm_move_ghosts(void)
{
	int nx, ny;
	if (pm_fright) pm_fright--;
	for (int g = 1; g < 4; g++) {
		int best = 9, tx = pm_x[0], ty = pm_y[0];
		uint32_t bd = 0xFFFFFFFFu;
		if (pm_y[g] == 9 && pm_x[g] >= 8 && pm_x[g] <= 10) { tx = 9; ty = 7; }	// leave the house
		else if (g == 2) { tx = pm_x[0] + (pm_d[0] == 1 ? 4 : pm_d[0] == 3 ? -4 : 0); ty = pm_y[0] + (pm_d[0] == 2 ? 4 : pm_d[0] == 0 ? -4 : 0); }
		else if (g == 3 && (++pm_tseed & 3) == 0) { tx = 18 - pm_x[0]; ty = 20 - pm_y[0]; }
		for (int d = 0; d < 4; d++) {
			uint32_t dist;
			if (((d + 2) & 3) == pm_d[g] || !pm_next(g, d, &nx, &ny)) continue;
			if (pm_fright) dist = gm_rand(1000);
			else { int dx = nx - tx, dy = ny - ty; dist = (uint32_t)(dx * dx + dy * dy); }
			if (dist < bd) { bd = dist; best = d; }
		}
		if (best == 9) best = (pm_d[g] + 2) & 3;
		if (pm_next(g, best, &nx, &ny)) { pm_cell(pm_x[g], pm_y[g]); pm_x[g] = (uint8_t)nx; pm_y[g] = (uint8_t)ny; pm_d[g] = (uint8_t)best; }
	}
	for (int i = 0; i < 4; i++) pm_actor(i);
	pm_hit();
}
static void pm_tick(uint32_t ms)
{
	if ((gm_acc += ms) >= (uint32_t)pm_pace) { gm_acc = 0; pm_move_pac(); }
	if (!gm_dead && (gm_acc2 += ms) >= (uint32_t)(pm_pace + 20 + (pm_fright ? 100 : 0))) { gm_acc2 = 0; pm_move_ghosts(); }
}
static void pm_key(int k) { int d = gm_dir(k); if (d >= 0) pm_want = d; }

// ---- the menu, and the glue ----
static void games_menu(void)
{
	char t[80], *p;
	app_title("Games");
	for (int i = 0; i < GM_N; i++) {
		int y = 62 + i * 52, sel = i == gm_sel;
		color_t bg = sel ? (SEL_ON ? C_SELBG : C_GROUP) : C_CARD;
		gfx_round(CARD_X, y, CARD_W, 46, 12, bg, C_BG);
		gfx_round(CARD_X + 8, y + 7, 32, 32, 8, gm_col[i], bg);
		t[0] = (char)('1' + i); t[1] = 0;
		gfx_text_c(&f_med, CARD_X + 24, y + 11, t, C_BG, gm_col[i]);
		gfx_text(&f_med, CARD_X + 50, y + 5, gm_name[i], SEL_TX(C_TEXT, sel), bg);
		p = put_s(t, "Best "); put_u(p, gm_best[i], 1, ' ');
		gfx_text(&f_tiny, CARD_X + 50, y + 27, t, SEL_TX(C_DIM, sel), bg);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, "OK or 1-4 to play", C_DIM, C_BG);
}
static void game_start(int g)
{
	gm_cur = g; gm_acc = gm_acc2 = 0;
	if (g == GM_SNAKE) sn_new(); else if (g == GM_TETRIS) tr_new(); else if (g == GM_FLAPPY) fl_new(); else pm_new();
}
static void games_open(void) { gm_cur = GM_MENU; }
static void games_draw(void)		// the whole screen again (after a toast), the game as it stands
{
	if (gm_cur == GM_MENU) { games_menu(); return; }
	gm_page();
	if (gm_cur == GM_SNAKE) {
		gfx_fill(0, SN_Y, SN_W * 11, SN_H * 11, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 276, gm_help[GM_SNAKE], C_DIM, C_BG);
		for (int i = 0; i < sn_len; i++) sn_cell(sn_body[(sn_head + SN_MAX - i) % SN_MAX], i ? C_GREEN : RGB(140, 255, 160));
		sn_cell(sn_food, C_RED); gm_head("Snake", (uint32_t)sn_score);
	} else if (gm_cur == GM_TETRIS) {
		gfx_fill(TR_X - 2, TR_Y - 2, 124, 244, C_GROUP);
		gfx_text(&f_tiny, 136, 54, "LINES", C_DIM, C_BG); gfx_text(&f_tiny, 136, 112, "NEXT", C_DIM, C_BG);
		gfx_text(&f_tiny, 136, 200, "4 6  move", C_DIM, C_BG); gfx_text(&f_tiny, 136, 216, "2 OK  turn", C_DIM, C_BG);
		gfx_text(&f_tiny, 136, 232, "8  faster", C_DIM, C_BG); gfx_text(&f_tiny, 136, 248, "0  drop", C_DIM, C_BG);
		tr_well_draw(); tr_side();
		for (int i = 0; i < 8; i++) if (tr_shape[tr_nx] & (0x8000u >> i)) gfx_fill(136 + (i & 3) * 12, 130 + (i >> 2) * 12, 11, 11, tr_col[tr_nx]);
		if (!gm_dead) tr_piece(1);
	} else if (gm_cur == GM_FLAPPY) {
		gfx_fill(0, FL_TOP, SAFE_W, FL_GND - FL_TOP, FL_SKY);
		gfx_fill(0, FL_GND, SAFE_W, 5, FL_LIP); gfx_fill(0, FL_GND + 5, SAFE_W, SAFE_H - FL_GND - 5, FL_DIRT);
		if (fl_px < SAFE_W) fl_pipe(fl_px, 1);
		fl_show(); fl_bird(1);
	} else {
		for (int y = 0; y < PM_H; y++) for (int x = 0; x < PM_W; x++) pm_cell(x, y);
		for (int i = 0; i < 4; i++) pm_actor(i);
		pm_show();
	}
	if (gm_dead) { gm_dead = 0; gm_over(0); }	// the box again (the best score is kept)
}
static int games_back(void) { if (gm_cur == GM_MENU) return 0; gm_cur = GM_MENU; games_menu(); return 1; }
static void games_key(int k)
{
	if (gm_cur == GM_MENU) {
		if (k == K_UP || k == K_DOWN) { gm_sel = (gm_sel + (k == K_UP ? GM_N - 1 : 1)) % GM_N; games_menu(); }
		else if (k >= K_1 && k <= K_4) game_start(k - K_1);
		else if (k == K_OK) game_start(gm_sel);
		return;
	}
	if (gm_dead) { if (k == K_OK) game_start(gm_cur); return; }
	if (gm_cur == GM_SNAKE) sn_key(k); else if (gm_cur == GM_TETRIS) tr_key(k); else if (gm_cur == GM_FLAPPY) fl_key(k); else pm_key(k);
}
static void games_tick(uint32_t ms)
{
	if (gm_cur == GM_MENU || gm_dead) return;
	if (gm_cur == GM_SNAKE) sn_tick(ms); else if (gm_cur == GM_TETRIS) tr_tick(ms); else if (gm_cur == GM_FLAPPY) fl_tick(ms); else pm_tick(ms);
}
