/*
 * btswitch v7.17 - plugin ARK-4 (PSP 3000, mod Bluetooth interne)
 * - Interrupteur Wi-Fi : ON = son sur le Bluetooth seul, OFF = haut-parleurs (applique des le demarrage).
 * - Double appui sur NOTE : inverse le mode, puis remet l'egaliseur d'avant.
 * - Mode haut-parleurs : sortie casque coupee (accroche de sceCodecSetHeadphoneVolume, sceWM1801_Driver),
 *   jamais touchee pendant veille/reveil.
 * - Badge (icone + texte) en haut a gauche a chaque bascule et 3 s au rallumage ; XMB seulement sauf icone_jeux=1.
 * - Alerte si l'alim BT (inter 2 mm) est sur ON quand on passe en veille ou qu'on eteint avec POWER :
 *   badge clignotant (XMB) + LED Wi-Fi au meme rythme (XMB et jeu), 3 s ou jusqu'a la coupure de l'alim.
 *   Menu ARK, veille auto et redemarrages : jamais bloques.
 * - Arret propre au redemarrage du VSH (module_reboot_phase/before) ; thread en pause pendant veille/arret.
 * Historique : v7.6 couleurs, v7.6.1 reboot VSH, v7.8 arret, v7.9.4 POWER seulement, v7.9.5 rien en jeu,
 *   v7.10.1 coupure casque, v7.11.2 LED, v7.12 nettoyage,
 *   v7.13 badges style XMB, v7.13.1 fond a 90 % (pastille translucide, texte lisse en minuscules, comportement identique),
 *   v7.14 cle langue=fr/en (textes des badges ; ini neuf en anglais, langue=en),
 *   v7.15 personnalisation : theme=moderne/classique, couleur_bt/hp/alerte=<nom>, fond=50..100,
 *   v7.16 menu de reglages dans l'XMB (R + START), cle texte=1/0 (badge sans texte) ;
 *   v7.16b accroche des touches sur _sceCtrlReadBuf (la 1re version etait refusee) ;
 *   v7.16c masque des touches utilisateur (sceCtrlSetButtonMasks) ;
 *   v7.16f accroche de sceCtrlReadBufferPositive elle-meme (enchainee avec un eventuel autre plugin),
 *   la touche note ne coupe plus le son en ouvrant le menu ; menu ouvert par R + START ;
 *   v7.17 titre du menu : icone + BTSWITCH (BT en couleur) + REGLAGES discret ;
 *   O ou R + START = enregistrer et fermer.
 *   v8.0 (mod V1.2, carte TA-093, module Remod alimente par le plugin) :
 *   - module allume par le plugin (sceSysconCtrlUsbPower -> transistors -> + batterie) si bt=1 ;
 *     coupe a la demande de veille/arret et aux redemarrages, rallume au reveil ;
 *   - accroche de sceSysconCtrlHRPower : le systeme ne peut plus allumer le contact 8 (= bouton PAIR
 *     du module via Q2) tant que le module est allume ;
 *   - detection casque = ecouteurs connectes (LINK -> J3) : badge BT a la connexion, HP a la deconnexion ;
 *   - alerte d'extinction retiree (le module s'eteint avec la console) ; pas d'aiguillage force au demarrage ;
 *   v8.2 : raccourci R + SELECT retire (doublon du menu).
 *   - ini d'avant la v8 : inter Wi-Fi desactive (la PSP bascule seule grace a la detection casque).
 *   v8.1 : menu R + START : lignes "Bluetooth" (oui/non) et "Appairer" (X) en haut ; lignes
 *     alerte, couleur alerte et LED retirees ; Appairer reessaie seul si la PSP refuse (apres veille).
 * Reglages : ms0:/SEPLUGINS/btswitch.ini   Journal : ms0:/SEPLUGINS/btswitch.log
 */
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <pspctrl.h>
#include <pspiofilemgr.h>
#include <pspinit.h>
#include <pspsdk.h>
#include <psputils.h>
#include <pspintrman_kernel.h>
#include <pspsysevent.h>
#include <string.h>
#include <stdio.h>

PSP_MODULE_INFO("btswitch", PSP_MODULE_KERNEL, 8, 10);

#define LOGFILE "ms0:/SEPLUGINS/btswitch.log"
#define INIFILE "ms0:/SEPLUGINS/btswitch.ini"
#define DOUBLE_WINDOW_US 450000
#define ICON_US          1000000

#define NID_PEEK_POS  0x3A622550
#define NID_ROUT_SET  0x36FD8AA9
#define NID_ROUT_GET  0x39240E7D
#define NID_WLAN_SW   0xD7763699
#define NID_IMP_GET   0x531C9778
#define NID_IMP_SET   0x810FB7FB
#define NID_SETFB     0x289D82FE   /* sceDisplaySetFrameBuf (bibliothèque utilisateur sceDisplay) */
#define IMP_EQ        0x4
#define IMP_MUTE      0x8          /* v7.16 : la touche note coupe aussi le son ; on le remet apres note + R */
#define NID_HP_EXIST  0x7E69EDA4   /* sceHprmIsHeadphoneExist : vaut 1 quand l'inter 2 mm est sur ON */
#define NID_REQ_SUSP  0xAC32C9CC   /* scePowerRequestSuspend */
#define NID_REQ_STBY  0x2B7C7CF4   /* scePowerRequestStandby (arret complet) */
#define NID_PWR_SW    0xEC0DE439   /* sceSysconGetPowerSwitch : 1 = bouton POWER tenu */
#define NID_CODEC_HPVOL 0x49C13ACF  /* sceCodecSetHeadphoneVolume (sceWM8750_Driver), uOFW 6.60 */
#define HPVOL_MUTE  (-200)           /* ramene le registre de volume casque a 0 = muet */
#define NID_LED_SET   0xEA24BE03   /* sceLedSetMode(led, mode, config) : led 1 = Wi-Fi, mode 0 = eteinte, 1 = allumee */
#define LED_WLAN      1
#define MODE_BTOFF    2            /* badge seulement : mode Bluetooth demande mais alim BT coupee */
#define MODE_CONN     3            /* v8.7 : badge seulement : ecouteurs connectes (automatique) */
#define MODE_DISC     4            /* v8.7 : badge seulement : ecouteurs deconnectes (automatique) */
#define MODE_AOFF     5            /* v8.10 : badge seulement : arret auto du module */
#define ALERT_US      3000000    /* jauge de 3 s */
#define BLINK_US      250000     /* clignotement : 2 fois par seconde */

/* Modes constatés sur une PSP 3000 : 0 = casque/Bluetooth seul, 1 = haut-parleurs ajoutés */
#define MODE_BT 0
#define MODE_HP 1

unsigned int sctrlHENFindFunction(const char *mod, const char *lib, unsigned int nid);
void sctrlHENPatchSyscall(void *addr, void *newaddr);
void sctrlFlushCache(void);

static int (*peekPos)(SceCtrlData *, int);
static int (*routSet)(int);
static int (*routGet)(void);
static int (*wlanSw)(void);
static int (*impGet)(int);
static int (*impSet)(int, int);
static int (*setFbOrig)(void *, int, int, int);

static int cfgWlan = 1, cfgDouble = 1, cfgIcone = 1, cfgIconeJeux = 0, cfgAlerte = 1, cfgCouleur = 1, cfgLed = 1;
static int cfgBt = 1;    /* v8.0 : 1 = module Bluetooth allume par le plugin */
/* v8.3 : arret auto = module coupe apres 1 min sans ecouteurs connectes (rallumage par le menu) */
static volatile int autoOff = 0;
static volatile unsigned int noConnSince = 0;
#define AUTO_OFF_US 60000000
static int cfgEn = 0;   /* v7.14 : 0 = textes en francais, 1 = en anglais (cle langue=fr/en) */
/* v7.15 : personnalisation ; v7.16 : couleurs gardees par numero (menu) */
static int cfgLight = 0;                   /* v8.9 : theme clair (volet, menu, badge) */
static int cfgRetro = 0;                   /* v8.10 : style Retro (police pixel de la PSP), ancien theme classique */
static int cfgTexte = 1;                   /* v7.16 : 0 = badge sans texte (icone seule) */
static int colBtI = 0, colHpI = 1, colWarnI = 2;
static int cfgSons = 0;                     /* v8.8 : 0 = tous les sons, 1 = connexion seulement, 2 = aucun */
static int cfgFond = 90;                   /* opacite de la pastille, 50..100 % */

#define NCOLS 8
static const struct { const char *fr, *en, *frD, *enD; unsigned int c; } COLS[NCOLS] = {
    { "bleu", "blue", "Bleu", "Blue", 0xFFFFBE78 }, { "vert", "green", "Vert", "Green", 0xFF6EDC6E },
    { "orange", "orange", "Orange", "Orange", 0xFF00AAFF }, { "rouge", "red", "Rouge", "Red", 0xFF4646EB },
    { "violet", "purple", "Violet", "Purple", 0xFFFF82B4 }, { "cyan", "cyan", "Cyan", "Cyan", 0xFFE6DC50 },
    { "rose", "pink", "Rose", "Pink", 0xFFBE78FF }, { "blanc", "white", "Blanc", "White", 0xFFFFFFFF } };
#define colBt   (COLS[colBtI].c)
#define colHp   (COLS[colHpI].c)
#define colWarn (COLS[colWarnI].c)

/* lit un nom de couleur (fr ou en) ; garde la valeur actuelle si inconnu */
static void parseColour(const char *v, int *dst)
{
    char w[12]; int n = 0;
    while (n < 11 && v[n] && v[n] != '\r' && v[n] != ' ' && v[n] != ';') { char c = v[n]; w[n++] = (c >= 'A' && c <= 'Z') ? c + 32 : c; }
    w[n] = 0;
    for (int i = 0; i < NCOLS; i++)
        if (!strcmp(w, COLS[i].fr) || !strcmp(w, COLS[i].en)) { *dst = i; return; }
}
static int (*hpExist)(void);
static int (*reqSuspend)(void);
static int (*reqStandby)(void);
static int (*pwrSw)(void);
static int (*ledSet)(int, int, void *);
static int ledOn = 0;   /* etat impose par le plugin pendant l'alerte */
static int isVsh = 0;

static void logTrimIfBig(void)
{
    /* garde le journal petit : au demarrage de l'XMB, on le vide s'il depasse 16 Ko */
    SceUID fd = sceIoOpen(LOGFILE, PSP_O_RDONLY, 0);
    if (fd < 0) return;
    SceOff sz = sceIoLseek(fd, 0, PSP_SEEK_END);
    sceIoClose(fd);
    if (sz > 8 * 1024) { fd = sceIoOpen(LOGFILE, PSP_O_WRONLY | PSP_O_TRUNC, 0777); if (fd >= 0) sceIoClose(fd); }
}

static void logline(const char *s)
{
    SceUID fd = sceIoOpen(LOGFILE, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd >= 0) { sceIoWrite(fd, s, strlen(s)); sceIoClose(fd); }
}

