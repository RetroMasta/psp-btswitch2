/* v8.10 (BTSwitch 2) : dessin du volet, des menus et des badges.
 * Fichier partage par main.c (PSP) et par le harnais d'apercu (apercu/rendu-v810.c) :
 * l'apercu sort exactement du meme code que le plugin.
 * L'inclusion fournit : UB, mix(), to16(), les cfg*, COLS, hpCached, autoOff, pairState, menuPage,
 * menuSel, desired, MODE_HP, menu2.h, badges.h, msx[], ART_*, B_*, MENU_MS() (horloge en ms),
 * voletAnim (0..1000 : descente du volet). */

#define PG_MAIN  0       /* Reglages */
#define PG_PREF  1       /* Theme */
#define PG_VOLET 2
#define MROWS  5
#define P1ROWS 5
#define MBW 280
#define MBH 240
#define SHADOW 3

typedef struct { int x, y, w, h, r, flat, shadow; unsigned int panel, edge; } MGeo;
static void menuGeo(int page, MGeo *g)
{
    g->r = cfgRetro ? 0 : 16; g->flat = 0; g->shadow = !cfgRetro;
    if (page == PG_VOLET) {
        /* v8.10 : carte entiere comme les menus (4 coins ronds, contour complet), 8 px sous le haut (RetroMasta) */
        g->w = 280; g->h = 74; g->x = (480 - 280) / 2; if (!cfgRetro) g->r = 14;
        /* descente : de hors ecran a y = 8, freinee a la fin */
        int p = 1000 - voletAnim;   /* 1000 -> 0 */
        g->y = 8 - (g->h + 8 + SHADOW + 2) * p / 1000 * p / 1000;
    } else if (page == PG_PREF) { g->w = 264; g->h = 215; g->x = 204; g->y = (272 - 215) / 2; }
    else { g->w = 264; g->h = 215; g->x = (480 - 264) / 2; g->y = (272 - 215) / 2; }
}

/* ---- themes : Moderne / Retro x Sombre / Clair ---- */
static unsigned int tPanel, tSel, tLine, tDim, tTxt, tTxtSel, tIco, tEdge, tOff, tAcc, tBadgeBg, tBadgeTxt;
#define C_ACC   0xFFFF9C40   /* R64 G156 B255 */
#define C_OK    0xFF82D25A   /* R90 G210 B130 */
#define C_WARNT 0xFF00A0FF   /* R255 G160 B0  */
static void themeApply(void)
{
    if (cfgRetro && cfgLight) {
        tPanel = 0xFFDADEDE; tEdge = 0xFF282828; tTxt = 0xFF141414; tDim = 0xFF646464; tSel = 0xFF141414;
        tTxtSel = 0xFFE6EBEB; tAcc = 0xFFC85A14; tLine = 0xFF646464; tIco = tTxt; tOff = tDim;
        tBadgeBg = tPanel; tBadgeTxt = tTxt;
    } else if (cfgRetro) {
        tPanel = 0xFF000000; tEdge = 0xFFC8C8C8; tTxt = 0xFFE6E6E6; tDim = 0xFF8C8C8C; tSel = 0xFFE6E6E6;
        tTxtSel = 0xFF000000; tAcc = 0xFFFFAA50; tLine = 0xFF8C8C8C; tIco = tTxt; tOff = tDim;
        tBadgeBg = tPanel; tBadgeTxt = tTxt;
    } else if (cfgLight) {
        tPanel = 0xFFFAF7F6; tSel = 0xFFEEE4E0; tLine = 0xFFE7E0DE; tDim = 0xFF7A6E6C; tTxt = 0xFF201918;
        tTxtSel = 0xFF140E0C; tIco = 0xFF3C3430; tEdge = 0xFFDAD0CD; tOff = 0xFFDED5D2; tAcc = C_ACC;
        tBadgeBg = 0xFFFAF7F6; tBadgeTxt = 0xFF201918;
    } else {
        tPanel = 0xFF1B1514; tSel = 0xFF3C3230; tLine = 0xFF362E2D; tDim = 0xFFA29896; tTxt = 0xFFE8E2E1;
        tTxtSel = 0xFFFFFFFF; tIco = 0xFFD2CAC8; tEdge = 0xFF5A4E4C; tOff = 0xFF463C3A; tAcc = C_ACC;
        tBadgeBg = 0xFF000000; tBadgeTxt = 0xFFFFFFFF;
    }
}

/* ---- textes (codes : 80 e aigu, 81 e grave, 82 c cedille, 83 a grave, 84 <, 85 >, 8A rond, 8D E aigu,
 *      8E croix, 8F points de suspension, 90 o circonflexe) ---- */
static const char *const MLANG[2] = { "Fran" "\x82" "ais", "English" };
static const char *const MSTYLE[2][2] = { { "Moderne", "R" "\x80" "tro" }, { "Modern", "Retro" } };
static const char *const MFOND[2][2] = { { "Sombre", "Clair" }, { "Dark", "Light" } };
static const char *const MSONS[2][3] = { { "Tous", "Connexion", "Aucun" }, { "All", "Connection", "None" } };
static const char *const MSW[2][4] = { { "Touche son " "\x8E" "2", "Interrupteur Wi-Fi", "Les deux", "D" "\x80" "sactiv" "\x80" },
                                       { "Sound button " "\x8E" "2", "Wi-Fi switch", "Both", "Off" } };