/* v7.16 : ecrit l'ini complet avec les reglages actuels (commentaires dans la langue choisie) */
static void writeConfig(void)
{
    static const char *const defEn =
        "; btswitch v8.10 settings (1 = on, 0 = off) - also editable with the menu: R + START in the XMB\r\n"
        "; bt         : 1 = Bluetooth module powered on, 0 = off\r\n"
        "bt=%d\r\n"
        "; langue     : en = English, fr = francais\r\n"
        "langue=%s\r\n"
        "; wlan       : the Wi-Fi switch picks the output (ON = Bluetooth, OFF = speakers)\r\n"
        "wlan=%d\r\n"
        "; double     : double press on the note button toggles the output\r\n"
        "double=%d\r\n"
        "; icone      : badge in the corner on every switch (XMB)\r\n"
        "icone=%d\r\n"
        "; icone_jeux : badge in games too\r\n"
        "icone_jeux=%d\r\n"
        "; alerte     : warning for 3 s at power-off (POWER) if the Bluetooth module is still powered\r\n"
        "alerte=%d\r\n"
        "; couleur    : 1 = coloured icon, 0 = white\r\n"
        "couleur=%d\r\n"
        "; led        : 1 = the Wi-Fi LED blinks during the warning, 0 = no\r\n"
        "led=%d\r\n"
        "; style      : moderne = modern, retro = PSP pixel font\r\n"
        "style=%s\r\n"
        "; theme      : sombre = dark, clair = light (whole plugin)\r\n"
        "theme=%s\r\n"
        "; texte      : 1 = icon + text, 0 = icon only\r\n"
        "texte=%d\r\n"
        "; couleur_bt / couleur_hp / couleur_alerte : blue, green, orange, red, purple, cyan, pink, white\r\n"
        "couleur_bt=%s\r\n"
        "couleur_hp=%s\r\n"
        "couleur_alerte=%s\r\n"
        "; fond       : badge background opacity, 50 to 100 (moderne style)\r\n"
        "fond=%d\r\n"
        "; sons       : 0 = all sounds, 1 = connection sounds only, 2 = none\r\n"
        "sons=%d\r\n";
    static const char *const defFr =
        "; reglages btswitch v8.10 (1 = oui, 0 = non) - aussi modifiables avec le menu : R + START dans l'XMB\r\n"
        "; bt         : 1 = module Bluetooth allume, 0 = coupe\r\n"
        "bt=%d\r\n"
        "; langue     : fr = francais, en = English\r\n"
        "langue=%s\r\n"
        "; wlan       : l'inter Wi-Fi choisit la sortie (ON = Bluetooth, OFF = haut-parleurs)\r\n"
        "wlan=%d\r\n"
        "; double     : double appui sur la touche note pour basculer\r\n"
        "double=%d\r\n"
        "; icone      : badge dans le coin a chaque bascule (XMB)\r\n"
        "icone=%d\r\n"
        "; icone_jeux : badge aussi en jeu\r\n"
        "icone_jeux=%d\r\n"
        "; alerte     : alerte de 3 s a l'extinction (POWER) si le module Bluetooth est encore alimente\r\n"
        "alerte=%d\r\n"
        "; couleur    : 1 = icone en couleur, 0 = blanche\r\n"
        "couleur=%d\r\n"
        "; led        : 1 = la LED Wi-Fi clignote pendant l'alerte, 0 = non\r\n"
        "led=%d\r\n"
        "; style      : moderne, retro = police pixel de la PSP\r\n"
        "style=%s\r\n"
        "; theme      : sombre, clair (tout le plugin)\r\n"
        "theme=%s\r\n"
        "; texte      : 1 = icone + texte, 0 = icone seule\r\n"
        "texte=%d\r\n"
        "; couleur_bt / couleur_hp / couleur_alerte : bleu, vert, orange, rouge, violet, cyan, rose, blanc\r\n"
        "couleur_bt=%s\r\n"
        "couleur_hp=%s\r\n"
        "couleur_alerte=%s\r\n"
        "; fond       : opacite du fond du badge, 50 a 100 (style moderne)\r\n"
        "fond=%d\r\n"
        "; sons       : 0 = tous les sons, 1 = connexion seulement, 2 = aucun\r\n"
        "sons=%d\r\n";
    static char out[2200];   /* statique : pile du thread limitee a 8 Ko */
    snprintf(out, sizeof(out), cfgEn ? defEn : defFr, cfgBt, cfgEn ? "en" : "fr", cfgWlan, cfgDouble, cfgIcone, cfgIconeJeux,
             cfgAlerte, cfgCouleur, cfgLed, cfgRetro ? "retro" : "moderne", cfgLight ? "clair" : "sombre", cfgTexte,
             cfgEn ? COLS[colBtI].en : COLS[colBtI].fr, cfgEn ? COLS[colHpI].en : COLS[colHpI].fr,
             cfgEn ? COLS[colWarnI].en : COLS[colWarnI].fr, cfgFond, cfgSons);
    SceUID fd = sceIoOpen(INIFILE, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0) { sceIoWrite(fd, out, strlen(out)); sceIoClose(fd); }
}

static void loadConfig(void)
{
    static char buf[2200];   /* v7.16 : 2,2 Ko (ini complet ~1,7 Ko) ; v7.11.2 : 640 octets coupait la fin (led=) */
    SceUID fd = sceIoOpen(INIFILE, PSP_O_RDONLY, 0);
    if (fd >= 0) {
        int n = sceIoRead(fd, buf, sizeof(buf) - 1);
        sceIoClose(fd);
        buf[n > 0 ? n : 0] = 0;
        int isV7 = (n > 0 && strstr(buf, "couleur") != NULL);
        int isV8 = (n > 0 && strstr(buf, "\nbt=") != NULL);
        if (n > 0) {
            buf[n] = 0;
            char *p = buf;
            while (*p) {
                char *line = p;
                while (*p && *p != '\n') p++;
                if (*p) *p++ = 0;
                if (line[0] == ';') continue;
                char *eq = strchr(line, '=');
                if (!eq) continue;
                int v = (eq[1] == '1');
                if (!strncmp(line, "bt=", 3)) { cfgBt = v; continue; }
                if (!strncmp(line, "langue", 6)) { cfgEn = (eq[1] == 'e' || eq[1] == 'E'); continue; }
                if (!strncmp(line, "style", 5)) { cfgRetro = (eq[1] | 32) == 'r'; continue; }   /* v8.10 */
                if (!strncmp(line, "theme", 5)) {   /* sombre, clair ; ancien « classique » = Retro sombre */
                    int c = (eq[1] | 32) == 'c', cl = c && (eq[2] | 32) == 'l' && (eq[3] | 32) == 'a' && (eq[4] | 32) == 'i';
                    cfgLight = cl; if (c && !cl) cfgRetro = 1;
                    continue;
                }
                if (!strncmp(line, "texte", 5)) { cfgTexte = v; continue; }
                if (!strncmp(line, "couleur_bt", 10)) { parseColour(eq + 1, &colBtI); continue; }
                if (!strncmp(line, "couleur_hp", 10)) { parseColour(eq + 1, &colHpI); continue; }
                if (!strncmp(line, "couleur_alerte", 14)) { parseColour(eq + 1, &colWarnI); continue; }
                if (!strncmp(line, "sons", 4)) { if (eq[1] >= '0' && eq[1] <= '2') cfgSons = eq[1] - '0'; continue; }
                if (!strncmp(line, "fond", 4)) {
                    int f = 0; const char *q = eq + 1;
                    while (*q >= '0' && *q <= '9') f = f * 10 + (*q++ - '0');
                    if (q != eq + 1) cfgFond = f < 50 ? 50 : (f > 100 ? 100 : f);
                    continue;
                }
                if (!strncmp(line, "icone_jeux", 10)) cfgIconeJeux = v;
                else if (!strncmp(line, "icone", 5)) cfgIcone = v;
                else if (!strncmp(line, "wlan", 4)) cfgWlan = v;
                else if (!strncmp(line, "double", 6)) cfgDouble = v;
                else if (!strncmp(line, "alerte", 6)) cfgAlerte = v;
                else if (!strncmp(line, "couleur", 7)) cfgCouleur = v;
                else if (!strncmp(line, "led", 3)) cfgLed = v;
            }
            if (isV7 && isV8) return;
            if (isV7) {   /* v8.0 : ini v7 -> inter Wi-Fi et alerte desactives, cle bt ajoutee */
                cfgWlan = 0; cfgAlerte = 0; cfgBt = 1;
                writeConfig();
                return;
            }
        }
    }
    /* absent ou ancien format : ini complet par defaut (en gardant les choix v6) ; un ini neuf est en anglais */
    cfgEn = 1;
    cfgWlan = 0; cfgAlerte = 0;   /* v8.0 */
    writeConfig();
}

/* ---------------- icône ---------------- */
#include "badges.h"

/* v7.15 theme classique = badges de la v7.12 (icone 14x10 en pixels, police 8x8 de pspdebug, fond opaque) */
extern unsigned char msx[];
static const char *ART_HP[10] = {
    "....######....", "..##......##..", ".#..........#.", "#............#", "#............#",
    "#............#", "###........###", "###........###", "###........###", ".##........##." };
static const char *ART_HPOFF[10] = {
    "..XX######....", "..#XX.....##..", ".#..XX......#.", "#....XX......#", "#.....XX.....#",
    "#......XX....#", "###.....XX.###", "###......XX###", "###.......XX##", ".##........XX." };
static const char *ART_SPK[10] = {
    "......#.......", "....###...#...", "..#####....#..", "#######..#..#.", "#######...#.#.",
    "#######...#.#.", "#######..#..#.", "..#####....#..", "....###...#...", "......#......." };
static const char *ART_WARN[10] = {
    "......##......", ".....####.....", ".....#..#.....", "....##..##....", "....#.##.#....",
    "...##.##.##...", "...#..##..#...", "..##......##..", "..#...##...#..", "##############" };

static volatile int stopReq = 0;      /* demande d'arret propre (module_stop) */
static volatile int alertActive = 0, alertKind = 0;   /* 0 = veille, 1 = arret complet */
static volatile int pwrHeld = 0; static volatile unsigned int pwrSince = 0;   /* bouton POWER, lu par le thread */
static volatile int sysPaused = 0; static volatile unsigned int pausedAt = 0;  /* veille/arret en cours : le thread ne touche plus a rien */
static volatile int hpCached = -1;   /* lu par le thread : le gestionnaire de veille tourne interruptions coupees, il ne doit rien appeler */
static volatile unsigned int alertStart = 0, allowUntil = 0;
static volatile int iconMode = -1;
static volatile unsigned int iconUntil = 0, iconStart = 0;


/* couleurs au format PSP 32 bits (0xAABBGGRR) */
#define C_WHITE  0xFFFFFFFF
#define C_BLACK  0xFF000000
#define C_BLUE   0xFFFFAA50   /* R80  G170 B255 */
#define C_GREEN  0xFF6EDC6E   /* R110 G220 B110 */
#define C_ORANGE 0xFF00AAFF   /* R255 G170 B0   */
#define C_GREY   0xFF969696   /* R150 G150 B150 */
#define C_RED    0xFF3C3CEB   /* R235 G60  B60  */

static unsigned short to16(unsigned int c, int fmt)
{
    unsigned int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
    if (fmt == 0) return (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
    if (fmt == 1) return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | 0x8000;
    return (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | 0xF000;
}

/* v7.13 : badge style XMB = pastille noire translucide aux coins ronds, icone en couleur, texte lisse
   (textes et icones pre-dessines dans badges.h), melange avec l'image du dessous. */
static void rd(unsigned int base, int idx, int fmt, int *r, int *g, int *b)
{
    if (fmt == 3) { unsigned int v = ((unsigned int *)base)[idx]; *r = v & 0xFF; *g = (v >> 8) & 0xFF; *b = (v >> 16) & 0xFF; return; }
    unsigned int v = ((unsigned short *)base)[idx];
    if (fmt == 0) { *r = (v & 31) << 3; *g = ((v >> 5) & 63) << 2; *b = ((v >> 11) & 31) << 3; }
    else if (fmt == 1) { *r = (v & 31) << 3; *g = ((v >> 5) & 31) << 3; *b = ((v >> 10) & 31) << 3; }
    else { *r = (v & 15) << 4; *g = ((v >> 4) & 15) << 4; *b = ((v >> 8) & 15) << 4; }
}
static void wr(unsigned int base, int idx, int fmt, int r, int g, int b)
{
    unsigned int c = 0xFF000000 | (b << 16) | (g << 8) | r;
    if (fmt == 3) ((unsigned int *)base)[idx] = c; else ((unsigned short *)base)[idx] = to16(c, fmt);
}
/* melange la couleur c (0xAABBGGRR, alpha ignore) avec le pixel, opacite a = 0..255 */
static void mix(unsigned int base, int idx, int fmt, unsigned int c, int a)
{
    if (a <= 0) return;
    int r, g, b; rd(base, idx, fmt, &r, &g, &b);
    int cr = c & 0xFF, cg = (c >> 8) & 0xFF, cb = (c >> 16) & 0xFF;
    if (a >= 255) { wr(base, idx, fmt, cr, cg, cb); return; }
    wr(base, idx, fmt, r + (((cr - r) * a) >> 8), g + (((cg - g) * a) >> 8), b + (((cb - b) * a) >> 8));
}
#define B_BT 0
#define B_HP 1
#define B_OFF 2
#define B_WARN 3
#define B_CONN 4
#define B_DISC 5
#define B_AOFF 6   /* v8.10 : arret auto */


/* ---------------- v8.1 : menu "A centre" (XMB, R + START) ----------------
 * Page 0 : Bluetooth (interrupteur), Appairer, Apparence >, Bouton Wi-Fi, Double appui, Badge en jeu.
 * Page 1 (Apparence) : langue, theme, texte, couleurs, opacite. Polices/icones : menu2.h (gen-menu2.py). */
#include "menu2.h"
#include "sons.h"

/* ---------------- v8.4 : sons du menu et de connexion (jeu A, crees de zero ; XMB seulement) ----------------
 * Synthese a l'execution (table de sinus), sortie par un canal sceAudio dans un thread a part. */
#define NID_AUD_RESERVE 0x5EC81C55
#define NID_AUD_OUTBLK  0x136CAF51
#define NID_AUD_RELEASE 0x6FC46853
#define SND_VOL 0x6000   /* v8.7.1 : canal a 75 %, marge contre la saturation */
#define NID_AUD_SETLEN  0xCB2E439E   /* v8.7.3 : sceAudioSetChannelDataLen */
#define SND_MAX 24576    /* v8.7.3 : son le plus long (deconnexion 0,54 s) */
static int (*audReserve)(int, int, int);
static int (*audOutBlk)(int, int, void *);
static int (*audRelease)(int);
static int (*audSetLen)(int, int);
static int (*audRest)(int);
#define NID_AUD_REST 0xE9D97901   /* v8.7.3 : sceAudioGetChannelRestLen (NID lu dans libpspaudio.a) */
static volatile int sndReq = 0;
static int sndCh = -1;
static SceUID sndThid = -1;
/* v8.7.3 : le son entier est calcule d'abord, puis envoye en UNE fois (mono) : la sortie ne depend plus
 * du temps processeur laisse par le dessin du menu (sons haches pendant que le menu est affiche). */
static short sndBuf[SND_MAX] __attribute__((aligned(64)));
static void sndPlay(const Tone *t)
{
    static int ch = -1;
    if (ch < 0) ch = audReserve(-1, 64, 0x10);   /* 0x10 = mono */
    if (ch < 0) return;
    sndCh = ch;
    /* le pilote lit le tampon pendant la lecture : attendre la fin du son precedent avant de reecrire */
    for (int w = 0; w < 400 && audRest(ch) > 0 && !stopReq; w++) sceKernelDelayThread(2000);
    unsigned int pos = 0;
    for (; t->n && pos < SND_MAX; t++) {
        unsigned int ph = 0, env = 65536;
        unsigned int fade = 132;
        for (unsigned int i = 0; i < t->n && pos < SND_MAX; i++) {
            unsigned int p2 = ph << 1;
            int a0 = SINT[ph >> 24], a1 = SINT[((ph >> 24) + 1) & 255];
            int b0 = SINT[p2 >> 24], b1 = SINT[((p2 >> 24) + 1) & 255];
            int fa = (ph >> 16) & 255, fb = (p2 >> 16) & 255;
            int v = a0 + (((a1 - a0) * fa) >> 8) + ((t->h2 * (b0 + (((b1 - b0) * fb) >> 8))) >> 8);
            ph += t->inc;
            v = (v * t->amp) >> 15;
            v = (int)(((long long)v * env) >> 16);
            if (i < t->att) v = v * (int)i / (int)t->att;
            if (t->n - i < fade) v = v * (int)(t->n - i) / (int)fade;
            env = (env * t->k) >> 16;
            if (v > 32767) v = 32767; else if (v < -32768) v = -32768;
            sndBuf[pos++] = (short)v;
        }
    }
    while (pos & 63) sndBuf[pos++] = 0;          /* longueur multiple de 64 */
    if (!pos || stopReq) return;
    sceKernelDcacheWritebackRange(sndBuf, pos * 2);
    if (audSetLen(ch, (int)pos) < 0) return;
    audOutBlk(ch, SND_VOL, sndBuf);              /* rend la main quand le son est lance */
}
static int sndThread(SceSize a, void *p)
{
    while (!stopReq) {
        int r = sndReq;
        if (r > 0 && r <= S_LAST) { sndReq = 0; sndPlay(SNDS[r]); }
        else sceKernelDelayThread(10000);
    }
    if (sndCh >= 0) for (int k = 0; k < 50 && audRelease(sndCh) < 0; k++) sceKernelDelayThread(10000);
    return 0;
}
static volatile int menuOpen = 0, menuSel = 0, menuBlock = 0, menuPage = 0;
static unsigned int menuEdges = 0, menuCalls0 = 0, mc1, mc2, mc3, mc4, mc5, mc6, mc7;
static volatile int pairState = 0; static volatile unsigned int pairShowUntil = 0;
static int desired = -1;   /* v8.9 : declare ici, lu par le menu (sortie son) */
static volatile unsigned int drawMax = 0;   /* v8.7.6 : temps de pose du menu le plus long (us) */
typedef unsigned int UB;
static volatile int voletMsg = 0;     /* v8.10c : message du volet : 1 = Appairer, 2 = Sortie sans ecouteurs */
static volatile int voletAnim = 1000;   /* v8.10 : 0 = volet cache en haut, 1000 = descendu */
#define MENU_MS() (sceKernelGetSystemTimeLow() / 1000)
#define BADGE_UNCACHED(a) ((a) | 0x40000000u)   /* acces non cache */
#include "menudraw.h"   /* v8.9 : volet, menu, badge ; meme code que l'apercu */

/* v8.7.7 : le menu est dessine HORS du fil d'affichage (fil principal) dans un tampon double ;
 * v8.9 : chaque tampon garde la geometrie (volet, menu, Preferences) avec laquelle il a ete dessine. */
static SceUID mbufId = -1;
static unsigned int *mbuf[2];
static MGeo mgeo[2];
static volatile int mbufReady = -1;
static int mbufOk = 0;   /* pour le log */
static volatile int dmaOk = 1;   /* garde pour le log (DMA introuvable en v8.7.8) */
static void menuBufAlloc(void)
{
    if (mbufId >= 0) return;
    SceUID id = sceKernelAllocPartitionMemory(2, "btswitch_menu", PSP_SMEM_High, MBW * MBH * 4 * 2 + 64, NULL);
    mbufOk = id >= 0 ? 1 : 0;
    if (id < 0) return;
    unsigned int p = ((unsigned int)sceKernelGetBlockHeadAddr(id) + 63) & ~63u;
    mbuf[0] = (unsigned int *)p; mbuf[1] = (unsigned int *)(p + MBW * MBH * 4);
    mbufReady = -1; mbufId = id;
}
static void menuBufFree(void)
{
    mbufReady = -1;
    sceKernelDelayThread(50000);   /* v8.7.12 : laisse finir une copie en cours dans le fil de l'XMB */
    if (mbufId >= 0) { sceKernelFreePartitionMemory(mbufId); mbufId = -1; }
}
static void menuRender(void)   /* fil principal */
{
    if (mbufId < 0) return;
    int w = mbufReady == 0 ? 1 : 0;
    MGeo g; menuGeo(menuPage, &g);
    drawMenuAt((unsigned int)mbuf[w] - (unsigned int)((g.y * MBW + g.x) * 4), MBW, 3);
    sceKernelDcacheWritebackRange(mbuf[w], MBW * MBH * 4);
    g.panel = tPanel; g.edge = tEdge;   /* couleurs du theme avec lequel ce tampon a ete dessine */
    mgeo[w] = g;
    mbufReady = w;
}
/* apercu du badge pendant le reglage (theme, badge, couleurs, opacite) : pose avec le menu */
static void badgePreview(void *top, int bw, int fmt)
{
    if (menuPage != PG_PREF || alertActive) return;   /* v8.10 : toute la page Theme */
    if ((int)(iconUntil - sceKernelGetSystemTimeLow()) > 0) return;   /* un vrai badge est affiche */
    int w = menuSel == 3 ? B_HP : B_BT;
    drawBadge(top, bw, fmt, w, -1, !cfgCouleur ? C_WHITE : w == B_HP ? colHp : colBt);
}
static void drawMenuNow(void *top, int bw, int fmt)
{
    int r = mbufReady;
    if (r < 0) return;
    unsigned int t0 = sceKernelGetSystemTimeLow();
    menuComposite(((unsigned int)top) | 0x40000000u, bw, fmt, mbuf[r], &mgeo[r]);
    badgePreview(top, bw, fmt);
    unsigned int dt = sceKernelGetSystemTimeLow() - t0;
    if (dt > drawMax) drawMax = dt;
}

/* v8.7.12 : le menu est pose dans l'image juste apres que l'XMB a fini de la dessiner (crochets
 * sceGeDrawSync / sceGeListSync, fil normal de l'XMB, interruptible). Le crochet d'affichage
 * (contexte NON interruptible : 0x80020064 mesure) ne fait que verifier que le menu est present. */
static volatile unsigned int fbFront = 0, fbBack = 0;
static unsigned int sc0, pd0, pc0, fs0, ff0, fw0;
static volatile unsigned int fbWait = 0, menuOpenAt = 0;
static volatile int fbBw = 512;
static volatile int fbFmt = 3, menuKill = 0;
static volatile int menuClosing = 0; static unsigned int closeStart = 0, voletAt = 0;
#define VOLET_DOWN_US 250000
#define VOLET_UP_US   200000   /* v8.10 : image non 32 bits (lancement d'un jeu) = menu ferme d'urgence */
static volatile unsigned int prepCalls = 0, prepDone = 0, fbSkip = 0, fbFallback = 0, syncCalls = 0;
static int menuPresent(unsigned int top, int bw, const MGeo *g)
{
    /* points du fond du panneau ou rien n'est jamais ecrit : marges gauche/droite et haut/bas.
     * v8.10 : le volet glisse depuis le haut : les lignes hors de l'ecran ne sont pas lues. */
    volatile unsigned int *p = (volatile unsigned int *)(top | 0x40000000u);
    unsigned int c = g->panel & 0xFFFFFF;
    const int m = 4;
    for (int k = 0; k < 4; k++) {
        int y = g->r + 3 + k * (g->h - 2 * g->r - 6) / 3;   /* v8.10 : reste dans le panneau (Retro : r = 0) */
        int sy = g->y + y;
        if (sy < 0 || sy >= 272) continue;
        int row = sy * bw + g->x;
        if ((p[row + m] ^ c) & 0xFFFFFF) return 0;
        if ((p[row + g->w - 1 - m] ^ c) & 0xFFFFFF) return 0;
    }
    int sy = g->y + g->h - 3;
    if (sy >= 0 && sy < 272 && ((p[sy * bw + g->x + g->w / 2] ^ c) & 0xFFFFFF)) return 0;
    return 1;
}
static void drawMenu(void *top, int bw, int fmt)
{
    unsigned int t = (unsigned int)top & 0x1FFFFFFF;
    if (t != fbFront) { fbBack = fbFront; fbFront = t; }
    fbBw = bw; fbFmt = fmt;
    /* v8.10 : le menu est dessine en 32 bits ; dans une image 16 bits (animation de lancement d'un jeu)
     * il deborderait du tampon d'image (cause deduite du gel signale par RetroMasta). Rien n'est pose, menu ferme. */
    if (fmt != 3) { menuKill = 1; return; }
    int r = mbufReady;
    if (fmt == 3 && r >= 0 && menuPresent(t, bw, &mgeo[r])) { fbSkip++; return; }
    /* v8.7.13 : image pas encore preparee : rien ici (le menu apparait une image plus tard) ;
     * copie de repli seulement si rien n'a ete prepare 300 ms apres l'ouverture. */
    if (prepDone != pd0 || (int)(sceKernelGetSystemTimeLow() - menuOpenAt) < 300000) { fbWait++; return; }
    fbFallback++;
    drawMenuNow(top, bw, fmt);
}
/* appele dans le fil de l'XMB, une fois son dessin termine (GE au repos) */
static void menuPrepare(void)
{
    prepCalls++;
    unsigned int b = fbBack;
    int r = mbufReady;
    if (!menuOpen || menuKill || fbFmt != 3 || r < 0 || !b || b == fbFront) return;
    if (menuPresent(b, fbBw, &mgeo[r])) return;
    drawMenuNow((void *)b, fbBw, 3);
    prepDone++;
}


/* remplace l'appel système sceDisplaySetFrameBuf : on dessine dans l'image qui va être affichée */
static int setFbHook(void *top, int bw, int fmt, int sync)
{
    if (iconMode >= 0 || alertActive || menuOpen) {
        unsigned int k1 = pspSdkSetK1(0);
        unsigned int now = sceKernelGetSystemTimeLow();
        unsigned int a = (unsigned int)top & 0x1FFFFFFF;
        int okFb = top && ((a >= 0x04000000 && a < 0x04200000) || (a >= 0x08800000 && a < 0x0A000000))
                   && bw >= 480 && bw <= 1024 && fmt >= 0 && fmt <= 3;
        if (alertActive) {
            int left = (int)(alertStart + ALERT_US - now);
            if (left < 0) left = 0;
            int visible = (((now - alertStart) / BLINK_US) % 2) == 0;
            if (okFb && visible && isVsh) drawBadge(top, bw, fmt, B_WARN, left / (ALERT_US / 1000), cfgCouleur ? colWarn : C_WHITE);
        } else if ((int)(iconUntil - now) > 0) {
            if (okFb) {
                if (iconMode == MODE_BT)
                    drawBadge(top, bw, fmt, B_BT, -1, cfgCouleur ? colBt : C_WHITE);
                else if (iconMode == MODE_CONN)
                    drawBadge(top, bw, fmt, B_CONN, -1, cfgCouleur ? colBt : C_WHITE);
                else if (iconMode == MODE_DISC)
                    drawBadge(top, bw, fmt, B_DISC, -1, cfgCouleur ? colHp : C_WHITE);
                else if (iconMode == MODE_AOFF)
                    drawBadge(top, bw, fmt, B_AOFF, -1, cfgCouleur ? C_GREY : C_WHITE);   /* v8.10 : fixe, sans clignoter */
                else if (iconMode == MODE_BTOFF) {
                    if ((((now - iconStart) / BLINK_US) % 2) == 0)   /* clignote comme l'alerte */
                        drawBadge(top, bw, fmt, B_OFF, -1, cfgCouleur ? C_GREY : C_WHITE);
                }
                else
                    drawBadge(top, bw, fmt, B_HP, -1, cfgCouleur ? colHp : C_WHITE);
            }
        } else {
            iconMode = -1;
        }
        if (menuOpen && okFb && isVsh) drawMenu(top, bw, fmt);   /* v8.9 : apercu du badge pose avec le menu (menuPrepare) */
        pspSdkSetK1(k1);
    }
    return setFbOrig(top, bw, fmt, sync);
}

static void iconShow(int mode)
{
    if (!setFbOrig || !cfgIcone) return;   /* v7.16 : le crochet est aussi pose pour le menu */
    iconStart = sceKernelGetSystemTimeLow();
    iconUntil = iconStart + ((mode == MODE_BTOFF || mode == MODE_AOFF) ? 2 * ICON_US : ICON_US);   /* message long : 2 s */
    iconMode = mode;
}

/* ---------------- routage ---------------- */

static void setMode(int want, const char *why, int show)
{
    char buf[64];
    int r = (routGet() == want) ? 0 : routSet(want);
    desired = want;
    snprintf(buf, sizeof(buf), "%s -> %s%s\n", why, want == MODE_BT ? "BT" : "HP", r < 0 ? " (erreur)" : "");
    logline(buf);
    if (show) iconShow(want == MODE_BT && hpCached != 1 ? MODE_DISC : want);   /* v8.7 : BT demande sans ecouteurs = "Deconnecte" */
}

/* Accroche directement le debut de sceDisplaySetFrameBuf (attrape tous les appelants, XMB compris).
 * Securite : on refuse si l'une des 2 premieres instructions est un saut ou un branchement. */
static unsigned int tramp[4];
static unsigned int hookI0, hookI1, hookAddr;
static int hookState = 0; /* 0 = non pose, 1 = pose, -1 = refuse */

static int isBranch(unsigned int i)
{
    unsigned int op = i >> 26;
    if (op == 0) { unsigned int f = i & 0x3F; return f == 0x08 || f == 0x09; }  /* jr, jalr */
    return op == 0x01 || op == 0x02 || op == 0x03 || (op >= 0x04 && op <= 0x07) || (op >= 0x14 && op <= 0x17);
}

static void hookDisplay(void)
{
    unsigned int a = sctrlHENFindFunction("sceDisplay_Service", "sceDisplay", NID_SETFB);
    if (!a) { hookState = -1; return; }
    hookAddr = a;
    hookI0 = _lw(a); hookI1 = _lw(a + 4);
    if (isBranch(hookI0) || isBranch(hookI1)) { hookState = -1; return; }
    tramp[0] = hookI0;
    tramp[1] = hookI1;
    tramp[2] = 0x08000000 | (((a + 8) >> 2) & 0x03FFFFFF);   /* j a+8 */
    tramp[3] = 0;                                            /* nop */
    setFbOrig = (void *)tramp;
    sctrlFlushCache();
    _sw(0x08000000 | ((((unsigned int)setFbHook) >> 2) & 0x03FFFFFF), a);  /* j setFbHook */
    _sw(0, a + 4);                                                          /* nop */
    sctrlFlushCache();
    hookState = 1;
}

/* ---------------- v7.10 : coupure de la sortie casque en mode haut-parleurs ----------------
 * On accroche sceCodecSetHeadphoneVolume : tant que hpMute vaut 1, toute demande du systeme
 * (changement de volume, routage, reveil) est remplacee par "muet". On retient la derniere valeur
 * demandee pour la remettre quand on repasse en Bluetooth. */
static unsigned int ctramp[4];
static unsigned int cI0, cI1, cAddr;
static int codecState = 0;                 /* 0 = non pose, 1 = pose, -1 = refuse, -2 = introuvable */
static int (*codecOrig)(int);
static volatile int hpMute = 0, hpMuteApplied = 0;
static volatile int lastHpVol = 0, haveHpVol = 0;

static int codecHook(int vol)
{
    lastHpVol = vol; haveHpVol = 1;
    return codecOrig((hpMute && !sysPaused) ? HPVOL_MUTE : vol);   /* v7.10.1 : on ne touche a rien pendant veille/reveil */
}


static void hookCodec(void)
{
    unsigned int a = sctrlHENFindFunction("sceWM1801_Driver", "sceCodec_driver", NID_CODEC_HPVOL);   /* PSP 3000 */
    if (!a) a = sctrlHENFindFunction("sceWM8750_Driver", "sceCodec_driver", NID_CODEC_HPVOL);         /* PSP 1000/2000 */
    if (!a) { codecState = -2; return; }
    cAddr = a;
    cI0 = _lw(a); cI1 = _lw(a + 4);
    if (isBranch(cI0) || isBranch(cI1)) { codecState = -1; return; }
    ctramp[0] = cI0;
    ctramp[1] = cI1;
    ctramp[2] = 0x08000000 | (((a + 8) >> 2) & 0x03FFFFFF);
    ctramp[3] = 0;
    codecOrig = (void *)ctramp;
    sctrlFlushCache();
    _sw(0x08000000 | ((((unsigned int)codecHook) >> 2) & 0x03FFFFFF), a);
    _sw(0, a + 4);
    sctrlFlushCache();
    codecState = 1;
}

/* v7.16f : on accroche directement sceCtrlReadBufferPositive(pad, n) : c'est par elle que l'XMB lit
 * les touches (diag : 60 appels/s, a0 = tampon, a1 = 1). Ses premieres instructions peuvent deja etre
 * un saut pose par un autre plugin (ici "j 0x8806B854 ; nop") : le trampoline sait reprendre ce saut,
 * les deux accroches s'enchainent. Pendant le menu, les autres threads recoivent des touches vides. */
#define NID_READ_POS 0x1F803938
/* v7.16c : sceCtrlSetButtonMasks (sceCtrl_driver, 0x7CA723DC -> 0xF8346777 en 6.60, table ARK nid_660_data.c).
 * Masque 0xFFFF mode 1 = les applications en mode utilisateur (l'XMB) ne voient plus les touches,
 * lectures ET "latch" ; notre thread (mode noyau) voit toujours les vraies touches. */
static int (*setBtnMask)(unsigned int, unsigned int);
static int maskOn = 0;
static int maskRet = 0x7777;
static void menuMask(int on)
{
    if (!setBtnMask || on == maskOn) return;
    int r = setBtnMask(0xFFFF, on ? 1 : 0);
    if (on) maskRet = r;
    maskOn = on;
}
static unsigned int rtramp[8];
static unsigned int rI0, rI1, rAddr;
static int ctrlState = 0;                  /* 0 = non pose, 1 = pose, -1..-4 = refuse (raison) */
static int (*readOrig)(SceCtrlData *, int);
static SceUID mainThid = -1;
static volatile unsigned int rhCalls = 0, rhZero = 0, rhLeak = 0;   /* v8.4.1 : diagnostic de fuite */
/* v8.10c : R + START ouvrait le menu mais l'XMB recevait START avant le blocage et lancait le jeu
 * choisi (RetroMasta). Tant que R est tenu, START est retire de ce que lisent les autres fils. */
static volatile int rHeld = 0;   /* R tenu (lu par le fil principal) */
static void padFilter(SceCtrlData *pad, int r)
{
    if (r <= 0 || !pad || !(menuOpen || menuBlock || rHeld)) return;   /* v8.10d : chemin rapide comme avant (aucun appel) */
    if (sceKernelGetThreadId() == mainThid) return;
    int bl = menuOpen || menuBlock;
    for (int i = 0; i < r && i < 64; i++) {
        if (bl) { pad[i].Buttons = 0; pad[i].Lx = 128; pad[i].Ly = 128; }
        else if (pad[i].Buttons & PSP_CTRL_RTRIGGER) pad[i].Buttons &= ~PSP_CTRL_START;
    }
}
static void latchFilter(SceCtrlLatch *l)
{
    if (!l || !(menuOpen || menuBlock || rHeld)) return;
    if (sceKernelGetThreadId() == mainThid) return;
    if (menuOpen || menuBlock) { memset(l, 0, sizeof(*l)); return; }
    if ((l->uiPress | l->uiMake) & PSP_CTRL_RTRIGGER) {
        l->uiMake &= ~PSP_CTRL_START; l->uiBreak &= ~PSP_CTRL_START; l->uiPress &= ~PSP_CTRL_START; l->uiRelease &= ~PSP_CTRL_START;
    }
}
static int readHook(SceCtrlData *pad, int n)
{
    int r = readOrig(pad, n);
    rhCalls++;
    if ((menuOpen || menuBlock) && r > 0 && pad) { if (sceKernelGetThreadId() != mainThid) rhZero++; else rhLeak++; }
    padFilter(pad, r);
    return r;
}
/* branchement conditionnel simple (beq, bne, blez, bgtz, versions "likely", bltz/bgez[l]) ? */
static int isCondBranch(unsigned int i)
{
    unsigned int op = i >> 26;
    if ((op >= 0x04 && op <= 0x07) || (op >= 0x14 && op <= 0x17)) return 1;
    if (op == 0x01) { unsigned int rt = (i >> 16) & 0x1F; return rt <= 3; }
    return 0;
}
/* Trampoline qui execute les 2 premieres instructions deplacees puis revient dans la fonction.
 * Gere un branchement conditionnel en 1re ou 2e position (cible recalculee via un saut long).
 * Renvoie -1 si la forme n'est pas geree (jr, j, jal, branchement avec lien, 2 branchements). */
static int makeTramp(unsigned int a, unsigned int *t)
{
    unsigned int i0 = _lw(a), i1 = _lw(a + 4), i2 = _lw(a + 8);
    /* saut simple "j X" (adresse absolue) : on le recopie tel quel avec son delai, pas de retour */
    if ((i0 >> 26) == 0x02 && !isBranch(i1)) { t[0] = i0; t[1] = i1; return 0; }
    if ((i1 >> 26) == 0x02 && !isBranch(i0) && !isBranch(i2)) { t[0] = i0; t[1] = i1; t[2] = i2; return 0; }
    int b0 = isCondBranch(i0), b1 = isCondBranch(i1);
    if ((isBranch(i0) && !b0) || (isBranch(i1) && !b1) || (b0 && b1)) return -1;
    if (!b0 && !b1) {
        t[0] = i0; t[1] = i1;
        t[2] = 0x08000000 | (((a + 8) >> 2) & 0x03FFFFFF); t[3] = 0;
        return 0;
    }
    if (b1 && isBranch(i2)) return -1;
    int bi = b0 ? 0 : 1;
    unsigned int bins = b0 ? i0 : i1;
    unsigned int target = a + bi * 4 + 4 + (((int)(short)(bins & 0xFFFF)) << 2);
    if (b0) {   /* [b->stub, delai, j a+8, nop, stub: j cible, nop] */
        t[0] = (bins & 0xFFFF0000) | ((4 - 1) & 0xFFFF); t[1] = i1;
        t[2] = 0x08000000 | (((a + 8) >> 2) & 0x03FFFFFF); t[3] = 0;
        t[4] = 0x08000000 | ((target >> 2) & 0x03FFFFFF); t[5] = 0;
    } else {    /* [i0, b->stub, delai(i2), j a+12, nop, stub: j cible, nop] */
        t[0] = i0; t[1] = (bins & 0xFFFF0000) | ((5 - 2) & 0xFFFF); t[2] = i2;
        t[3] = 0x08000000 | (((a + 12) >> 2) & 0x03FFFFFF); t[4] = 0;
        t[5] = 0x08000000 | ((target >> 2) & 0x03FFFFFF); t[6] = 0;
    }
    return 0;
}


/* v8.5 : sur cette PSP, l'XMB ne passe PAS par sceCtrlReadBufferPositive pendant le menu (mesure :
 * lectures=0) : on accroche aussi PeekBufferPositive, ReadLatch et PeekLatch (meme principe :
 * touches vides pour tous les threads sauf le notre tant que le menu est ouvert). */
typedef struct { unsigned int nid, addr, i0, i1, t[8]; volatile unsigned int calls; int st; const char *lib; } XHook;
static XHook xhPeek = { 0x3A622550 }, xhRLatch = { 0x0B588501 }, xhPLatch = { 0xB1D0E5CD };
/* v8.6 : versions noyau (sceCtrl_driver, NID 6.60 d'apres la table d'ARK nid_660_data.c) : si elles sont a
 * une autre adresse, un plugin qui lit les touches pour l'XMB par elles echappait au blocage */
static XHook xhDRead = { 0xBE30CED0 }, xhDPeek = { 0x2BA616AF }, xhDRLatch = { 0x7F7C4E0A }, xhDPLatch = { 0x637CB76C };
static unsigned int ctrlUserAddr[4];
static int peekHook(SceCtrlData *pad, int n)
{
    int r = ((int (*)(SceCtrlData *, int))xhPeek.t)(pad, n);
    xhPeek.calls++;
    padFilter(pad, r);
    return r;
}
static int rlatchHook(SceCtrlLatch *l)
{
    int r = ((int (*)(SceCtrlLatch *))xhRLatch.t)(l);
    xhRLatch.calls++;
    latchFilter(l);
    return r;
}
static int platchHook(SceCtrlLatch *l)
{
    int r = ((int (*)(SceCtrlLatch *))xhPLatch.t)(l);
    xhPLatch.calls++;
    latchFilter(l);
    return r;
}

static volatile unsigned int dCalls = 0;
static int dreadHook(SceCtrlData *pad, int n)
{
    int r = ((int (*)(SceCtrlData *, int))xhDRead.t)(pad, n);
    xhDRead.calls++;
    padFilter(pad, r);
    return r;
}
static int dpeekHook(SceCtrlData *pad, int n)
{
    int r = ((int (*)(SceCtrlData *, int))xhDPeek.t)(pad, n);
    xhDPeek.calls++;
    padFilter(pad, r);
    return r;
}
static int drlatchHook(SceCtrlLatch *l)
{
    int r = ((int (*)(SceCtrlLatch *))xhDRLatch.t)(l);
    xhDRLatch.calls++;
    latchFilter(l);
    return r;
}
static int dplatchHook(SceCtrlLatch *l)
{
    int r = ((int (*)(SceCtrlLatch *))xhDPLatch.t)(l);
    xhDPLatch.calls++;
    latchFilter(l);
    return r;
}
static void xhook(XHook *h, void *fn)
{
    unsigned int a = sctrlHENFindFunction("sceController_Service", h->lib ? h->lib : "sceCtrl", h->nid);
    if (!a) { h->st = -1; return; }
    for (int i = 0; i < 4; i++) if (ctrlUserAddr[i] == a) { h->st = 2; return; }   /* meme fonction : deja accrochee */
    if ((a & 0x1FFFFFFF) < 0x08000000 || (a & 0x1FFFFFFF) >= 0x0A000000) { h->st = -3; return; }
    h->i0 = _lw(a); h->i1 = _lw(a + 4);
    if (makeTramp(a, h->t) < 0) { h->st = -4; return; }
    h->addr = a;
    sctrlFlushCache();
    _sw(0x08000000 | ((((unsigned int)fn) >> 2) & 0x03FFFFFF), a);
    _sw(0, a + 4);
    sctrlFlushCache();
    h->st = 1;
}
/* v8.7.12 : crochets sur la fin de dessin de l'XMB */
static XHook xhGeDraw = { 0xB287BD61 }, xhGeList = { 0x03444EB4 };
static int geDrawHook(int mode)
{
    int r = ((int (*)(int))xhGeDraw.t)(mode);
    syncCalls++;
    if (mode == 0 && menuOpen && !sceKernelIsIntrContext()) menuPrepare();
    return r;
}
static int geListHook(int id, int mode)
{
    int r = ((int (*)(int, int))xhGeList.t)(id, mode);
    syncCalls++;
    if (mode == 0 && menuOpen && !sceKernelIsIntrContext()) menuPrepare();
    return r;
}
static void ghook(XHook *h, void *fn)
{
    unsigned int a = sctrlHENFindFunction("sceGE_Manager", "sceGe_user", h->nid);
    if (!a) { h->st = -1; return; }
    if ((a & 0x1FFFFFFF) < 0x08000000 || (a & 0x1FFFFFFF) >= 0x0A000000) { h->st = -3; return; }
    h->i0 = _lw(a); h->i1 = _lw(a + 4);
    if (makeTramp(a, h->t) < 0) { h->st = -4; return; }
    h->addr = a;
    sctrlFlushCache();
    _sw(0x08000000 | ((((unsigned int)fn) >> 2) & 0x03FFFFFF), a);
    _sw(0, a + 4);
    sctrlFlushCache();
    h->st = 1;
}
/* v8.10 : touches de telecommande (port 2,5 mm). RetroMasta : Appairer lance le jeu choisi dans l'XMB.
 * Deduit : l'impulsion du contact 8 est lue comme une touche de telecommande (lib sceHprm, que le
 * menu ne bloquait pas). On vide ces touches menu ouvert et pendant l'impulsion + 1,5 s. */
static XHook xhHKey = { 0x1910B327 }, xhHPLatch = { 0x2BCEC83E }, xhHRLatch = { 0x40D2F9F0 };
static volatile unsigned int hprmQuietUntil = 0;
static int hprmQuiet(void)
{
    return menuOpen || menuBlock || (int)(hprmQuietUntil - sceKernelGetSystemTimeLow()) > 0;
}
static int hkeyHook(unsigned int *k)
{
    int r = ((int (*)(unsigned int *))xhHKey.t)(k);
    xhHKey.calls++;
    if (k && hprmQuiet()) *k = 0;
    return r;
}
static int hplatchHook(unsigned int *l)
{
    int r = ((int (*)(unsigned int *))xhHPLatch.t)(l);
    xhHPLatch.calls++;
    if (l && hprmQuiet()) memset(l, 0, 16);
    return r;
}
static int hrlatchHook(unsigned int *l)
{
    int r = ((int (*)(unsigned int *))xhHRLatch.t)(l);
    xhHRLatch.calls++;
    if (l && hprmQuiet()) memset(l, 0, 16);
    return r;
}
static void hhook(XHook *h, void *fn)
{
    unsigned int a = sctrlHENFindFunction("sceHP_Remote_Driver", "sceHprm", h->nid);
    if (!a) { h->st = -1; return; }
    if ((a & 0x1FFFFFFF) < 0x08000000 || (a & 0x1FFFFFFF) >= 0x0A000000) { h->st = -3; return; }
    if (h == &xhHPLatch && xhHKey.addr == a) { h->st = 2; return; }
    h->i0 = _lw(a); h->i1 = _lw(a + 4);
    if (makeTramp(a, h->t) < 0) { h->st = -4; return; }
    h->addr = a;
    sctrlFlushCache();
    _sw(0x08000000 | ((((unsigned int)fn) >> 2) & 0x03FFFFFF), a);
    _sw(0, a + 4);
    sctrlFlushCache();
    h->st = 1;
}
static void xunhook(XHook *h)
{
    if (h->st == 1 && h->addr) { _sw(h->i0, h->addr); _sw(h->i1, h->addr + 4); sctrlFlushCache(); h->st = 0; }
}
static void hookCtrl(void)
{
    unsigned int a = sctrlHENFindFunction("sceController_Service", "sceCtrl", NID_READ_POS);
    if (!a) { ctrlState = -1; return; }
    if ((a & 0x1FFFFFFF) < 0x08000000 || (a & 0x1FFFFFFF) >= 0x0A000000) { ctrlState = -3; return; }
    rAddr = a;
    rI0 = _lw(a); rI1 = _lw(a + 4);
    if (makeTramp(a, rtramp) < 0) { ctrlState = -4; return; }
    readOrig = (void *)rtramp;
    sctrlFlushCache();
    _sw(0x08000000 | ((((unsigned int)readHook) >> 2) & 0x03FFFFFF), a);
    _sw(0, a + 4);
    sctrlFlushCache();
    ctrlState = 1;
    xhook(&xhPeek, peekHook); xhook(&xhRLatch, rlatchHook); xhook(&xhPLatch, platchHook);
    ctrlUserAddr[0] = rAddr; ctrlUserAddr[1] = xhPeek.addr; ctrlUserAddr[2] = xhRLatch.addr; ctrlUserAddr[3] = xhPLatch.addr;
    xhDRead.lib = xhDPeek.lib = xhDRLatch.lib = xhDPLatch.lib = "sceCtrl_driver";
    xhook(&xhDRead, dreadHook); xhook(&xhDPeek, dpeekHook); xhook(&xhDRLatch, drlatchHook); xhook(&xhDPLatch, dplatchHook);
    if (isVsh) { ghook(&xhGeDraw, geDrawHook); ghook(&xhGeList, geListHook); }
    if (isVsh) { hhook(&xhHKey, hkeyHook); hhook(&xhHPLatch, hplatchHook); hhook(&xhHRLatch, hrlatchHook); }
}

/* appele par le thread (jamais pendant veille/arret) */
static void codecApply(void)
{
    if (codecState != 1 || hpMute == hpMuteApplied) return;
    if (hpMute) codecOrig(HPVOL_MUTE);
    else if (haveHpVol) codecOrig(lastHpVol);
    hpMuteApplied = hpMute;
}

/* ---------------- alerte a la mise en veille ---------------- */
/* Appele par le systeme quand on glisse POWER. 0x100 = demande de mise en veille : en renvoyant
 * une valeur negative, on la refuse ; notre thread la redemande apres l'alerte. */
/* v8.0 : demande de veille/arret (0x100) -> module coupe tout de suite (aucune I/O ici) ;
 * annulation (0x101) ou reveil (0x400000) -> le thread le rallume. */
static int (*usbPower)(int);
static int (*usbGet)(void);
static volatile int btOn = 0, sleeping = 0;
/* v8.4 : demande un son (XMB seulement, jamais pendant veille/arret) */
static void snd(int which)
{
    /* v8.8 : reglage Sons (1 = connexion seulement, 2 = aucun) */
    if (cfgSons == 2 || (cfgSons == 1 && which != S_CONN && which != S_DISC)) return;
    if (sndThid >= 0 && isVsh && !sleeping && !sysPaused && !stopReq) sndReq = which; }
static volatile unsigned int sleepAt = 0;
static int sysEvent(int ev_id, char *ev_name, void *param, int *result)
{
    if (ev_id == 0x100) {
        sleeping = 1; sleepAt = sceKernelGetSystemTimeLow();
        /* v8.2.2 : AUCUN appel syscon ici (le gestionnaire tourne pendant l'arret/reinitialisation ;
         * un appel a ce moment bloque la PSP). La PSP coupe le port seule (mesure : "coupe par le systeme").
         * v8.2.3 : btOn reste a 1 pour que le contact 8 reste bloque (sinon la PSP appuierait sur PAIR
         * pendant l'arret) ; au reveil le thread voit le port coupe (usbGet = 0) et rallume. */
        return 0;
    }
    if (ev_id == 0x102) { pausedAt = sceKernelGetSystemTimeLow(); sysPaused = 1; hpMuteApplied = 0; return 0; }
    if (ev_id == 0x101 || ev_id == 0x400000) { sysPaused = 0; sleeping = 0; noConnSince = sceKernelGetSystemTimeLow(); return 0; }
    return 0;
}

static PspSysEventHandler sysEventHandler = {
    sizeof(PspSysEventHandler), "btswitch", 0x00FFFF00, sysEvent };
static int sysEventOk = -999;

/* ---------------- v8.0 : contact 8 du port remote (Q2 -> bouton PAIR du module) ----------------
 * Le pilote telecommande allume le contact 8 toutes les ~3 s quand un casque est detecte (donc quand
 * les ecouteurs sont connectes) : chaque allumage appuierait sur PAIR. On bloque ces demandes tant
 * que le module est allume ; seul le plugin peut l'allumer (myHR). Mesure 29/12 : la puce refuse
 * (0x80250083) quand aucun casque n'est detecte. */
static unsigned int hrTramp[4], hrI0, hrI1, hrAddr;
static int hrState = 0;                    /* 0 = non pose, 1 = pose, -1 = introuvable, -2 = refuse */
static int (*hrOrig)(int);
static volatile int hrOurs = 0, hrBlocked = 0;
static int hrHook(int power)
{
    if (hrOurs || !btOn || !power) return hrOrig(power);
    hrBlocked++;
    return 0;
}
static void hookHR(void)
{
    unsigned int a = sctrlHENFindFunction("sceSYSCON_Driver", "sceSyscon_driver", 0xBB7260C8);
    if (!a) a = sctrlHENFindFunction("sceSYSCON_Driver", "sceSyscon_driver", 0x44439604);
    if (!a) { hrState = -1; return; }
    hrI0 = _lw(a); hrI1 = _lw(a + 4);
    if (isBranch(hrI0) || isBranch(hrI1)) { hrState = -2; return; }
    hrTramp[0] = hrI0; hrTramp[1] = hrI1;
    hrTramp[2] = 0x08000000 | (((a + 8) >> 2) & 0x03FFFFFF); hrTramp[3] = 0;
    hrOrig = (void *)hrTramp; hrAddr = a;
    sctrlFlushCache();
    _sw(0x08000000 | ((((unsigned int)hrHook) >> 2) & 0x03FFFFFF), a); _sw(0, a + 4);
    sctrlFlushCache();
    hrState = 1;
}
static void *findSyscon(unsigned int a, unsigned int b)
{
    void *p = (void *)sctrlHENFindFunction("sceSYSCON_Driver", "sceSyscon_driver", a);
    if (!p) p = (void *)sctrlHENFindFunction("sceSYSCON_Driver", "sceSyscon_driver", b);
    return p;
}
/* v8.0 : "Appairer" = appui de 0,3 s sur PAIR via le contact 8. La PSP ne l'accepte que si un casque
 * est detecte, donc seulement quand des ecouteurs sont deja connectes. */
static int pairPress(void)
{
    if (!hrOrig || !btOn) return -9;
    int r = -1;
    /* v8.1 : apres une veille, la PSP refuse parfois (0x80250083) quelques secondes : on reessaie 5 s */
    for (int k = 0; k < 10 && !stopReq; k++) {
        hrOurs = 1; r = hrOrig(1); hrOurs = 0;
        if (r >= 0) break;
        sceKernelDelayThread(500000);
    }
    if (r < 0) return r;
    sceKernelDelayThread(300000);
    hrOurs = 1; hrOrig(0); hrOurs = 0;
    return r;
}
static void doPair(const char *why)
{
    char b[96];
    if (hpCached != 1) {
        voletMsg = 1; pairState = 3; pairShowUntil = sceKernelGetSystemTimeLow() + 4000000;
        snprintf(b, sizeof(b), "appairer (%s) : aucun ecouteur connecte, rien fait\n", why);
        logline(b);
        return;
    }
    pairState = 1;
    if (menuOpen) menuRender();   /* v8.10c : « En cours… » affiche AVANT l'impulsion (le fil est occupe jusqu'a 5 s) */
    hprmQuietUntil = sceKernelGetSystemTimeLow() + 8000000;   /* v8.10 : couvre les 5 s d'essais + l'impulsion */
    int r = pairPress();
    hprmQuietUntil = sceKernelGetSystemTimeLow() + 1500000;
    voletMsg = 1; pairState = r >= 0 ? 2 : 3; pairShowUntil = sceKernelGetSystemTimeLow() + 2500000;
    snprintf(b, sizeof(b), "appairer (%s) : retour=0x%08X\n", why, r);
    logline(b);
}
/* allume/coupe le module ; renvoie le code de la PSP */
static int btPower(int on)
{
    if (!usbPower) return -9;
    int r = usbPower(on ? 1 : 0);
    if (r >= 0) btOn = on ? 1 : 0;
    if (on) noConnSince = sceKernelGetSystemTimeLow();
    return r;
}

static void resolve(void)
{
    char buf[200];
    peekPos = (void *)sctrlHENFindFunction("sceController_Service", "sceCtrl", NID_PEEK_POS);
    routSet = (void *)sctrlHENFindFunction("sceImpose_Driver", "sceAudioRouting", NID_ROUT_SET);
    routGet = (void *)sctrlHENFindFunction("sceImpose_Driver", "sceAudioRouting", NID_ROUT_GET);
    wlanSw  = (void *)sctrlHENFindFunction("sceWlan_Driver", "sceWlanDrv", NID_WLAN_SW);
    impGet  = (void *)sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMP_GET);
    impSet  = (void *)sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMP_SET);

    int wantIcon = cfgIcone && (isVsh || cfgIconeJeux);
    if (wantIcon || isVsh) hookDisplay();   /* v7.16 : toujours dans l'XMB (menu) */
    if (isVsh) {
        hookCtrl();
        setBtnMask = (void *)sctrlHENFindFunction("sceController_Service", "sceCtrl_driver", 0xF8346777);
        if (!setBtnMask) setBtnMask = (void *)sctrlHENFindFunction("sceController_Service", "sceCtrl_driver", 0x7CA723DC);
    }
    hpExist    = (void *)sctrlHENFindFunction("sceHP_Remote_Driver", "sceHprm", NID_HP_EXIST);
    reqSuspend = (void *)sctrlHENFindFunction("scePower_Service", "scePower", NID_REQ_SUSP);
    reqStandby = (void *)sctrlHENFindFunction("scePower_Service", "scePower", NID_REQ_STBY);
    if (codecState != 1) hookCodec();
    pwrSw      = (void *)sctrlHENFindFunction("sceSYSCON_Driver", "sceSyscon_driver", NID_PWR_SW);
    if (cfgLed) ledSet = (void *)sctrlHENFindFunction("sceLED_Service", "sceLed_driver", NID_LED_SET);
    sysEventOk = sceKernelRegisterSysEventHandler(&sysEventHandler);
    snprintf(buf, sizeof(buf), "start v8.10f (%s, %s %s): %s, mode %s, icone %s, alerte %s%s, couleur %d, coupure casque %s, led %s, menu %s%s\n",
             cfgEn ? "en" : "fr", cfgRetro ? "retro" : "moderne", cfgLight ? "clair" : "sombre", isVsh ? "XMB" : "jeu", routGet && routGet() == MODE_BT ? "BT" : "HP",
             hookState == 1 ? "ok" : hookState == 0 ? "off" : "REFUSEE",
             !cfgAlerte ? "off" : (sysEventOk >= 0 && (hookState == 1 || ledSet) && hpExist && reqSuspend) ? "ok" : "indispo", (cfgAlerte && reqStandby && pwrSw) ? " +arret" : "", cfgCouleur,
             codecState == 1 ? "ok" : codecState == -2 ? "INTROUVABLE" : "REFUSEE",
             !cfgLed ? "off" : ledSet ? "ok" : "INTROUVABLE", ctrlState == 1 ? "ok" : !isVsh ? "off" : ctrlState == -1 ? "REFUSE 1" : ctrlState == -2 ? "REFUSE 2" : ctrlState == -3 ? "REFUSE 3" : "REFUSE 4", !isVsh ? "" : setBtnMask ? " +masque" : " (masque INTROUVABLE)");
    logline(buf);
    usbPower = findSyscon(0x47378317, 0x3987FEA3);
    usbGet   = findSyscon(0xEB11E9DE, 0xEE81C5B1);
    snprintf(buf, sizeof(buf), "v8.10f: bt=%d alim module %s, contact 8 %s, inter wifi %s\n", cfgBt,
             usbPower ? "ok" : "INTROUVABLE", hrState == 1 ? "bloque" : hrState == -1 ? "INTROUVABLE" : "REFUSE",
             cfgWlan ? "oui" : "non");
    logline(buf);
    /* v8.9 : memoire libre (bloc le plus grand), a suivre avant d'ajouter des themes */
    snprintf(buf, sizeof(buf), "memoire libre : noyau %u o, utilisateur %u o (menu : %u o)\n",
             (unsigned)sceKernelPartitionMaxFreeMemSize(1), (unsigned)sceKernelPartitionMaxFreeMemSize(2), (unsigned)(MBW * MBH * 4 * 2));
    logline(buf);
}