static const char *const MBADGE[2][3] = { { "Ic" "\x90" "ne + texte", "Ic" "\x90" "ne seule", "Masqu" "\x80" },
                                          { "Icon + text", "Icon only", "Hidden" } };
static const char *const P0LAB[2][MROWS] = {
    { "Basculer avec", "Langue", "Sons", "Badge en jeu", "Th" "\x81" "me" },
    { "Toggle with", "Language", "Sounds", "In-game badge", "Theme" } };
static const char *const P1LAB[2][P1ROWS] = {
    { "Style", "Fond", "Couleur Bluetooth", "Couleur haut-parleurs", "Opacit" "\x80" " du badge" },
    { "Style", "Background", "Bluetooth colour", "Speakers colour", "Badge opacity" } };
static const char *const MOUT[2][2] = { { "\x8D" "couteurs", "Haut-parleurs" }, { "Headphones", "Speakers" } };
static int swIdx(void) { return cfgDouble && !cfgWlan ? 0 : !cfgDouble && cfgWlan ? 1 : cfgDouble ? 2 : 3; }
static void swSet(int k) { cfgDouble = (k == 0 || k == 2); cfgWlan = (k == 1 || k == 2); }
static int badgeIdx(void) { return !cfgIconeJeux ? 2 : cfgTexte ? 0 : 1; }
static void badgeSet(int k) { cfgIconeJeux = k != 2; cfgTexte = k != 1; }
/* v8.10b : sortie reelle : sans ecouteurs connectes, le son sort des haut-parleurs (RetroMasta : la case doit suivre l'etat) */
static int outIsHp(void) { return desired == MODE_HP || hpCached != 1; }
static int pairOk(void) { return hpCached == 1 && cfgBt && !autoOff; }   /* Appairer possible seulement si connecte */