static int menuDirty = 0, wlanBefore = 1;
/* v7.17 : copie des reglages a l'ouverture du menu, pour annuler avec O */
static int snap[16];
static void snapSave(void)
{
    int v[16] = { cfgEn, cfgRetro, cfgTexte, colBtI, colHpI, colWarnI, cfgFond, cfgWlan, cfgDouble,
                  cfgIconeJeux, cfgAlerte, cfgLed, cfgCouleur, cfgBt, cfgSons, cfgLight };
    for (int i = 0; i < 16; i++) snap[i] = v[i];
}
static void snapRestore(void)
{
    cfgEn = snap[0]; cfgRetro = snap[1]; cfgTexte = snap[2]; colBtI = snap[3]; colHpI = snap[4]; colWarnI = snap[5];
    cfgFond = snap[6]; cfgWlan = snap[7]; cfgDouble = snap[8]; cfgIconeJeux = snap[9]; cfgAlerte = snap[10];
    cfgLed = snap[11]; cfgCouleur = snap[12]; cfgBt = snap[13]; cfgSons = snap[14]; cfgLight = snap[15];
}
static unsigned int repeatAt = 0;

/* v8.10 : sortie son choisie au menu : bascule d'abord, puis le son part 150 ms plus tard sur la
 * nouvelle sortie (v8.9 : le son partait avant la bascule et sortait a moitie sur chaque sortie). */