/* ---- polices ---- */
static int fIdx(unsigned char c)
{
    if (c >= 32 && c < 127) return c - 32;
    if (c >= 0x80 && c < 0x92) return 95 + (c - 0x80);
    return -1;
}
static int fW(const MFont *f, const char *s)
{
    int w = 0;
    for (; *s; s++) { int i = fIdx((unsigned char)*s); if (i >= 0) w += f->adv[i]; }
    return w;
}
static void fDraw(UB base, int bw, int fmt, const MFont *f, int x, int yc, const char *s, unsigned int col, int alpha)
{
    int y = yc - f->th / 2;
    for (; *s; s++) {
        int i = fIdx((unsigned char)*s);
        if (i < 0) continue;
        const unsigned char *d = f->data + f->off[i];
        int w = f->w[i];
        for (int ty = 0; ty < f->th; ty++)
            for (int tx = 0; tx < w; tx++) {
                int k = ty * w + tx;
                int a4 = (d[k >> 1] >> ((k & 1) * 4)) & 15;
                if (a4 && x + tx >= 0 && x + tx < 480) mix(base, (y + ty) * bw + x + tx, fmt, col, (a4 * 17 * alpha) >> 8);
            }
        x += f->adv[i];
    }
}
/* police pixel 8x8 de la PSP (msx) pour le style Retro ; codes du menu -> jeu de caracteres msx */
static unsigned char pMap(unsigned char c)
{
    switch (c) {
        case 0x80: return 0x82; case 0x81: return 0x8A; case 0x82: return 0x87; case 0x83: return 0x85;
        case 0x84: return '<'; case 0x85: return '>'; case 0x8A: return 'o'; case 0x8D: return 0x90;
        case 0x8E: return 'x'; case 0x8F: return '.'; case 0x90: return 0x93; case 0x91: return 0x88;
    }
    return c;
}
static int pW(const char *s, int sc) { int n = 0; for (; *s; s++) n += (*s == '\x8F') ? 3 : 1; return n * 7 * sc; }   /* avance de 7 px, comme pspDebugScreen */
static void pDraw(UB base, int bw, int fmt, int x, int yc, const char *s, unsigned int col, int sc)
{
    int y0 = yc - 4 * sc;
    for (; *s; s++) {
        int rep = (*s == '\x8F') ? 3 : 1;
        unsigned char c = pMap((unsigned char)*s);
        while (rep--) {
            for (int r = 0; r < 8; r++) {
                unsigned char b = msx[c * 8 + r];
                if (!b) continue;
                for (int k = 0; k < 8; k++)
                    if (b & (0x80 >> k))
                        for (int a = 0; a < sc; a++) for (int bb = 0; bb < sc; bb++) {
                            int px = x + k * sc + a;
                            if (px >= 0 && px < 480) mix(base, (y0 + r * sc + bb) * bw + px, fmt, col, 255);
                        }
            }
            x += 7 * sc;
        }
    }
}
/* texte selon le style */
static int tW(const MFont *f, const char *s) { return cfgRetro ? pW(s, 1) : fW(f, s); }
static void tDraw(UB base, int bw, int fmt, const MFont *f, int x, int yc, const char *s, unsigned int col)
{
    if (cfgRetro) pDraw(base, bw, fmt, x, yc, s, col, 1); else fDraw(base, bw, fmt, f, x, yc, s, col, 255);
}
static void icoDraw(UB base, int bw, int fmt, const unsigned char *m, int cx, int cy, unsigned int col)
{
    int x0 = cx - ICO2_S / 2, y0 = cy - ICO2_S / 2;
    for (int y = 0; y < ICO2_S; y++)
        for (int x = 0; x < ICO2_S; x++) {
            int k = y * ICO2_S + x;
            int a4 = (m[k >> 1] >> ((k & 1) * 4)) & 15;
            if (a4) mix(base, (y0 + y) * bw + x0 + x, fmt, col, a4 * 17);
        }
}
static int isqrt16(int v)   /* renvoie sqrt(v) * 16 */
{
    if (v <= 0) return 0;
    int x = v * 256, r = x > 65535 ? 4096 : 256;
    for (int i = 0; i < 8; i++) r = (r + x / r) / 2;
    return r;
}
static void mfRect(UB base, int bw, int fmt, int x0, int y0, int w, int h, int r, unsigned int col, int a)
{
    unsigned int c16 = to16(col, fmt);
    for (int y = 0; y < h; y++) {
        int cy = y < r ? r - y : (y >= h - r ? y - (h - 1 - r) : 0);
        int row = (y0 + y) * bw + x0;
        int xa = cy ? r : 0, xb = cy ? w - r : w;
        if (a >= 255) {
            if (fmt == 3) { unsigned int *p = (unsigned int *)base + row; for (int x = xa; x < xb; x++) p[x] = col; }
            else { unsigned short *p = (unsigned short *)base + row; for (int x = xa; x < xb; x++) p[x] = c16; }
        } else for (int x = xa; x < xb; x++) mix(base, row + x, fmt, col, a);
        if (!cy) continue;
        for (int x = 0; x < w; x++) {
            if (x == r) { x = w - r - 1; continue; }
            int cx = x < r ? r - x : x - (w - 1 - r);
            int aa = a;
            int cov = (r * 16 + 8) - isqrt16(cx * cx + cy * cy);
            if (cov <= 0) continue;
            if (cov < 16) aa = a * cov / 16;
            mix(base, row + x, fmt, col, aa);
        }
    }
}
static void mfDot(UB base, int bw, int fmt, int cx, int cy, int r, unsigned int col)
{
    for (int y = -r - 1; y <= r + 1; y++)
        for (int x = -r - 1; x <= r + 1; x++) {
            int cov = (r * 16 + 8) - isqrt16(x * x + y * y);
            if (cov <= 0) continue;
            mix(base, (cy + y) * bw + cx + x, fmt, col, cov >= 16 ? 255 : cov * 16);
        }
}
static void hLine(UB base, int bw, int fmt, int x0, int x1, int y, unsigned int c) { for (int x = x0; x < x1; x++) mix(base, y * bw + x, fmt, c, 255); }
static void boxLine(UB base, int bw, int fmt, int x0, int y0, int w, int h, unsigned int c)
{
    hLine(base, bw, fmt, x0, x0 + w, y0, c); hLine(base, bw, fmt, x0, x0 + w, y0 + h - 1, c);
    for (int y = y0; y < y0 + h; y++) { mix(base, y * bw + x0, fmt, c, 255); mix(base, y * bw + x0 + w - 1, fmt, c, 255); }
}
/* ---- touches de manette dessinees en formes (centrees au pixel pres sur cx, cy) ---- */
#define K_CROSS  0xFFFFA06E   /* R110 G160 B255 */
#define K_CIRCLE 0xFF5A5AFF   /* R255 G90 B90  */
static void keyDraw(UB base, int bw, int fmt, int cx, int cy, int circle)
{
    unsigned int c = circle ? K_CIRCLE : K_CROSS;
    if (cfgRetro) {   /* touche carree pixel 11x11, symbole pixel */
        boxLine(base, bw, fmt, cx - 5, cy - 5, 11, 11, tDim);
        if (circle) {
            static const char *const O[7] = { "..###..", ".#...#.", "#.....#", "#.....#", "#.....#", ".#...#.", "..###.." };
            for (int y = 0; y < 7; y++) for (int x = 0; x < 7; x++) if (O[y][x] == '#') mix(base, (cy - 3 + y) * bw + cx - 3 + x, fmt, c, 255);
        } else for (int i = -3; i <= 3; i++) { mix(base, (cy + i) * bw + cx + i, fmt, c, 255); mix(base, (cy + i) * bw + cx - i, fmt, c, 255); }
        return;
    }
    mfDot(base, bw, fmt, cx, cy, 6, tEdge);
    mfDot(base, bw, fmt, cx, cy, 5, tSel);
    for (int y = -4; y <= 4; y++)
        for (int x = -4; x <= 4; x++) {
            int cov;
            if (circle) {   /* anneau de rayon 2,75 et d'epaisseur 1,3 */
                int d = isqrt16(x * x + y * y) - 44; if (d < 0) d = -d;
                cov = 21 - d;
            } else {        /* deux diagonales de 6 px, epaisseur 1,3 */
                if (x < -3 || x > 3 || y < -3 || y > 3) continue;
                int d1 = x - y, d2 = x + y; if (d1 < 0) d1 = -d1; if (d2 < 0) d2 = -d2;
                int d = (d1 < d2 ? d1 : d2) * 11;   /* distance * 16 (1/sqrt2 ~ 0,7) */
                cov = 21 - d;
            }
            if (cov <= 0) continue;
            mix(base, (cy + y) * bw + cx + x, fmt, c, cov >= 16 ? 255 : cov * 16);
        }
}
/* pied : [touche] texte   [touche] texte, centre */
static void footer(UB base, int bw, int fmt, int cx, int yc, int arrowsFirst, const char *t1, const char *t2)
{
    const char *ar = "\x84" " " "\x85";
    int k1 = arrowsFirst ? tW(&FSMALL, ar) + 5 : 17, w1 = k1 + tW(&FSMALL, t1), w2 = 17 + tW(&FSMALL, t2), gap = 22;
    int x = cx - (w1 + gap + w2) / 2;
    if (arrowsFirst) tDraw(base, bw, fmt, &FSMALL, x, yc, ar, tDim); else keyDraw(base, bw, fmt, x + 6, yc, 0);
    x += k1;
    tDraw(base, bw, fmt, &FSMALL, x, yc, t1, tDim); x += tW(&FSMALL, t1) + gap;
    keyDraw(base, bw, fmt, x + 6, yc, 1); x += 17;
    tDraw(base, bw, fmt, &FSMALL, x, yc, t2, tDim);
}
/* etat du module, a droite ; « Recherche » anime (le module cherche vraiment le dernier appareil connu) */
static void statusDraw(UB base, int bw, int fmt, int xr, int yc, int L)
{
    static const char *const ST[2][2][3] = {
        { { "D" "\x80" "sactiv" "\x80", "Connect" "\x80", "Recherche" }, { "DESACTIVE", "CONNECTE", "RECHERCHE" } },
        { { "Off", "Connected", "Searching" }, { "OFF", "CONNECTED", "SEARCHING" } } };
    int k = (!cfgBt || autoOff) ? 0 : hpCached == 1 ? 1 : 2;
    const char *st = ST[L][cfgRetro][k];
    unsigned int dc = k == 0 ? 0xFF8C8684 : C_OK;
    unsigned int ph = MENU_MS();
    int dots = k == 2 ? (int)((ph / 400) % 4) : 0;
    int dw = cfgRetro ? 24 : fW(&FSMALL, "...");
    int tw = tW(&FSMALL, st) + (k == 2 ? dw : 0);
    int x = xr - tw;
    tDraw(base, bw, fmt, &FSMALL, x, yc, st, tDim);
    if (dots) { char d[4] = { 0 }; for (int i = 0; i < dots; i++) d[i] = '.'; tDraw(base, bw, fmt, &FSMALL, x + tW(&FSMALL, st), yc, d, tDim); }
    int a = 255;
    if (k == 2) { a = (int)(ph % 1200); a = a < 600 ? a : 1200 - a; a = 60 + a * 195 / 600; }   /* point qui pulse */
    if (cfgRetro) mfRect(base, bw, fmt, x - 10, yc - 3, 6, 6, 0, dc, a);
    else for (int y = -4; y <= 4; y++) for (int xx = -4; xx <= 4; xx++) {
        int cov = (3 * 16 + 8) - isqrt16(xx * xx + y * y);
        if (cov <= 0) continue;
        mix(base, (yc + y) * bw + x - 8 + xx, fmt, dc, cov >= 16 ? a : a * cov / 16);
    }
}
/* distances precalculees (racine * 16) : aucun calcul lourd a la pose */
#define DT 24
static short D16[DT][DT];
static int d16Ready = 0;
static void menuTables(void)
{
    if (d16Ready) return;
    for (int y = 0; y < DT; y++) for (int x = 0; x < DT; x++) D16[y][x] = isqrt16(x * x + y * y);
    d16Ready = 1;
}
/* fond du panneau dans le tampon : plein + liseré (1 px moderne, 2 px retro) */
static void panelFill(UB base, int bw, int fmt, const MGeo *g)
{
    int e = cfgRetro ? 2 : 1;
    for (int y = 0; y < g->h; y++) {
        unsigned int *p = (unsigned int *)base + (g->y + y) * bw + g->x;
        int edgeRow = (y >= g->h - e) || (!g->flat && y < e);
        for (int x = 0; x < g->w; x++) p[x] = (edgeRow || x < e || x >= g->w - e) ? tEdge : tPanel;
    }
}

/* ---- volet : Bluetooth, Appairer, Sortie son, Reglages ---- */
static void drawVolet(UB base, int bw, int fmt, const MGeo *g)
{
    int L = cfgEn ? 1 : 0, X0 = g->x, Y0 = g->y, R = cfgRetro;
    if (pairState == 3) {   /* Appairer refuse : message a la place de l'en-tete */
        const char *t = voletMsg == 2   /* v8.10c : Sortie sans ecouteurs (RetroMasta) */
                        ? (R ? (L ? "NO HEADPHONES CONNECTED" : "AUCUN ECOUTEUR CONNECTE")
                             : (L ? "No headphones connected" : "Aucun " "\x80" "couteur connect" "\x80"))
                        : R ? (L ? "CONNECT A KNOWN DEVICE FIRST" : "CONNECTER UN APPAREIL CONNU")
                            : (L ? "Connect a known device first" : "Connecter d'abord un appareil connu");
        tDraw(base, bw, fmt, &FSMALL, X0 + (g->w - tW(&FSMALL, t)) / 2, Y0 + 13, t, C_WARNT);
    } else {
        if (R) pDraw(base, bw, fmt, X0 + 12, Y0 + 13, "BTSWITCH 2", tTxt, 1);
        else fDraw(base, bw, fmt, &FMED, X0 + 16, Y0 + 13, "BTSwitch 2", tTxt, 255);
        statusDraw(base, bw, fmt, X0 + g->w - (R ? 12 : 16), Y0 + 13, L);
    }
    if (R) hLine(base, bw, fmt, X0 + 8, X0 + g->w - 8, Y0 + 24, tLine);
    for (int i = 0; i < 4; i++) {
        int cx = X0 + 44 + i * 64, cy = Y0 + 38, sel = (i == menuSel), on = 0, dis = 0;
        const unsigned char *ic; const char *lab, *rl, *rv = 0;
        static const char *const RL[2][4] = { { "BT", "APPAIRER", "SORTIE", "REGLAGES" }, { "BT", "PAIR", "OUTPUT", "SETTINGS" } };
        rl = RL[L][i];
        switch (i) {
            case 0: ic = ICO2_BT; lab = "Bluetooth"; on = cfgBt && !autoOff; rv = on ? "ON" : "OFF"; break;
            case 1: ic = ICO2_PAIR; lab = L ? "Pair" : "Appairer";   /* v8.10b : plus grise (RetroMasta) ; message a l'appui si rien n'est connecte */
                    if (pairState == 1 || pairState == 2) { lab = L ? "Pairing" "\x8F" : "En cours" "\x8F"; rv = "..."; } break;
            case 2: ic = outIsHp() ? ICO2_SPK : ICO2_HP; lab = MOUT[L][outIsHp()]; on = !outIsHp();
                    rv = outIsHp() ? (L ? "SPKR" : "HP") : (L ? "PHONES" : "CASQUE"); break;
            default: ic = ICO2_GEAR; lab = L ? "Settings" : "R" "\x80" "glages"; break;
        }
        if (R) {
            if (sel) mfRect(base, bw, fmt, cx - 31, Y0 + 28, 62, 40, 0, tSel, 255);
            unsigned int c = sel ? tTxtSel : dis ? tDim : tTxt;
            pDraw(base, bw, fmt, cx - pW(rl, 1) / 2, Y0 + 39, rl, c, 1);
            const char *v = rv ? rv : ">";
            pDraw(base, bw, fmt, cx - pW(v, 1) / 2, Y0 + 55, v, sel ? tTxtSel : (rv && !dis) ? tAcc : tDim, 1);
            continue;
        }
        if (sel) mfRect(base, bw, fmt, cx - 31, Y0 + 24, 62, 46, 9, tSel, 255);
        mfDot(base, bw, fmt, cx, cy, 11, on ? C_ACC : tOff);
        icoDraw(base, bw, fmt, ic, cx, cy, on ? C_WHITE : dis ? tDim : tIco);
        fDraw(base, bw, fmt, &FSMALL, cx - fW(&FSMALL, lab) / 2, Y0 + 61, lab, dis ? tDim : sel ? tTxtSel : tDim, dis ? 150 : 255);
    }
}