static volatile int sndPend = 0; static volatile unsigned int sndPendAt = 0;
static void outToggle(void)
{
    if (!routSet || !routGet) return;
    if (hpCached != 1) {   /* v8.10b : sans ecouteurs, le son sort deja des haut-parleurs ; v8.10c : message */
        snd(S_BACK); voletMsg = 2; pairState = 3; pairShowUntil = sceKernelGetSystemTimeLow() + 3000000; return;
    }
    setMode(desired == MODE_HP ? MODE_BT : MODE_HP, "menu: sortie", 0);
    hpMute = (desired == MODE_HP);
    codecApply();
    sndPend = desired == MODE_HP ? S_TOFF : S_TON;
    sndPendAt = sceKernelGetSystemTimeLow() + 150000;
}
/* change la valeur de la ligne (applique tout de suite, enregistre a la fermeture) */
static void menuChange(int row, int dir)
{
    if (menuPage == PG_MAIN) {   /* Reglages : Basculer avec, Langue, Sons, Badge en jeu, (Theme) */
        switch (row) {
            case 0: swSet((swIdx() + dir + 4) % 4); break;
            case 1: cfgEn = !cfgEn; break;
            case 2: cfgSons = (cfgSons + dir + 3) % 3; break;
            case 3: badgeSet((badgeIdx() + dir + 3) % 3); break;
        }
        return;
    }
    switch (row) {               /* Theme : Style, Fond, Couleur BT, Couleur HP, Opacite du badge */
        case 0: cfgRetro = !cfgRetro; break;
        case 1: cfgLight = !cfgLight; break;
        case 2: colBtI = (colBtI + dir + NCOLS) % NCOLS; cfgCouleur = 1; break;
        case 3: colHpI = (colHpI + dir + NCOLS) % NCOLS; cfgCouleur = 1; break;
        default: { int f = (cfgFond + 5) / 10 * 10 + dir * 10; cfgFond = f < 50 ? 50 : (f > 100 ? 100 : f); break; }
    }
}