/* ---- Reglages et Theme ---- */
static void drawMenuAt(UB base, int bw, int fmt)
{
    MGeo G; menuGeo(menuPage, &G);
    themeApply();
    menuTables();
    panelFill(base, bw, fmt, &G);
    if (menuPage == PG_VOLET) { drawVolet(base, bw, fmt, &G); return; }
    const int PW = G.w, PH = G.h, X0 = G.x, Y0 = G.y, RH = 28, R = cfgRetro;
    int L = cfgEn ? 1 : 0, hy = Y0 + 22;
    static const char *const TT[2][2][2] = { { { "R" "\x80" "glages", "Th" "\x81" "me" }, { "REGLAGES", "THEME" } },
                                              { { "Settings", "Theme" }, { "SETTINGS", "THEME" } } };
    const char *title = TT[L][R][menuPage == PG_PREF];
    if (R) pDraw(base, bw, fmt, X0 + 14, hy, title, tTxt, 2);
    else {
        icoDraw(base, bw, fmt, menuPage == PG_PREF ? ICO2_APP : ICO2_GEAR, X0 + 24, hy, tTxt);
        fDraw(base, bw, fmt, &FTITLE, X0 + 39, hy, title, tTxt, 255);
    }
    hLine(base, bw, fmt, X0 + (R ? 8 : 16), X0 + PW - (R ? 8 : 16), Y0 + 40, tLine);
    char v[24];
    for (int i = 0; i < MROWS; i++) {
        int y = Y0 + 47 + i * RH, yc = y + 12, sel = (i == menuSel), colI = -1, chev = 0;
        if (sel) {
            if (R) mfRect(base, bw, fmt, X0 + 8, y + 2, PW - 16, 21, 0, tSel, 255);
            else { mfRect(base, bw, fmt, X0 + 8, y, PW - 16, 25, 8, tSel, 255); mfRect(base, bw, fmt, X0 + 10, y + 5, 3, 15, 1, C_ACC, 255); }
        }
        unsigned int tc = sel ? tTxtSel : tTxt;
        int rx = X0 + PW - 18, tx = X0 + 20;
        const char *lab;
        v[0] = 0;
        if (menuPage == PG_MAIN) {
            lab = P0LAB[L][i];
            switch (i) {
                case 0: strcpy(v, MSW[L][swIdx()]); break;
                case 1: strcpy(v, MLANG[L]); break;
                case 2: strcpy(v, MSONS[L][cfgSons]); break;
                case 3: strcpy(v, MBADGE[L][badgeIdx()]); break;
                default: chev = 1; break;
            }
            if (!R) {
                static const unsigned char *IC[MROWS];
                IC[0] = ICO2_SWAP; IC[1] = ICO2_LANG; IC[2] = ICO2_NOTE; IC[3] = ICO2_GAME; IC[4] = ICO2_APP;
                icoDraw(base, bw, fmt, IC[i], X0 + 24, yc, sel ? tTxtSel : tIco);
                tx = X0 + 40;
            }
        } else {
            lab = P1LAB[L][i];
            switch (i) {
                case 0: strcpy(v, MSTYLE[L][cfgRetro]); break;
                case 1: strcpy(v, MFOND[L][cfgLight]); break;
                case 2: colI = colBtI; strcpy(v, L ? COLS[colBtI].enD : COLS[colBtI].frD); break;
                case 3: colI = colHpI; strcpy(v, L ? COLS[colHpI].enD : COLS[colHpI].frD); break;
                default: snprintf(v, 16, "%d %%", cfgFond); break;
            }
        }
        if (R) { if (sel) pDraw(base, bw, fmt, X0 + 14, yc, ">", tc, 1); tx = X0 + 28; }
        if (R) pDraw(base, bw, fmt, tx, yc, lab, tc, 1); else fDraw(base, bw, fmt, sel ? &FMED : &FBODY, tx, yc, lab, tc, 255);
        const MFont *vf = &FBODY;
        if (chev) { tDraw(base, bw, fmt, vf, rx - tW(vf, "\x85"), yc, "\x85", sel ? tTxtSel : R ? tAcc : tDim); continue; }
        unsigned int vc = sel ? tTxtSel : R ? tAcc : tDim;
        int vx = rx;
        if (sel) { vx -= tW(vf, "\x85"); tDraw(base, bw, fmt, vf, vx, yc, "\x85", R ? tTxtSel : tDim); vx -= 6; }
        vx -= tW(vf, v);
        tDraw(base, bw, fmt, vf, vx, yc, v, vc);
        if (sel) { vx -= 6 + tW(vf, "\x84"); tDraw(base, bw, fmt, vf, vx, yc, "\x84", R ? tTxtSel : tDim); }
        if (colI >= 0) { if (R) mfRect(base, bw, fmt, vx - 13, yc - 3, 7, 7, 0, COLS[colI].c, 255); else mfDot(base, bw, fmt, vx - 9, yc, 4, COLS[colI].c); }
    }
    int fy = Y0 + PH - 14;
    if (menuPage == PG_PREF) footer(base, bw, fmt, X0 + PW / 2, fy, 1, L ? "Adjust" : "R" "\x80" "gler", L ? "Back" : "Retour");
    else footer(base, bw, fmt, X0 + PW / 2, fy, 0, "OK", L ? "Back" : "Retour");
}

/* ---- pose du menu dans l'image : ombre (moderne), copie, coins + liseré ---- */
static void menuComposite(UB ub, int bw, int fmt, const unsigned int *src, const MGeo *g)
{
    const int R = g->r, W = g->w, H = g->h, X0 = g->x, Y0 = g->y;
    if (g->shadow) {   /* ombre douce de 3 px, decalee de 2 px vers le bas, hors du panneau seulement */
        for (int y = -SHADOW + 2; y < H + SHADOW + 2; y++) {
            int sy = Y0 + y;
            if (sy < 0 || sy >= 272) continue;
            for (int x = -SHADOW; x < W + SHADOW; x++) {
                int sx = X0 + x;
                if (sx < 0 || sx >= 480) continue;
                if (y >= 0 && y < H) {
                    int cornerY = (y >= H - R) || (!g->flat && y < R);
                    if (!cornerY) { if (x >= 0 && x < W) { x = W - 1; continue; } }
                    else if (x >= R && x < W - R) { x = W - R - 1; continue; }
                }
                int py = y - 2;
                int dx = x < R ? R - x : (x > W - 1 - R ? x - (W - 1 - R) : 0);
                int dy = py < R ? (g->flat ? 0 : R - py) : (py > H - 1 - R ? py - (H - 1 - R) : 0);
                if (dx >= DT || dy >= DT) continue;
                int d16 = D16[dy][dx] - R * 16;
                if (d16 >= SHADOW * 16) continue;
                int f = SHADOW * 16 - (d16 > 0 ? d16 : 0);
                int a = 56 * f / (SHADOW * 16) * f / (SHADOW * 16);
                if (a > 3) mix(ub, sy * bw + sx, fmt, 0xFF000000, a);
            }
        }
    }
    for (int y = 0; y < H; y++) {
        int sy = Y0 + y;
        if (sy < 0 || sy >= 272) continue;
        int cornerY = R && ((y >= H - R) || (!g->flat && y < R));
        int xa = cornerY ? R : 0;
        const unsigned int *sp = src + y * MBW + xa;
        int n = W - 2 * xa, x = 0;
        if (fmt == 3) {
            volatile unsigned int *dp = (volatile unsigned int *)ub + sy * bw + X0 + xa;
            for (; x + 4 <= n; x += 4) { unsigned int a0 = sp[x], a1 = sp[x + 1], a2 = sp[x + 2], a3 = sp[x + 3]; dp[x] = a0; dp[x + 1] = a1; dp[x + 2] = a2; dp[x + 3] = a3; }
            for (; x < n; x++) dp[x] = sp[x];
        } else {
            volatile unsigned short *hp = (volatile unsigned short *)ub + sy * bw + X0 + xa;
            for (; x < n; x++) hp[x] = to16(sp[x], fmt);
        }
    }
    if (!R) return;
    for (int y = 0; y < H; y++) {
        int top = !g->flat && y < R, bot = y >= H - R;
        if (!top && !bot) continue;
        int sy = Y0 + y;
        if (sy < 0 || sy >= 272) continue;
        int cy = top ? R - y : y - (H - 1 - R);
        for (int x = 0; x < W; x++) {
            if (x == R) { x = W - R - 1; continue; }
            int cx = x < R ? R - x : x - (W - 1 - R);
            int d16 = D16[cy][cx];
            int covO = (R * 16 + 8) - d16, covI = ((R - 1) * 16 + 8) - d16;
            int idx = sy * bw + X0 + x;
            if (covO > 0) mix(ub, idx, fmt, g->edge, covO >= 16 ? 255 : covO * 16);
            if (covI > 0) mix(ub, idx, fmt, g->panel, covI >= 16 ? 255 : covI * 16);
        }
    }
}