static int main_thread(SceSize args, void *argp)
{
    unsigned int prev = 0, lastPress = 0, lastCheck = 0, restoreAt = 0;
    int waitingSecond = 0, restorePending = 0, prevWlan = -1, eqSaved = -1, muteSaved = -1, prevHp = -1, alertLogged = 0;

    /* 1) v8.0 : plus d'aiguillage force au demarrage (le module est eteint tant que le plugin ne
     *    l'allume pas, le son de demarrage ne peut pas partir vers lui) */
    for (int i = 0; i < 500 && !stopReq && !(routSet && routGet && wlanSw); i++) {
        if (!routSet) routSet = (void *)sctrlHENFindFunction("sceImpose_Driver", "sceAudioRouting", NID_ROUT_SET);
        if (!routGet) routGet = (void *)sctrlHENFindFunction("sceImpose_Driver", "sceAudioRouting", NID_ROUT_GET);
        if (!wlanSw)  wlanSw  = (void *)sctrlHENFindFunction("sceWlan_Driver", "sceWlanDrv", NID_WLAN_SW);
        sceKernelDelayThread(10000);
    }

    /* 2) plus tard, une fois l'XMB charge : reglages, journal, icone */
    for (int i = 0; i < 100 && !stopReq; i++) {      /* 5 s, en maintenant le mode si le systeme le remet par defaut */
        if (desired >= 0 && routGet && routGet() != desired) routSet(desired);
        if (codecState == 0) hookCodec();
        if (codecState == -2 && i < 99) codecState = 0;     /* pilote pas encore charge : on reessaie */
        hpMute = (desired == MODE_HP);
        codecApply();
        sceKernelDelayThread(50000);
    }
    if (stopReq) return 0;
    isVsh = (sceKernelInitKeyConfig() == PSP_INIT_KEYCONFIG_VSH);
    if (isVsh) logTrimIfBig();
    loadConfig();
    resolve();
    if (isVsh) {   /* v8.4 : sons */
        audReserve = (void *)sctrlHENFindFunction("sceAudio_Driver", "sceAudio", NID_AUD_RESERVE);
        audOutBlk  = (void *)sctrlHENFindFunction("sceAudio_Driver", "sceAudio", NID_AUD_OUTBLK);
        audRelease = (void *)sctrlHENFindFunction("sceAudio_Driver", "sceAudio", NID_AUD_RELEASE);
        audSetLen  = (void *)sctrlHENFindFunction("sceAudio_Driver", "sceAudio", NID_AUD_SETLEN);
        audRest    = (void *)sctrlHENFindFunction("sceAudio_Driver", "sceAudio", NID_AUD_REST);
        if (audReserve && audOutBlk && audRelease && audSetLen && audRest) {
            sndThid = sceKernelCreateThread("btswitch_snd", sndThread, 0x10, 0x1000, 0, NULL);   /* v8.7.2 : priorite au-dessus du dessin du menu (sons hachés quand le menu est affiche) */
            if (sndThid >= 0) sceKernelStartThread(sndThid, 0, NULL);
        }
        logline(sndThid >= 0 ? "sons ok\n" : "sons indispo\n");
    }
    if (!peekPos || !routSet || !routGet) { logline("erreur: fonction introuvable, arret\n"); return 0; }
    if (!cfgWlan) {                      /* v8.0 : la PSP choisit seule (detection casque = ecouteurs connectes) */
        desired = -1;
        if (routGet() != MODE_BT) routSet(MODE_BT);   /* mode normal : HP coupes quand un casque est detecte */
    } else if (wlanSw) {
        int w = wlanSw();
        if (w >= 0) setMode(w ? MODE_BT : MODE_HP, "depart WLAN", 0);
    }
    if (wlanSw && cfgWlan) prevWlan = wlanSw();
    /* v8.0 : allumer le module */
    if (cfgBt) {
        char b[64];
        int r = btPower(1);
        snprintf(b, sizeof(b), "module ALLUME : retour=0x%08X etat=%d\n", r, usbGet ? usbGet() : -9);
        logline(b);
    }
    unsigned int lastBt = 0, wakeAt = 0; int wasSleeping = 0, btFails = 0, wakePend = 0;
    /* badge d'etat une fois au rallumage : l'XMB est deja affiche a ce moment (pas de dessin pendant le logo) */
    if (hpExist) hpCached = hpExist();
    unsigned int startBadgeAt = sceKernelGetSystemTimeLow() + 3000000;   /* badge de rallumage : 3 s plus tard */
    int startBadge = 0;   /* v8.0 : badge au rallumage retire (le module se connecte plus tard) */

    while (!stopReq) {
        if (sysPaused) {                                   /* aucun appel systeme pendant l'arret */
            if ((sceKernelGetSystemTimeLow() - pausedAt) > 20000000) sysPaused = 0;   /* securite : reveil manque */
            sceKernelDelayThread(20000);
            continue;
        }
        if (sleeping) {                                    /* v8.0 : veille/arret demande : on ne touche a rien */
            if ((sceKernelGetSystemTimeLow() - sleepAt) > 20000000) sleeping = 0;   /* securite */
            wasSleeping = 1;
            sceKernelDelayThread(20000);
            continue;
        }
        if (ledOn && !alertActive && ledSet) { ledSet(LED_WLAN, 0, 0); ledOn = 0; }   /* securite : alerte terminee ailleurs */
        /* v8.10 : reveil -> le module est coupe puis rallume de force 1,5 s plus tard (MESURE v8.9 : au reveil,
         * le port ne valait pas 0, le plugin croyait le module allume et il restait eteint) */
        if (wasSleeping && !wakePend) { wakePend = 1; wakeAt = sceKernelGetSystemTimeLow() + 1500000; }
        SceCtrlData pad;
        memset(&pad, 0, sizeof(pad));
        peekPos(&pad, 1);
        unsigned int now = sceKernelGetSystemTimeLow();
        rHeld = isVsh && (pad.Buttons & PSP_CTRL_RTRIGGER) ? 1 : 0;
        int pressed = (pad.Buttons & PSP_CTRL_NOTE) && !(prev & PSP_CTRL_NOTE);
        /* v7.16 : R + START ouvre/ferme le menu (XMB seulement ; sans la touche note, qui affiche l'egaliseur) */
        const unsigned int NR = PSP_CTRL_START | PSP_CTRL_RTRIGGER;
        int combo = isVsh && ctrlState == 1 && hookState == 1 && (pad.Buttons & NR) == NR && (prev & NR) != NR;
        unsigned int edge = pad.Buttons & ~prev;
        /* v8.2 : R + SELECT retire (Appairer est dans le menu R + START) */
        if (pairState >= 2 && (int)(now - pairShowUntil) >= 0) { pairState = 0; voletMsg = 0; }
        prev = pad.Buttons;
        if (menuBlock && !menuOpen && !(pad.Buttons & 0xFFFF)) menuBlock = 0;   /* touches relachees apres fermeture */
        menuMask(menuOpen || menuBlock);

        if (impGet && !waitingSecond && !restorePending && (now - lastPress) > 1000000) {
            int eq = impGet(IMP_EQ);
            if (eq >= 0) eqSaved = eq;
            int mu = impGet(IMP_MUTE);
            if (mu >= 0) muteSaved = mu;
        }

        /* v8.10 : fermeture d'urgence (jeu lance volet ouvert) : aucune I/O, l'XMB est en train de quitter */
        if (menuKill) {
            if (menuOpen) { menuOpen = 0; menuBlock = 1; mbufReady = -1; }
            menuKill = 0;
        }
        /* v8.10 : O remonte d'un niveau (Theme -> Reglages -> volet), au volet O = le volet remonte puis
         * se ferme ; R + START ferme tout de suite, partout. Pendant la remontee, les touches sont ignorees. */
        int closeNow = 0;
        if (menuOpen && menuClosing) {
            if (combo) closeNow = 1;
            else if ((int)(now - closeStart) >= VOLET_UP_US) closeNow = 1;
        } else if (combo && !menuOpen) {
            menuSel = 0; menuPage = PG_VOLET; menuDirty = 0; wlanBefore = cfgWlan; menuClosing = 0;
            snapSave();
            sc0 = syncCalls; pd0 = prepDone; pc0 = prepCalls; fs0 = fbSkip; ff0 = fbFallback; fw0 = fbWait; menuOpenAt = now;
            voletAnim = 0; voletAt = now;
            dmaOk = 1; menuBufAlloc(); menuRender(); menuOpen = 1; drawMax = 0; snd(S_OK);
            rhZero = rhLeak = 0; menuEdges = 0; menuCalls0 = rhCalls; mc1 = xhPeek.calls; mc2 = xhRLatch.calls; mc3 = xhPLatch.calls; mc4 = xhDRead.calls; mc5 = xhDPeek.calls; mc6 = xhDRLatch.calls; mc7 = xhDPLatch.calls;
            waitingSecond = 0;
        } else if (combo && menuOpen) {
            closeNow = 1;
        } else if (menuOpen) {
            menuEdges |= edge;
            if (edge & PSP_CTRL_CIRCLE) {
                if (menuPage == PG_PREF) { menuPage = PG_MAIN; menuSel = 4; snd(S_BACK); }
                else if (menuPage == PG_MAIN) { menuPage = PG_VOLET; menuSel = 3; voletAnim = 1000; snd(S_BACK); }
                else { menuClosing = 1; closeStart = now; snd(S_BACK); }
            } else {
                /* navigation : volet = gauche/droite ; menus = haut/bas choisit, gauche/droite change ; repetition si appui long */
                unsigned int dirs = pad.Buttons & (PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
                int fire = 0;
                if (edge & dirs) { fire = 1; repeatAt = now + 400000; }
                else if (dirs && (int)(now - repeatAt) >= 0) { fire = 1; repeatAt = now + 120000; }
                if (fire && menuPage == PG_VOLET) {
                    if (dirs & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) { snd(S_MOVE); menuSel = (menuSel + ((dirs & PSP_CTRL_RIGHT) ? 1 : 3)) % 4; }
                } else if (fire) {
                    int nrw = menuPage == PG_PREF ? P1ROWS : MROWS;
                    if (dirs & PSP_CTRL_UP) { snd(S_MOVE); menuSel = (menuSel + nrw - 1) % nrw; }
                    else if (dirs & PSP_CTRL_DOWN) { snd(S_MOVE); menuSel = (menuSel + 1) % nrw; }
                    else if (menuPage == PG_MAIN && menuSel == 4) { if (dirs & PSP_CTRL_RIGHT) { snd(S_OK); menuPage = PG_PREF; menuSel = 0; } }
                    else if (dirs & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) { snd(S_MOVE); menuChange(menuSel, (dirs & PSP_CTRL_RIGHT) ? 1 : -1); menuDirty = 1; }
                }
                /* X : volet = action de la case ; Reglages = change la valeur ou ouvre Theme ; Theme = change la valeur */
                if ((edge & PSP_CTRL_CROSS) && menuPage == PG_VOLET) {
                    switch (menuSel) {
                        case 0:
                            if (autoOff) { autoOff = 0; cfgBt = 1; } else cfgBt = !cfgBt;   /* applique par le thread */
                            menuDirty = 1; snd((cfgBt && !autoOff) ? S_TON : S_TOFF); break;
                        case 1:
                            if (!pairOk()) { snd(S_BACK); voletMsg = 1; pairState = 3; pairShowUntil = now + 4000000; }   /* message au volet */
                            else if (pairState != 1) { snd(S_OK); doPair("volet"); }
                            break;
                        case 2: outToggle(); break;   /* le son part apres la bascule, sur la nouvelle sortie */
                        default: snd(S_OK); menuPage = PG_MAIN; menuSel = 0; break;
                    }
                } else if ((edge & PSP_CTRL_CROSS) && menuPage == PG_MAIN && menuSel == 4) {
                    snd(S_OK); menuPage = PG_PREF; menuSel = 0;
                } else if (edge & PSP_CTRL_CROSS) {
                    menuChange(menuSel, 1); menuDirty = 1; snd(S_MOVE);
                }
            }
            waitingSecond = 0;
        }
        if (closeNow) {                      /* enregistrer et fermer */
            menuOpen = 0; menuClosing = 0; menuBlock = 1;
            if (combo) snd(S_BACK);
            menuBufFree();
            {
                char d[300];
                snprintf(d, sizeof(d), "diag menu : tampon %s, ge %d/%d sync=%u prep=%u/%u image ok=%u attente=%u repli=%u, pose max=%u us | read=%u peek=%u rl=%u pl=%u | noyau read=%u(%d) peek=%u(%d) rl=%u(%d) pl=%u(%d) | hprm %d/%d/%d appels=%u\n",
                         mbufOk ? "ok" : "NON", xhGeDraw.st, xhGeList.st, syncCalls - sc0, prepDone - pd0, prepCalls - pc0, fbSkip - fs0, fbWait - fw0, fbFallback - ff0, drawMax, rhCalls - menuCalls0, xhPeek.calls - mc1, xhRLatch.calls - mc2, xhPLatch.calls - mc3,
                         xhDRead.calls - mc4, xhDRead.st, xhDPeek.calls - mc5, xhDPeek.st, xhDRLatch.calls - mc6, xhDRLatch.st, xhDPLatch.calls - mc7, xhDPLatch.st, xhHKey.st, xhHPLatch.st, xhHRLatch.st, xhHKey.calls + xhHPLatch.calls + xhHRLatch.calls);
                logline(d);
            }
            if (menuDirty) {
                writeConfig();
                logline("menu: reglages enregistres\n");
                if (cfgWlan != wlanBefore) {
                    if (cfgWlan && wlanSw) {
                        prevWlan = wlanSw();
                        if (prevWlan >= 0) setMode(prevWlan ? MODE_BT : MODE_HP, "menu: WLAN", 0);
                    } else desired = -1;   /* inter Wi-Fi ignore : on garde la sortie actuelle */
                }
            }
            waitingSecond = 0;
        }
        if (menuOpen || combo || closeNow) {
            /* menu : pas de double appui */
        } else if (pressed && cfgDouble) {
            if (waitingSecond && (now - lastPress) < DOUBLE_WINDOW_US) {
                setMode(routGet() == MODE_BT ? MODE_HP : MODE_BT, "double appui", 1);
                waitingSecond = 0;
                restorePending = 1;
                restoreAt = now + 400000;
            } else {
                waitingSecond = 1;
            }
            lastPress = now;
        } else if (waitingSecond && (now - lastPress) >= DOUBLE_WINDOW_US) {
            waitingSecond = 0;
        }

        if (restorePending && (int)(now - restoreAt) >= 0) {
            restorePending = 0;
            if (impSet && eqSaved >= 0 && impGet(IMP_EQ) != eqSaved) impSet(IMP_EQ, eqSaved);
            if (impSet && muteSaved >= 0 && impGet(IMP_MUTE) != muteSaved) impSet(IMP_MUTE, muteSaved);
        }

        if (hpExist) hpCached = hpExist();
        if (startBadge && (int)(now - startBadgeAt) >= 0) {
            startBadge = 0;
            if (desired >= 0 && iconMode < 0 && !alertActive) {
                iconShow(desired == MODE_BT && hpCached == 0 ? MODE_BTOFF : desired);
                iconUntil = iconStart + 3 * ICON_US;   /* 3 s au rallumage */
            }
        }
        if (pwrSw) {                                   /* bouton POWER : sert a reconnaitre un arret complet */
            int p = pwrSw() ? 1 : 0;
            if (p != pwrHeld) { pwrSince = now; pwrHeld = p; }
        }
        if (alertActive && !alertLogged) {
            alertLogged = 1;
            logline("alerte debut\n");
        }
        if (!alertActive) alertLogged = 0;
        if (alertActive) {
            int off = (hpCached != 1);                 /* alim BT coupee */
            int timeout = (now - alertStart) >= ALERT_US;
            if (cfgLed && ledSet && !off && !timeout) {
                /* meme rythme que le message a l'ecran : 0,25 s allumee, 0,25 s eteinte */
                int want = (((now - alertStart) / BLINK_US) % 2) == 0;
                if (want != ledOn) { ledSet(LED_WLAN, want, 0); ledOn = want; }
            }
            if (off || timeout) {
                char b[80];
                if (ledSet && ledOn) { ledSet(LED_WLAN, 0, 0); ledOn = 0; }   /* eteinte AVANT la demande */
                int kind = alertKind;
                /* journal AVANT la demande : plus aucune ecriture une fois la veille/l'arret lance */
                snprintf(b, sizeof(b), "alerte: %s -> %s\n", off ? "alim coupee" : "3 s", kind ? "arret" : "veille");
                logline(b);
                allowUntil = sceKernelGetSystemTimeLow() + 3000000;
                alertActive = 0;
                if (kind) reqStandby(); else reqSuspend();
            }
        }

        if ((now - lastCheck) >= 100000) {   /* 0,1 s : reprise de veille, lancement de jeu */
            lastCheck = now;
            if (wlanSw && cfgWlan) {
                int w = wlanSw();
                if (w >= 0 && prevWlan >= 0 && w != prevWlan) setMode(w ? MODE_BT : MODE_HP, w ? "WLAN ON" : "WLAN OFF", 1);
                if (w >= 0) prevWlan = w;
            }
            /* v8.0 : detection casque = ecouteurs connectes (LINK -> J3) */
            if (hpCached >= 0) {
                if (prevHp >= 0 && hpCached != prevHp) {
                    logline(hpCached == 1 ? "ecouteurs CONNECTES\n" : "ecouteurs deconnectes\n");
                    if (!menuOpen) snd(hpCached == 1 ? S_CONN : S_DISC);
                    /* v8.7 : badges automatiques ; une reconnexion annule un choix "haut-parleurs" (sauf inter Wi-Fi) */
                    if (hpCached == 1 && desired == MODE_HP && !cfgWlan) {
                        desired = -1;
                        if (routGet() != MODE_BT) routSet(MODE_BT);
                        logline("reconnexion : retour automatique en BT\n");
                    }
                    iconShow(hpCached == 1 ? MODE_CONN : MODE_DISC);
                }
                prevHp = hpCached;
            }
            if (wakePend && (int)(now - wakeAt) >= 0) {
                wakePend = 0; wasSleeping = 0;
                if (cfgBt && !autoOff && usbPower) {
                    char b[96];
                    int st = usbGet ? usbGet() : -1;
                    btPower(0);
                    sceKernelDelayThread(300000);
                    int r = btPower(1);
                    if (r < 0) btFails++; else btFails = 0;
                    lastBt = sceKernelGetSystemTimeLow();
                    snprintf(b, sizeof(b), "reveil : port=%d, module coupe puis rallume, retour=0x%08X\n", st, r);
                    logline(b);
                }
            }
            /* v8.0 : rallumer le module s'il a ete coupe par le systeme, 1 fois/s (v8.10 : pas avant le rallumage du reveil) */
            if (!cfgBt && btOn) { btPower(0); logline("menu : module coupe\n"); }
            if (!wakePend && cfgBt && !autoOff && usbPower && btFails < 5 && (now - lastBt) >= 1000000) {
                lastBt = now;
                int st = usbGet ? usbGet() : -1;
                if (!btOn || st == 0) {
                    char b[80];
                    int wasOn = btOn;
                    int r = btPower(1);
                    if (r < 0) btFails++; else btFails = 0;
                    snprintf(b, sizeof(b), "%s : module allume, retour=0x%08X\n", wasSleeping ? "reveil" : wasOn ? "coupe par le systeme" : "menu/veille", r);
                    logline(b);
                }
                wasSleeping = 0;
            }
            /* v8.3 : arret auto */
            if (cfgBt && btOn && !autoOff) {
                if (hpCached == 1) noConnSince = now;
                else if ((int)(now - noConnSince) > AUTO_OFF_US) {   /* v8.3.1 : signe (noConnSince peut etre posterieur a now) */
                    btPower(0); autoOff = 1;
                    logline("arret auto : rien de connecte depuis 1 min, module coupe\n");
                    if (!menuOpen) iconShow(MODE_AOFF);   /* v8.10 : badge « Bluetooth coupé » (le volet montre deja l'etat) */
                }
            }
            if (desired >= 0) {
                int cur = routGet();
                if (cur >= 0 && cur != desired) routSet(desired);
            }
            hpMute = (desired == MODE_HP);
            codecApply();
        }
        /* v8.10 : son de bascule de sortie, une fois la nouvelle sortie en place */
        if (sndPend && (int)(sceKernelGetSystemTimeLow() - sndPendAt) >= 0) { snd(sndPend); sndPend = 0; }
        /* v8.10 : volet qui descend (0,25 s, freine a la fin) et remonte a la fermeture (0,2 s) */
        int anim = 0;
        if (menuOpen && menuPage == PG_VOLET) {
            unsigned int t = sceKernelGetSystemTimeLow();
            if (menuClosing) {
                int e = (int)(t - closeStart); if (e > VOLET_UP_US) e = VOLET_UP_US;
                voletAnim = 1000 - e / (VOLET_UP_US / 1000); anim = 1;
            } else if (voletAnim < 1000) {
                int e = (int)(t - voletAt); if (e > VOLET_DOWN_US) e = VOLET_DOWN_US;
                voletAnim = e / (VOLET_DOWN_US / 1000); anim = 1;
            }
        }
        if (menuOpen) menuRender();   /* v8.7.7 : dessin du menu hors du fil d'affichage */
        sceKernelDelayThread(anim ? 8000 : 20000);
    }
    return 0;
}

int module_start(SceSize args, void *argp)
{
    hookHR();   /* v8.0 : avant tout, pour que le systeme n'appuie jamais sur PAIR */
    mainThid = sceKernelCreateThread("btswitch", main_thread, 0x20, 0x2000, 0, NULL);
    if (mainThid >= 0) sceKernelStartThread(mainThid, 0, NULL);
    return 0;
}

/* Nettoyage complet : appele a l'arret du module ET au redemarrage du VSH (dans ce cas le systeme
 * n'appelle PAS module_stop mais module_reboot_phase / module_reboot_before : sans ca, notre thread
 * continuait d'interroger des pilotes en cours d'arret -> long freeze puis extinction). */
static volatile int cleaned = 0;
static void cleanup(int reboot)
{
    if (cleaned) return;
    cleaned = 1;
    /* v8.10 : jeu lance volet ouvert -> PSP figee sur le logo (RetroMasta). Le menu s'arrete EN PREMIER :
     * plus aucune pose dans les images de l'XMB qui se ferme, crochets du GE retires, tampon rendu. */
    menuOpen = 0; menuClosing = 0; mbufReady = -1;
    xunhook(&xhGeDraw); xunhook(&xhGeList);
    stopReq = 1;
    alertActive = 0;
    iconMode = -1;
    /* v8.2.3 : le thread s'arrete d'abord (plus aucun appel systeme ni ecriture), puis on retire les accroches */
    if (mainThid >= 0) {
        SceUInt timeout = 300000;
        if (sceKernelWaitThreadEnd(mainThid, &timeout) < 0) sceKernelTerminateThread(mainThid);
        sceKernelDeleteThread(mainThid);
        mainThid = -1;
    }
    if (sndThid >= 0) {
        SceUInt t2 = 300000;
        if (sceKernelWaitThreadEnd(sndThid, &t2) < 0) sceKernelTerminateThread(sndThid);
        sceKernelDeleteThread(sndThid);
        sndThid = -1;
    }
    if (sysEventOk >= 0) { sceKernelUnregisterSysEventHandler(&sysEventHandler); sysEventOk = -1; }
    /* v8.0 : module coupe AVANT de rendre le contact 8 au systeme (sinon il pourrait appuyer sur PAIR) */
    /* v8.2.1 : PAS d'appel syscon pendant un redemarrage du VSH (le systeme coupe deja le port) :
     * l'appel usbPower(0) a ce moment est la cause probable de l'extinction. */
    if (btOn && !reboot) btPower(0);
    if (hrState == 1 && hrAddr) { _sw(hrI0, hrAddr); _sw(hrI1, hrAddr + 4); sctrlFlushCache(); hrState = 0; }
    if (codecState == 1 && cAddr) {
        hpMute = 0;
        hpMuteApplied = 0;
        _sw(cI0, cAddr);
        _sw(cI1, cAddr + 4);
        sctrlFlushCache();
        codecState = 0;
    }
    menuOpen = 0; menuBlock = 0;
    menuMask(0);
    if (mbufId >= 0) { sceKernelFreePartitionMemory(mbufId); mbufId = -1; }   /* v8.10 : tampon du menu rendu avant le redemarrage */
    xunhook(&xhDRead); xunhook(&xhDPeek); xunhook(&xhDRLatch); xunhook(&xhDPLatch);
    xunhook(&xhGeDraw); xunhook(&xhGeList);
    xunhook(&xhHKey); xunhook(&xhHPLatch); xunhook(&xhHRLatch);
    xunhook(&xhPeek); xunhook(&xhRLatch); xunhook(&xhPLatch);
    if (ctrlState == 1 && rAddr) {
        _sw(rI0, rAddr);
        _sw(rI1, rAddr + 4);
        sctrlFlushCache();
        ctrlState = 0;
    }
    if (hookState == 1 && hookAddr) {
        _sw(hookI0, hookAddr);
        _sw(hookI1, hookAddr + 4);
        sctrlFlushCache();
        hookState = 0;
    }
}

int module_stop(SceSize args, void *argp) { cleanup(0); return 0; }
int module_reboot_phase(int phase, void *a, int b, int c) { cleanup(1); return 0; }
int module_reboot_before(void *a, int b, int c, int d) { cleanup(1); return 0; }