/* ---- badge retro : pixel, opaque, liseré (sombre : noir ; clair : gris clair) ---- */
static void drawRetroBadge(void *top, int bw, int fmt, int which, int barPermil, unsigned int accent)
{
    static const char *const TXT[2][7] = {
        { "BLUETOOTH", "HAUT-PARLEURS", "BT ETEINT - ALLUMER LE MODULE", "BLUETOOTH ALIMENTE", "CONNECTE", "DECONNECTE", "BLUETOOTH COUPE" },
        { "BLUETOOTH", "SPEAKERS", "BT OFF - TURN THE MODULE ON", "BLUETOOTH POWERED", "CONNECTED", "DISCONNECTED", "BLUETOOTH OFF" } };
    const char **art = (which == B_BT || which == B_CONN) ? ART_HP : (which == B_HP || which == B_DISC) ? ART_SPK
                     : (which == B_OFF || which == B_AOFF) ? ART_HPOFF : ART_WARN;
    const char *txt = TXT[cfgEn ? 1 : 0][which];
    const int AW = 14, AH = 10, P = 4, GAP = 6, X0 = 8, Y0 = 8;
    int len = cfgTexte ? strlen(txt) : 0;
    int W = len ? P + AW + GAP + len * 8 + P : P + AW + P, H = P + AH + P;
    int HB = (barPermil >= 0) ? H + 3 : H;
    int barW = W * barPermil / 1000;
    unsigned int ic = (which == B_OFF || which == B_AOFF) ? tDim : (cfgCouleur ? accent : tTxt);
    if (cfgLight && cfgCouleur && which != B_OFF && which != B_AOFF)
        ic = ((ic & 0xFF) * 3 / 4) | ((((ic >> 8) & 0xFF) * 3 / 4) << 8) | ((((ic >> 16) & 0xFF) * 3 / 4) << 16) | 0xFF000000;
    unsigned int pal[5] = { tBadgeBg, ic, tBadgeTxt, cfgCouleur ? C_RED : tBadgeTxt, tEdge };
    UB base = BADGE_UNCACHED((UB)top);
    for (int y = 0; y < HB; y++) {
        int off = (Y0 + y) * bw + X0;
        int ay = y - P, ty = y - P - 1;
        for (int x = 0; x < W; x++) {
            int k = 0;
            if (y < H) {
                if (y == 0 || y == H - 1 || x == 0 || x == W - 1) k = 4;
                int ax = x - P;
                if (ax >= 0 && ax < AW && ay >= 0 && ay < AH) { char c = art[ay][ax]; if (c == '#') k = 1; else if (c == 'X') k = 3; }
                int tx = x - (P + AW + GAP);
                if (tx >= 0 && tx < len * 8 && ty >= 0 && ty < 8 &&
                    (msx[(unsigned char)txt[tx >> 3] * 8 + ty] & (0x80 >> (tx & 7)))) k = 2;
            } else if (x < barW) k = 1; else continue;
            if (fmt == 3) ((volatile unsigned int *)base)[off + x] = pal[k];
            else ((volatile unsigned short *)base)[off + x] = to16(pal[k], fmt);
        }
    }
}

/* ---- badge (moderne : pastille translucide ; retro : pixel) ---- */
static void drawBadge(void *top, int bw, int fmt, int which, int barPermil, unsigned int accent)
{
    themeApply();
    if (cfgRetro) { drawRetroBadge(top, bw, fmt, which, barPermil, accent); return; }
    const int fondA = cfgFond * 255 / 100;
    const unsigned int *ico; const unsigned char *txt; int tw;
    switch (which) {
        case B_BT:  ico = ICO_BT;  txt = cfgEn ? TXT_BT_EN : TXT_BT;  tw = cfgEn ? TXTW_BT_EN : TXTW_BT;  break;
        case B_HP:  ico = ICO_HP;  txt = cfgEn ? TXT_HP_EN : TXT_HP;  tw = cfgEn ? TXTW_HP_EN : TXTW_HP;  break;
        case B_OFF: ico = ICO_OFF; txt = cfgEn ? TXT_OFF_EN : TXT_OFF; tw = cfgEn ? TXTW_OFF_EN : TXTW_OFF; break;
        case B_CONN: ico = ICO_CONN; txt = cfgEn ? TXT_CONN_EN : TXT_CONN; tw = cfgEn ? TXTW_CONN_EN : TXTW_CONN; break;
        case B_DISC: ico = ICO_DISC; txt = cfgEn ? TXT_DISC_EN : TXT_DISC; tw = cfgEn ? TXTW_DISC_EN : TXTW_DISC; break;
        case B_AOFF: ico = ICO_AOFF; txt = cfgEn ? TXT_AOFF_EN : TXT_AOFF; tw = cfgEn ? TXTW_AOFF_EN : TXTW_AOFF; break;
        default:    ico = ICO_WARN; txt = cfgEn ? TXT_WARN_EN : TXT_WARN; tw = cfgEn ? TXTW_WARN_EN : TXTW_WARN; break;
    }
    const int X0 = 10, Y0 = 8, H = BADGE_H, R = 11, IX = 9, IY = 5, TX = 26, TY = 3;
    int gray = (which == B_OFF || which == B_AOFF);
    if (!cfgTexte) tw = 0;
    int W = cfgTexte ? TX + tw + 10 : 30;
    UB base = BADGE_UNCACHED((UB)top);
    for (int y = 0; y < H; y++) {
        int row = (Y0 + y) * bw + X0;
        for (int x = 0; x < W; x++) {
            int idx = row + x;
            int cov = 255;
            if (x < R) cov = BADGE_CAP[y][x];
            else if (x >= W - R) cov = BADGE_CAP[y][W - 1 - x];
            if (cov == 0) continue;
            mix(base, idx, fmt, tBadgeBg, (fondA * cov) >> 8);
            int ix = x - IX, iy = y - IY;
            if (ix >= 0 && ix < BADGE_IS && iy >= 0 && iy < BADGE_IS) {
                unsigned int p = ico[iy * BADGE_IS + ix];
                int a = p >> 24;
                if (a) {
                    unsigned int c = p;
                    if (!gray) {
                        c = ((((p & 0xFF) * (accent & 0xFF)) / 255))
                          | ((((p >> 8) & 0xFF) * ((accent >> 8) & 0xFF) / 255) << 8)
                          | ((((p >> 16) & 0xFF) * ((accent >> 16) & 0xFF) / 255) << 16);
                        if (cfgLight) c = !cfgCouleur ? tBadgeTxt
                                       : (((c & 0xFF) * 3 / 4) | ((((c >> 8) & 0xFF) * 3 / 4) << 8) | ((((c >> 16) & 0xFF) * 3 / 4) << 16));
                    } else if (cfgLight) c = 0xFF7A6E6C;
                    else if (!cfgCouleur && ((p & 0xFF) + ((p >> 8) & 0xFF) + ((p >> 16) & 0xFF)) >= 200) c = C_WHITE;
                    mix(base, idx, fmt, c, a);
                }
            }
            int tx = x - TX, ty = y - TY;
            if (tx >= 0 && tx < tw && ty >= 0 && ty < BADGE_TH) {
                int k = ty * tw + tx;
                int a4 = (txt[k >> 1] >> ((k & 1) * 4)) & 15;
                if (a4) mix(base, idx, fmt, tBadgeTxt, a4 * 17);
            }
            if (barPermil >= 0 && (y == 19 || y == 20) && x >= 10 && x < 10 + (W - 20) * barPermil / 1000)
                mix(base, idx, fmt, accent, 255);
        }
    }
}
