#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <math.h>

#define SCREEN_W 1000
#define SCREEN_H 700
#define MAP_W 20
#define MAP_H 14
#define TILE 40
#define MAP_X 100
#define MAP_Y 90
#define ENEMY_COUNT 3
#define STAR_COUNT 90
#define CHASE_RANGE 6

typedef enum {
    INTRO,
    MENU,
    WORLD_MAP,
    EXPLORATION,
    COMBAT,
    VICTORY_SCREEN,
    DEFEAT_SCREEN,
    ENDING
} GameScreen;

typedef struct {
    int x, y;
    int hp, maxHp;
    int attack, medkits, xp, level;
    int plasmaCharges, bombCharges, shieldCharges;
} Player;

typedef struct {
    int x, y;
    int hp, maxHp, attack;
    bool boss, defeated;
    char name[40];
    /* Donnees ajoutees pour le deplacement en exploration. */
    int homeX, homeY;       /* case de depart : le monstre patrouille autour */
    float drawX, drawY;     /* position affichee (en pixels, relative a la carte) */
    float moveTimer;        /* temps avant le prochain pas */
    bool alerted;           /* true si le monstre poursuit l'astronaute */
} Enemy;

typedef enum { PICKUP_MEDKIT, PICKUP_PLASMA, PICKUP_BOMB, PICKUP_SHIELD } PickupType;

typedef struct {
    int x, y;
    PickupType type;
    bool collected;
} Pickup;

typedef struct {
    char name[40];
    Color ground, wall;
    Enemy enemies[ENEMY_COUNT];
    Pickup pickups[4];
    bool unlocked, fragmentCollected, bossDefeated;
} Region;

/* ---------------- MATRICES DE COLLISION ----------------
   Une matrice par zone : 14 lignes (y) de 20 colonnes (x).
   '#' = case bloquee (rocher, mur, arbre, lac profond...)
   '.' = case libre
   '~' = flaque toxique : accessible mais fait perdre des PV
   Appuie sur C en exploration pour afficher ces cases
   par-dessus l'image et ajuster la matrice si besoin. */
static const char zoneMaps[3][MAP_H][MAP_W + 1] = {
    { /* ZONE 1 : RUINES STELLAIRES */
        "####################",
        "#########..#.##..###",
        "##..##.......##....#",
        "##..#.##...####..###",
        "##...###...#.##....#",
        "###.###......###.###",
        "#.............#....#",
        "#..................#",
        "#..####............#",
        "#######.....####.###",
        "#######......#.....#",
        "######......#.#..###",
        "#..####.#...#.######",
        "####################"
    },
    { /* ZONE 2 : JUNGLE TOXIQUE */
        "####################",
        "#########..#########",
        "#.~~#.###...####...#",
        "#.~~#####...########",
        "#.#######...########",
        "########.....#######",
        "#######.......######",
        "#..................#",
        "##.##.......#####.##",
        "##.#####....#####.##",
        "##.#.###....#####.##",
        "##..####...####.~~~#",
        "##...####..#.##.~~~#",
        "####################"
    },
    { /* ZONE 3 : SANCTUAIRE GLACIAL */
        "####################",
        "####################",
        "######...##.########",
        "#########..#########",
        "#####.......########",
        "#####.......###..###",
        "###..............###",
        "#..................#",
        "#....##.......##.###",
        "###..###....####.###",
        "#######.....########",
        "######.##..#.#######",
        "######..#..#...###.#",
        "####################"
    }
};

/* Case de depart de l'astronaute dans chaque zone {x, y}. */
static const int zoneStart[3][2] = { {7, 10}, {9, 12}, {9, 12} };

static Texture2D astronaut;
static Texture2D monsters[3];
static Texture2D bosses[3];
static Texture2D zoneTex[3];
static Texture2D storyTex[6]; /* scenes 1, 2, 3, 5, 6 et 7 */
static int endingScene = 0;
static double endingSceneStart = 0.0;

static Player player;
static Region regions[3];

static GameScreen screen = INTRO;
static int introScene = 0;
static double introSceneStart = 0.0;
static int menuChoice = 0;
static int mapChoice = 0;
static int currentRegion = 0;
static int currentEnemy = -1;
static int activeEnemies[2] = {-1, -1};
static int activeEnemyCount = 0;
static int selectedTarget = 0;
static int approachingEnemy = -1;
static float approachingEnemyX = 930.0f;
static float approachingEnemyTimer = 0.0f;
static bool loadedWasCombat = false;
static bool loadedWasVictory = false;
static int loadedCombatEnemy = -1;
static float astronautArenaX = 285.0f;
static float astronautArenaY = 355.0f;
static bool victoryWasBoss = false;
static char message[180] = "Bienvenue dans The Lost Dungeon.";

static bool quitRequested = false;
static bool showCollision = false;
static float explorationGrace = 0.0f;  /* pendant ce delai, les monstres ne poursuivent pas */
static int defeatChoice = 0;
static int defeatMsgIndex = 0;

static Vector2 stars[STAR_COUNT];

static float starSpeeds[STAR_COUNT];

/* ---------------- SYSTEME DE COMBAT ANIME ---------------- */

typedef enum {
    ATTACK_LASER,
    ATTACK_PLASMA,
    ATTACK_ELECTRIC,
    ATTACK_BOMB
} AttackType;

static AttackType selectedAttack = ATTACK_LASER;
static float playerShake = 0.0f;
static float enemyShake = 0.0f;
static bool playerIsDefending = false;
static Color playerProjectileColor = SKYBLUE;
static char fightActionText[100] = "Choisis une attaque.";

static bool playerProjectileActive = false;
static bool playerCharging = false;
static float playerChargeTimer = 0.0f;
static float playerAttackCooldown = 0.0f;
static float defenseTimer = 0.0f;
static float playerProjectileX = 300.0f;
static int playerProjectileDamage = 0;
static bool enemyShotActive[2] = {false, false};
static bool enemyIsCharging[2] = {false, false};
static float enemyShotX[2] = {665.0f, 665.0f};
static float enemyShotY[2] = {355.0f, 355.0f};
static float enemyCharge[2] = {0.0f, 0.0f};
static float enemyCooldown[2] = {1.5f, 2.1f};
static int enemyShotDamage[2] = {0, 0};
static float bossSpecialTimer = 0.0f;
static bool bossSpecialActive = false;
static float bossSpecialDuration = 0.0f;

static void Say(const char *text)
{
    snprintf(message, sizeof(message), "%s", text);
}

static void LoadTextures(void)
{
    astronaut = LoadTexture("assets/astronaut.png");
    monsters[0] = LoadTexture("assets/monster1.png");
    monsters[1] = LoadTexture("assets/monster2.png");
    monsters[2] = LoadTexture("assets/monster3.png");
    bosses[0] = LoadTexture("assets/boss1.png");
    bosses[1] = LoadTexture("assets/boss2.png");
    bosses[2] = LoadTexture("assets/boss3.png");
    zoneTex[0] = LoadTexture("assets/zone1.png");
    zoneTex[1] = LoadTexture("assets/zone2.png");
    zoneTex[2] = LoadTexture("assets/zone3.png");

    /* Images de l'histoire : les numeros 4 ne sont pas necessaires. */
    storyTex[0] = LoadTexture("assets/intro_space.png");
    storyTex[1] = LoadTexture("assets/intro_crash.png");
    storyTex[2] = LoadTexture("assets/intro_survival.png");
    storyTex[3] = LoadTexture("assets/intro_mission.png");
    storyTex[4] = LoadTexture("assets/ending_portal.png");
    storyTex[5] = LoadTexture("assets/ending_earth.png");
}

static void UnloadTextures(void)
{
    if (astronaut.id != 0) UnloadTexture(astronaut);

    for (int i = 0; i < 3; i++) {
        if (monsters[i].id != 0) UnloadTexture(monsters[i]);
        if (bosses[i].id != 0) UnloadTexture(bosses[i]);
        if (zoneTex[i].id != 0) UnloadTexture(zoneTex[i]);
    }
    for (int i = 0; i < 6; i++) {
        if (storyTex[i].id != 0) UnloadTexture(storyTex[i]);
    }
}

static void InitializeStars(void)
{
    for (int i = 0; i < STAR_COUNT; i++) {
        stars[i].x = (float)GetRandomValue(0, SCREEN_W);
        stars[i].y = (float)GetRandomValue(0, SCREEN_H);
        starSpeeds[i] = (float)GetRandomValue(15, 65) / 10.0f;
    }
}

static void DrawStars(float speedMultiplier)
{
    for (int i = 0; i < STAR_COUNT; i++) {
        stars[i].x -= starSpeeds[i] * speedMultiplier;

        if (stars[i].x < 0) {
            stars[i].x = SCREEN_W;
            stars[i].y = (float)GetRandomValue(0, SCREEN_H);
        }

        DrawPixelV(stars[i], (Color){190, 210, 255, 210});
    }
}

static void DrawSprite(Texture2D texture, Rectangle destination, Color fallback)
{
    if (texture.id != 0) {
        Rectangle source = {
            0, 0, (float)texture.width, (float)texture.height
        };
        Vector2 origin = {0, 0};
        DrawTexturePro(texture, source, destination, origin, 0.0f, WHITE);
    } else {
        DrawRectangleRec(destination, fallback);
    }
}

/* ---------------- INTRO CINEMATIQUE ---------------- */

static const char *introTitles[4] = {
    "UNE MISSION LOINTAINE",
    "LE CRASH",
    "SEUL SUR UNE PLANETE INCONNUE",
    "TROUVER LE CHEMIN DU RETOUR"
};

static const char *introTexts[4] = {
    "En direction d'une planete inconnue, un astronaute accomplit une mission d'exploration.",
    "Soudain, une perturbation frappe le vaisseau. Les commandes ne repondent plus. Le vaisseau s'ecrase.",
    "L'astronaute a survecu. Son vaisseau est detruit et la planete cache d'etranges vestiges.",
    "Trois fragments sont necessaires pour reactiver le portail. Explore les trois regions, vaincs leurs gardiens et rentre sur Terre."
};

static void DrawStoryImage(Texture2D texture)
{
    ClearBackground((Color){5, 9, 24, 255});
    if (texture.id != 0) {
        Rectangle source = {0, 0, (float)texture.width, (float)texture.height};
        Rectangle destination = {0, 0, SCREEN_W, SCREEN_H};
        DrawTexturePro(texture, source, destination, (Vector2){0, 0}, 0.0f, WHITE);
    } else {
        /* Fond de secours si le PNG manque ou porte un nom incorrect. */
        DrawStars(0.35f);
        DrawText("IMAGE INTRO INTROUVABLE", 330, 300, 24, RED);
    }
}

static void DrawIntroSceneArt(int scene)
{
    /* L'introduction utilise les images 1, 2, 3 et 5. */
    DrawStoryImage(storyTex[scene]);
}

static void DrawIntro(void)
{
    DrawIntroSceneArt(introScene);

    DrawRectangle(0, 555, SCREEN_W, 145, Fade(BLACK, 0.82f));
    DrawText(introTitles[introScene], 55, 575, 27, GOLD);

    float elapsed = (float)(GetTime() - introSceneStart);
    int visibleChars = (int)(elapsed * 42.0f);
    int textLength = (int)TextLength(introTexts[introScene]);
    if (visibleChars > textLength) visibleChars = textLength;

    char visibleText[220] = {0};
    for (int i = 0; i < visibleChars && i < 219; i++) {
        visibleText[i] = introTexts[introScene][i];
    }

    DrawText(visibleText, 55, 620, 19, RAYWHITE);
    DrawText("ESPACE : scene suivante     ENTREE : passer l'introduction",
             260, 675, 15, LIGHTGRAY);

    float fade = (float)(GetTime() - introSceneStart);
    if (fade < 0.7f) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Fade(BLACK, 1.0f - fade / 0.7f));
    }
}

static void UpdateIntro(void)
{
    if (IsKeyPressed(KEY_ENTER)) {
        screen = MENU;
        return;
    }

    if (IsKeyPressed(KEY_SPACE) ||
        GetTime() - introSceneStart > 8.5) {
        introScene++;

        if (introScene >= 4) {
            screen = MENU;
        } else {
            introSceneStart = GetTime();
        }
    }
}

/* ---------------- INITIALISATION DU JEU ---------------- */

/* Remet les ennemis d'une region sur leur case de depart. */
static void ResetEnemyPositions(int region)
{
    for (int i = 0; i < ENEMY_COUNT; i++) {
        Enemy *e = &regions[region].enemies[i];
        e->x = e->homeX;
        e->y = e->homeY;
        e->drawX = (float)(e->x * TILE);
        e->drawY = (float)(e->y * TILE);
        e->moveTimer = 0.5f + 0.3f * (float)i;
        e->alerted = false;
    }
}

/* Cree un ennemi avec tous ses champs initialises (evite les avertissements
   "missing initializer"). Les champs de deplacement partent de zero. */
static Enemy MakeEnemy(int x, int y, int hp, int attack, bool boss, const char *name)
{
    Enemy e = {0};
    e.x = x;
    e.y = y;
    e.hp = hp;
    e.maxHp = hp;
    e.attack = attack;
    e.boss = boss;
    e.defeated = false;
    snprintf(e.name, sizeof(e.name), "%s", name);
    return e;
}

static void InitializeRegions(void)
{
    regions[0] = (Region){
        .name = "RUINES STELLAIRES",
        .ground = {91, 83, 76, 255},
        .wall = {49, 48, 52, 255},
        .unlocked = true
    };

    regions[1] = (Region){
        .name = "JUNGLE TOXIQUE",
        .ground = {48, 91, 66, 255},
        .wall = {24, 53, 43, 255},
        .unlocked = false
    };

    regions[2] = (Region){
        .name = "SANCTUAIRE GLACIAL",
        .ground = {150, 185, 205, 255},
        .wall = {70, 105, 140, 255},
        .unlocked = false
    };

    /*                                   x   y   PV  atq  boss   nom */
    regions[0].enemies[0] = MakeEnemy(9,  3,  48,  7,  false, "Drone hostile");
    regions[0].enemies[1] = MakeEnemy(11, 8,  56,  8,  false, "Robot sentinelle");
    regions[0].enemies[2] = MakeEnemy(16, 7,  145, 13, true,  "Gardien mecanique");

    regions[1].enemies[0] = MakeEnemy(7,  7,  55,  8,  false, "Creature vegetale");
    regions[1].enemies[1] = MakeEnemy(17, 7,  62,  9,  false, "Plante mutante");
    regions[1].enemies[2] = MakeEnemy(10, 3,  175, 15, true,  "Coeur de la jungle");

    regions[2].enemies[0] = MakeEnemy(3,  7,  65,  9,  false, "Golem de glace");
    regions[2].enemies[1] = MakeEnemy(16, 7,  75,  10, false, "Sentinelle gelee");
    regions[2].enemies[2] = MakeEnemy(10, 4,  220, 18, true,  "Gardien du portail");

    /* Chaque ennemi memorise sa case de depart (zone de patrouille). */
    for (int r = 0; r < 3; r++) {
        for (int e = 0; e < ENEMY_COUNT; e++) {
            regions[r].enemies[e].homeX = regions[r].enemies[e].x;
            regions[r].enemies[e].homeY = regions[r].enemies[e].y;
        }
        ResetEnemyPositions(r);
    }

    /* Objets visibles sur la carte : ils disparaissent apres ramassage. */
    regions[0].pickups[0] = (Pickup){3, 4, PICKUP_MEDKIT, false};
    regions[0].pickups[1] = (Pickup){7, 12, PICKUP_PLASMA, false};
    regions[0].pickups[2] = (Pickup){16, 2, PICKUP_BOMB, false};
    regions[0].pickups[3] = (Pickup){16, 11, PICKUP_SHIELD, false};
    regions[1].pickups[0] = (Pickup){3, 12, PICKUP_MEDKIT, false};
    regions[1].pickups[1] = (Pickup){8, 8, PICKUP_PLASMA, false};
    regions[1].pickups[2] = (Pickup){11, 6, PICKUP_BOMB, false};
    regions[1].pickups[3] = (Pickup){17, 11, PICKUP_SHIELD, false};
    regions[2].pickups[0] = (Pickup){2, 7, PICKUP_MEDKIT, false};
    regions[2].pickups[1] = (Pickup){9, 7, PICKUP_PLASMA, false};
    regions[2].pickups[2] = (Pickup){15, 6, PICKUP_BOMB, false};
    regions[2].pickups[3] = (Pickup){6, 4, PICKUP_SHIELD, false};
}

static void NewGame(void)
{
    player = (Player){7, 10, 100, 100, 12, 2, 0, 1, 2, 1, 1};
    InitializeRegions();
    currentRegion = 0;
    currentEnemy = -1;
    loadedWasCombat = false;
    loadedWasVictory = false;
    loadedCombatEnemy = -1;
    screen = WORLD_MAP;
    Say("Nouvelle mission : retrouve les trois fragments.");
}

static void SaveGame(void)
{
    FILE *file = fopen("savegame.dat", "wb");
    if (file == NULL) {
        Say("Impossible de sauvegarder la partie.");
        return;
    }

    const unsigned int saveMagic = 0x4C445247; /* "LDRG" */
    bool wasCombat = (screen == COMBAT);
    bool wasVictory = (screen == VICTORY_SCREEN);
    fwrite(&saveMagic, sizeof(saveMagic), 1, file);
    fwrite(&player, sizeof(Player), 1, file);
    fwrite(&currentRegion, sizeof(int), 1, file);
    fwrite(&wasCombat, sizeof(bool), 1, file);
    fwrite(&wasVictory, sizeof(bool), 1, file);
    fwrite(&currentEnemy, sizeof(int), 1, file);
    for (int r = 0; r < 3; r++)
        for (int p = 0; p < 4; p++)
            fwrite(&regions[r].pickups[p].collected, sizeof(bool), 1, file);

    for (int r = 0; r < 3; r++) {
        fwrite(&regions[r].unlocked, sizeof(bool), 1, file);
        fwrite(&regions[r].fragmentCollected, sizeof(bool), 1, file);
        fwrite(&regions[r].bossDefeated, sizeof(bool), 1, file);

        for (int e = 0; e < ENEMY_COUNT; e++) {
            fwrite(&regions[r].enemies[e].hp, sizeof(int), 1, file);
            fwrite(&regions[r].enemies[e].defeated, sizeof(bool), 1, file);
        }
    }

    fclose(file);
    Say("Partie sauvegardee.");
}

static bool LoadGame(void)
{
    FILE *file = fopen("savegame.dat", "rb");
    if (file == NULL) return false;

    InitializeRegions();

    unsigned int saveMagic = 0;
    bool ok = fread(&saveMagic, sizeof(saveMagic), 1, file) == 1;
    if (!ok || saveMagic != 0x4C445247) {
        fclose(file);
        return false;
    }
    ok = fread(&player, sizeof(Player), 1, file) == 1;
    ok = ok && fread(&currentRegion, sizeof(int), 1, file) == 1;
    ok = ok && fread(&loadedWasCombat, sizeof(bool), 1, file) == 1;
    ok = ok && fread(&loadedWasVictory, sizeof(bool), 1, file) == 1;
    ok = ok && fread(&loadedCombatEnemy, sizeof(int), 1, file) == 1;
    for (int r = 0; r < 3; r++)
        for (int p = 0; p < 4; p++)
            ok = ok && fread(&regions[r].pickups[p].collected, sizeof(bool), 1, file) == 1;

    for (int r = 0; r < 3; r++) {
        ok = ok && fread(&regions[r].unlocked, sizeof(bool), 1, file) == 1;
        ok = ok && fread(&regions[r].fragmentCollected, sizeof(bool), 1, file) == 1;
        ok = ok && fread(&regions[r].bossDefeated, sizeof(bool), 1, file) == 1;

        for (int e = 0; e < ENEMY_COUNT; e++) {
            ok = ok && fread(&regions[r].enemies[e].hp, sizeof(int), 1, file) == 1;
            ok = ok && fread(&regions[r].enemies[e].defeated, sizeof(bool), 1, file) == 1;
        }
    }

    fclose(file);
    return ok && currentRegion >= 0 && currentRegion < 3;
}

/* ---------------- CASES, COLLISIONS ET MONSTRES ---------------- */

/* Case bloquee ? (hors carte = bloque) */
static bool IsWall(int x, int y)
{
    if (x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) return true;
    return zoneMaps[currentRegion][y][x] == '#';
}

/* Flaque toxique ? (accessible, mais dangereuse) */
static bool IsToxic(int x, int y)
{
    if (x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) return false;
    return zoneMaps[currentRegion][y][x] == '~';
}

/* Le gardien reste protege tant que les deux monstres ne sont pas vaincus. */
static bool BossIsLocked(int region)
{
    return !regions[region].enemies[0].defeated ||
           !regions[region].enemies[1].defeated;
}

static bool EnemyAtTile(int x, int y, int ignore)
{
    for (int i = 0; i < ENEMY_COUNT; i++) {
        if (i == ignore) continue;
        Enemy *e = &regions[currentRegion].enemies[i];
        if (!e->defeated && e->x == x && e->y == y) return true;
    }
    return false;
}

/* Remet toute une zone a zero (monstres, gardien, fragment). */
static void ResetZoneProgress(int region)
{
    for (int i = 0; i < ENEMY_COUNT; i++) {
        regions[region].enemies[i].hp = regions[region].enemies[i].maxHp;
        regions[region].enemies[i].defeated = false;
    }
    regions[region].bossDefeated = false;
    regions[region].fragmentCollected = false;
    ResetEnemyPositions(region);
}

/* Place l'astronaute au depart d'une zone et lance l'exploration. */
static void StartRegion(int region)
{
    currentRegion = region;
    player.x = zoneStart[region][0];
    player.y = zoneStart[region][1];
    ResetEnemyPositions(region);
    explorationGrace = 2.0f;
    activeEnemyCount = 0;
    activeEnemies[0] = activeEnemies[1] = -1;
    currentEnemy = -1;
    screen = EXPLORATION;
}

/* Verifie au demarrage que les positions de depart sont sur des cases libres. */
static void CheckMapsAtStartup(void)
{
    int saved = currentRegion;
    for (int r = 0; r < 3; r++) {
        currentRegion = r;
        if (IsWall(zoneStart[r][0], zoneStart[r][1]))
            TraceLog(LOG_WARNING, "MAP: zone %d : depart sur un obstacle", r + 1);
        for (int e = 0; e < ENEMY_COUNT; e++) {
            Enemy *en = &regions[r].enemies[e];
            if (IsWall(en->x, en->y) || IsToxic(en->x, en->y))
                TraceLog(LOG_WARNING, "MAP: zone %d : ennemi %d sur une case interdite", r + 1, e);
        }
        for (int p = 0; p < 4; p++) {
            Pickup *pk = &regions[r].pickups[p];
            if (IsWall(pk->x, pk->y))
                TraceLog(LOG_WARNING, "MAP: zone %d : objet %d sur un obstacle", r + 1, p);
        }
    }
    currentRegion = saved;
}

static void StartCombat(int index)
{
    currentEnemy = index;
    activeEnemyCount = 1;
    activeEnemies[0] = index;
    activeEnemies[1] = -1;
    selectedTarget = 0;

    /* Un autre monstre peut s'approcher pendant le combat et rejoindre l'arene. */
    approachingEnemy = -1;
    approachingEnemyX = 930.0f;
    approachingEnemyTimer = 0.0f;
    if (index < 2) {
        int other = (index == 0) ? 1 : 0;
        if (!regions[currentRegion].enemies[other].defeated)
            approachingEnemy = other;
    }

    screen = COMBAT;
    playerShake = enemyShake = 0.0f;
    playerIsDefending = false;
    playerProjectileActive = false;
    playerCharging = false;
    playerChargeTimer = 0.0f;
    playerAttackCooldown = 0.0f;
    defenseTimer = 0.0f;
    playerProjectileX = 335.0f;
    astronautArenaX = 285.0f;
    astronautArenaY = 355.0f;
    bossSpecialTimer = 0.0f;
    bossSpecialActive = false;
    for (int i = 0; i < 2; i++) {
        enemyShotActive[i] = false;
        enemyIsCharging[i] = false;
        enemyCharge[i] = 0.0f;
        enemyCooldown[i] = 1.0f + i * 0.8f;
    }
    snprintf(fightActionText, sizeof(fightActionText),
             "Le combat commence ! Deplace-toi pour esquiver.");
    Say("Un ennemi t'affronte. Un autre peut te rejoindre.");
}

/* Cherche le premier pas d'un chemin (le plus court) de (sx,sy) vers (tx,ty).
   Le chemin evite les murs et les flaques toxiques. Retourne false si aucun chemin. */
static bool NextStepToward(int sx, int sy, int tx, int ty, int *outDx, int *outDy)
{
    if (sx == tx && sy == ty) return false;

    int prev[MAP_H][MAP_W];
    int queue[MAP_W * MAP_H];
    int head = 0, tail = 0;
    const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
            prev[y][x] = -1;

    int startIndex = sy * MAP_W + sx;
    prev[sy][sx] = startIndex;
    queue[tail++] = startIndex;

    while (head < tail) {
        int cur = queue[head++];
        int cx = cur % MAP_W;
        int cy = cur / MAP_W;
        if (cx == tx && cy == ty) break;

        for (int d = 0; d < 4; d++) {
            int nx = cx + dirs[d][0];
            int ny = cy + dirs[d][1];
            if (IsWall(nx, ny)) continue;
            if (IsToxic(nx, ny) && !(nx == tx && ny == ty)) continue;
            if (prev[ny][nx] != -1) continue;
            prev[ny][nx] = cur;
            queue[tail++] = ny * MAP_W + nx;
        }
    }

    if (prev[ty][tx] == -1) return false;

    /* On remonte le chemin jusqu'au premier pas apres la case de depart. */
    int cur = ty * MAP_W + tx;
    while (prev[cur / MAP_W][cur % MAP_W] != startIndex)
        cur = prev[cur / MAP_W][cur % MAP_W];

    *outDx = (cur % MAP_W) - sx;
    *outDy = (cur / MAP_W) - sy;
    return true;
}

static void UpdateEnemiesExploration(float dt)
{
    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
    Region *region = &regions[currentRegion];
    bool locked = BossIsLocked(currentRegion);

    if (explorationGrace > 0.0f) explorationGrace -= dt;

    for (int i = 0; i < ENEMY_COUNT; i++) {
        Enemy *e = &region->enemies[i];
        if (e->defeated) continue;

        bool bossLocked = e->boss && locked;

        /* Deplacement fluide de l'image vers la case logique. */
        float targetX = (float)(e->x * TILE);
        float targetY = (float)(e->y * TILE);
        float step = 170.0f * dt;
        if (e->drawX < targetX) { e->drawX += step; if (e->drawX > targetX) e->drawX = targetX; }
        else if (e->drawX > targetX) { e->drawX -= step; if (e->drawX < targetX) e->drawX = targetX; }
        if (e->drawY < targetY) { e->drawY += step; if (e->drawY > targetY) e->drawY = targetY; }
        else if (e->drawY > targetY) { e->drawY -= step; if (e->drawY < targetY) e->drawY = targetY; }

        /* Deja sur la case de l'astronaute : le combat commence. */
        if (!bossLocked && explorationGrace <= 0.0f &&
            e->x == player.x && e->y == player.y) {
            StartCombat(i);
            return;
        }

        e->moveTimer -= dt;
        if (e->moveTimer > 0.0f) continue;

        int dist = abs(player.x - e->x) + abs(player.y - e->y);
        int dx = 0, dy = 0;
        bool wantsMove = false;

        e->alerted = (!bossLocked && explorationGrace <= 0.0f && dist <= CHASE_RANGE);

        if (e->alerted) {
            /* Poursuite : on suit le plus court chemin vers l'astronaute. */
            wantsMove = NextStepToward(e->x, e->y, player.x, player.y, &dx, &dy);
            e->moveTimer = e->boss ? 0.42f : 0.32f;
        } else {
            /* Patrouille : petit pas au hasard, sans trop s'eloigner de la case de depart. */
            e->moveTimer = 0.5f + (float)GetRandomValue(0, 60) / 100.0f;
            if (GetRandomValue(0, 99) < 65) {
                int d = GetRandomValue(0, 3);
                dx = dirs[d][0];
                dy = dirs[d][1];
                int radius = e->boss ? 2 : 3;
                wantsMove = abs(e->x + dx - e->homeX) <= radius &&
                            abs(e->y + dy - e->homeY) <= radius;
            }
        }

        if (!wantsMove) continue;

        int nx = e->x + dx;
        int ny = e->y + dy;
        bool onPlayer = (nx == player.x && ny == player.y);

        if (IsWall(nx, ny)) continue;
        if (IsToxic(nx, ny) && !onPlayer) continue;
        if (EnemyAtTile(nx, ny, i)) continue;
        if (onPlayer && (bossLocked || explorationGrace > 0.0f)) continue;

        e->x = nx;
        e->y = ny;

        if (onPlayer) {
            StartCombat(i);
            return;
        }
    }
}

static void CheckEncounter(void)
{
    for (int i = 0; i < ENEMY_COUNT; i++) {
        Enemy *enemy = &regions[currentRegion].enemies[i];
        if (!enemy->defeated && player.x == enemy->x && player.y == enemy->y) {
            if (i == 2 && BossIsLocked(currentRegion)) {
                Say("Le gardien reste protege : vaincs d'abord les deux monstres.");
                return;
            }
            StartCombat(i);
            return;
        }
    }
}

static void CollectPickup(void)
{
    for (int i = 0; i < 4; i++) {
        Pickup *p = &regions[currentRegion].pickups[i];
        if (!p->collected && player.x == p->x && player.y == p->y) {
            p->collected = true;
            switch (p->type) {
                case PICKUP_MEDKIT: player.medkits++; Say("Trousse de soin ramassee !"); break;
                case PICKUP_PLASMA: player.plasmaCharges++; Say("Batterie plasma ramassee !"); break;
                case PICKUP_BOMB: player.bombCharges++; Say("Bombe d'energie ramassee !"); break;
                case PICKUP_SHIELD: player.shieldCharges++; Say("Cellule de bouclier ramassee !"); break;
            }
            return;
        }
    }
}

/* ---------------- DEFAITE ---------------- */

static const char *defeatMessages[4] = {
    "Meme les astronautes ont le droit de faire une sieste.",
    "Les monstres gagnent cette manche, pas la guerre !",
    "Ton scaphandre a juste besoin d'un coup de peinture.",
    "Mission echouee avec style. La Terre t'attend toujours !"
};

static const Rectangle defeatRetryBtn = {190, 380, 620, 56};
static const Rectangle defeatMenuBtn = {190, 455, 620, 56};

/* L'astronaute est mort : toute la zone est reinitialisee, puis ecran de defaite. */
static void TriggerDefeat(void)
{
    ResetZoneProgress(currentRegion);

    player.hp = player.maxHp;
    player.x = zoneStart[currentRegion][0];
    player.y = zoneStart[currentRegion][1];

    activeEnemyCount = 0;
    activeEnemies[0] = activeEnemies[1] = -1;
    currentEnemy = -1;
    approachingEnemy = -1;
    playerProjectileActive = false;
    playerCharging = false;
    playerIsDefending = false;
    bossSpecialActive = false;
    for (int i = 0; i < 2; i++) {
        enemyShotActive[i] = false;
        enemyIsCharging[i] = false;
    }

    defeatChoice = 0;
    defeatMsgIndex = GetRandomValue(0, 3);
    screen = DEFEAT_SCREEN;
    SaveGame();
}

static void MovePlayer(int dx, int dy)
{
    int nextX = player.x + dx;
    int nextY = player.y + dy;

    if (IsWall(nextX, nextY)) return;

    /* Le gardien protege ne peut pas etre approche tant que les monstres vivent. */
    Enemy *boss = &regions[currentRegion].enemies[2];
    if (!boss->defeated && boss->x == nextX && boss->y == nextY &&
        BossIsLocked(currentRegion)) {
        Say("Le gardien reste protege : vaincs d'abord les deux monstres.");
        return;
    }

    player.x = nextX;
    player.y = nextY;
    CollectPickup();

    if (IsToxic(nextX, nextY)) {
        player.hp -= 4;
        Say("Flaque toxique ! -4 PV.");
        if (player.hp <= 0) {
            player.hp = 0;
            TriggerDefeat();
            return;
        }
    }

    CheckEncounter();
}

static void Victory(void)
{
    /* Confirmer les ennemis vaincus pendant cette rencontre. */
    for (int i = 0; i < activeEnemyCount; i++) {
        int idx = activeEnemies[i];
        if (idx >= 0 && regions[currentRegion].enemies[idx].hp <= 0) {
            regions[currentRegion].enemies[idx].hp = 0;
            regions[currentRegion].enemies[idx].defeated = true;
        }
    }

    /* La zone n'est terminee que lorsque les 3 ennemis, gardien compris, sont vaincus. */
    bool wholeRegionComplete = true;
    for (int i = 0; i < ENEMY_COUNT; i++) {
        if (!regions[currentRegion].enemies[i].defeated)
            wholeRegionComplete = false;
    }

    playerProjectileActive = false;
    playerCharging = false;
    approachingEnemy = -1;
    activeEnemyCount = 0;
    activeEnemies[0] = activeEnemies[1] = -1;
    currentEnemy = -1;

    if (wholeRegionComplete) {
        victoryWasBoss = true;
        regions[currentRegion].bossDefeated = true;
        regions[currentRegion].fragmentCollected = true;

        if (currentRegion < 2) {
            regions[currentRegion + 1].unlocked = true;
            snprintf(fightActionText, sizeof(fightActionText),
                     "ZONE TERMINEE ! FRAGMENT %d/3 RECUPERE.",
                     currentRegion + 1);
        } else {
            snprintf(fightActionText, sizeof(fightActionText),
                     "ZONE TERMINEE ! LE PORTAIL EST RECONSTRUIT.");
        }

        screen = VICTORY_SCREEN;
        SaveGame();
        return;
    }

    /* Un monstre ordinaire vaincu ne declenche pas l'ecran BRAVO. */
    player.xp += 25;
    if (player.xp >= player.level * 50) {
        player.xp -= player.level * 50;
        player.level++;
        player.maxHp += 10;
        player.hp = player.maxHp;
        player.attack += 2;
        Say("Niveau superieur ! Tes caracteristiques augmentent.");
    } else {
        Say("Monstre vaincu ! Continue a explorer la zone.");
    }

    /* Les monstres survivants retournent a leur poste, avec un court delai de grace. */
    ResetEnemyPositions(currentRegion);
    explorationGrace = 2.5f;

    screen = EXPLORATION;
    SaveGame();
}

static void UpdateCombatAnimation(void)
{
    if (activeEnemyCount <= 0) return;
    float dt = GetFrameTime();
    if (playerShake > 0.0f) playerShake -= dt;
    if (enemyShake > 0.0f) enemyShake -= dt;
    if (playerAttackCooldown > 0.0f) playerAttackCooldown -= dt;
    if (defenseTimer > 0.0f) defenseTimer -= dt;
    if (bossSpecialTimer > 0.0f) bossSpecialTimer -= dt;
    if (bossSpecialActive) {
        bossSpecialDuration -= dt;
        if (bossSpecialDuration <= 0.0f) bossSpecialActive = false;
    }

    if (IsKeyPressed(KEY_ESCAPE)) {
        SaveGame();
        screen = MENU;
        Say("Partie sauvegardee. Choisis CONTINUER pour reprendre.");
        return;
    }

    /* Deplacement libre dans l'arene pour eviter les tirs. */
    float moveSpeed = 260.0f * dt;
    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_Q) || IsKeyDown(KEY_A)) astronautArenaX -= moveSpeed;
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) astronautArenaX += moveSpeed;
    if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_Z) || IsKeyDown(KEY_W)) astronautArenaY -= moveSpeed;
    if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) astronautArenaY += moveSpeed;
    if (astronautArenaX < 80) astronautArenaX = 80;
    if (astronautArenaX > 430) astronautArenaX = 430;
    if (astronautArenaY < 220) astronautArenaY = 220;
    if (astronautArenaY > 455) astronautArenaY = 455;

    if (IsKeyPressed(KEY_TAB) && activeEnemyCount > 1) {
        for (int tries = 0; tries < activeEnemyCount; tries++) {
            selectedTarget = (selectedTarget + 1) % activeEnemyCount;
            int idx = activeEnemies[selectedTarget];
            if (idx >= 0 && !regions[currentRegion].enemies[idx].defeated) break;
        }
        currentEnemy = activeEnemies[selectedTarget];
        snprintf(fightActionText, sizeof(fightActionText), "Cible selectionnee : %s.",
                 regions[currentRegion].enemies[currentEnemy].name);
    }

    /* Le second monstre avance visiblement vers l'astronaute. */
    if (approachingEnemy >= 0 &&
        !regions[currentRegion].enemies[approachingEnemy].defeated) {
        approachingEnemyTimer += dt;
        approachingEnemyX -= 75.0f * dt;
        if (approachingEnemyX <= 760.0f && activeEnemyCount < 2) {
            activeEnemies[1] = approachingEnemy;
            activeEnemyCount = 2;
            enemyCooldown[1] = 0.7f;
            enemyShotActive[1] = false;
            enemyIsCharging[1] = false;
            selectedTarget = 0;
            currentEnemy = activeEnemies[0];
            snprintf(fightActionText, sizeof(fightActionText),
                     "%s t'a rejoint ! Deuxieme adversaire dans l'arene.",
                     regions[currentRegion].enemies[approachingEnemy].name);
            approachingEnemy = -1;
        }
    }

    if (IsKeyPressed(KEY_F) && player.shieldCharges > 0) {
        player.shieldCharges--;
        playerIsDefending = true;
        defenseTimer = 2.0f;
        Say("Bouclier active : les degats sont reduits pendant 2 secondes.");
    }

    if (IsKeyPressed(KEY_H) && player.medkits > 0 && player.hp < player.maxHp) {
        player.medkits--;
        player.hp += 30;
        if (player.hp > player.maxHp) player.hp = player.maxHp;
        snprintf(fightActionText, sizeof(fightActionText), "Trousse utilisee : +30 PV.");
    }

    if (!playerCharging && !playerProjectileActive && playerAttackCooldown <= 0.0f) {
        AttackType type = ATTACK_LASER;
        bool attackPressed = false;
        if (IsKeyPressed(KEY_SPACE)) { type = ATTACK_LASER; attackPressed = true; }
        else if (IsKeyPressed(KEY_ONE) && player.plasmaCharges > 0) {
            type = ATTACK_PLASMA; attackPressed = true; player.plasmaCharges--;
        }
        else if (IsKeyPressed(KEY_TWO)) { type = ATTACK_ELECTRIC; attackPressed = true; }
        else if (IsKeyPressed(KEY_THREE) && player.bombCharges > 0) {
            type = ATTACK_BOMB; attackPressed = true; player.bombCharges--;
        }

        if (attackPressed) {
            int target = activeEnemies[selectedTarget];
            if (target >= 0 && !regions[currentRegion].enemies[target].defeated) {
                selectedAttack = type;
                playerCharging = true;
                playerChargeTimer = 0.0f;
                playerAttackCooldown = type == ATTACK_LASER ? 0.65f : 1.0f;
                playerProjectileDamage = player.attack;
                if (type == ATTACK_PLASMA) playerProjectileDamage += 15;
                if (type == ATTACK_ELECTRIC) playerProjectileDamage += 7;
                if (type == ATTACK_BOMB) playerProjectileDamage += 24;
                playerProjectileColor = type == ATTACK_BOMB ? ORANGE :
                    type == ATTACK_ELECTRIC ? SKYBLUE :
                    type == ATTACK_PLASMA ? BLUE : SKYBLUE;
                snprintf(fightActionText, sizeof(fightActionText),
                         "Attaque lancee vers %s.", regions[currentRegion].enemies[target].name);
            }
        }
    }

    if (playerCharging) {
        playerChargeTimer += dt;
        float needed = selectedAttack == ATTACK_LASER ? 0.12f :
                       selectedAttack == ATTACK_PLASMA ? 0.45f :
                       selectedAttack == ATTACK_ELECTRIC ? 0.32f : 0.65f;
        if (playerChargeTimer >= needed) {
            playerCharging = false;
            playerProjectileActive = true;
            playerProjectileX = astronautArenaX + 45.0f;
        }
    }

    if (playerProjectileActive) {
        playerProjectileX += 650.0f * dt;
        if (playerProjectileX >= 650.0f) {
            int idx = activeEnemies[selectedTarget];
            if (idx >= 0 && !regions[currentRegion].enemies[idx].defeated) {
                Enemy *target = &regions[currentRegion].enemies[idx];
                int damage = playerProjectileDamage;
                /* Le boss mecanique possede une armure qui reduit les tirs simples. */
                if (target->boss && currentRegion == 0 && selectedAttack == ATTACK_LASER)
                    damage = (damage * 2) / 3;
                target->hp -= damage;
                if (target->hp < 0) target->hp = 0;
                enemyShake = 0.3f;
                snprintf(fightActionText, sizeof(fightActionText),
                         "%s perd %d PV.", target->name, damage);
                if (target->hp == 0) {
                    target->defeated = true;
                    bool remaining = false;
                    for (int i = 0; i < activeEnemyCount; i++) {
                        int other = activeEnemies[i];
                        if (other >= 0 && !regions[currentRegion].enemies[other].defeated)
                            remaining = true;
                    }
                    if (!remaining) { Victory(); return; }
                    for (int i = 0; i < activeEnemyCount; i++) {
                        int other = activeEnemies[i];
                        if (other >= 0 && !regions[currentRegion].enemies[other].defeated) {
                            selectedTarget = i; currentEnemy = other; break;
                        }
                    }
                }
            }
            playerProjectileActive = false;
        }
    }

    /* Chaque ennemi actif dispose de sa propre charge, minuterie et projectile. */
    for (int i = 0; i < activeEnemyCount; i++) {
        int idx = activeEnemies[i];
        if (idx < 0) continue;
        Enemy *enemy = &regions[currentRegion].enemies[idx];
        if (enemy->defeated) continue;

        if (enemyCooldown[i] > 0.0f) enemyCooldown[i] -= dt;
        if (!enemyIsCharging[i] && !enemyShotActive[i] && enemyCooldown[i] <= 0.0f) {
            enemyIsCharging[i] = true;
            enemyCharge[i] = 0.0f;
            enemyCooldown[i] = enemy->boss ? 2.3f : 2.8f + i * 0.35f;
            snprintf(fightActionText, sizeof(fightActionText),
                     "%s prepare une attaque !", enemy->name);
        }
        if (enemyIsCharging[i]) {
            enemyCharge[i] += dt;
            if (enemyCharge[i] >= (enemy->boss ? 0.85f : 0.62f)) {
                enemyIsCharging[i] = false;
                enemyShotActive[i] = true;
                enemyShotX[i] = 665.0f;
                enemyShotY[i] = astronautArenaY;
                enemyShotDamage[i] = enemy->attack;
                if (enemy->boss && currentRegion == 1) enemyShotDamage[i] += 3;
                if (enemy->boss && currentRegion == 2) enemyShotDamage[i] += 5;
            }
        }
        if (enemyShotActive[i]) {
            enemyShotX[i] -= 500.0f * dt;
            if (enemyShotX[i] <= astronautArenaX + 35.0f) {
                if (fabsf(enemyShotY[i] - astronautArenaY) < 48.0f) {
                    int damage = enemyShotDamage[i];
                    if (playerIsDefending && defenseTimer > 0.0f) damage = (damage + 1) / 2;
                    player.hp -= damage;
                    if (player.hp < 0) player.hp = 0;
                    playerShake = 0.35f;
                    snprintf(fightActionText, sizeof(fightActionText),
                             "Projectile touche ! -%d PV.", damage);
                    if (player.hp <= 0) {
                        TriggerDefeat();
                        return;
                    }
                }
                enemyShotActive[i] = false;
            }
        }

        /* Capacites distinctes des boss : telegraphie puis zone dangereuse. */
        if (enemy->boss && bossSpecialTimer <= 0.0f && !bossSpecialActive) {
            bossSpecialActive = true;
            bossSpecialDuration = 0.75f;
            bossSpecialTimer = 5.0f;
            snprintf(fightActionText, sizeof(fightActionText),
                     currentRegion == 0 ? "BOSS : rayon laser charge !" :
                     currentRegion == 1 ? "BOSS : des racines toxiques surgissent !" :
                                          "BOSS : onde de givre de zone !");
        }
    }

    if (bossSpecialActive && astronautArenaY > 300 && astronautArenaY < 410) {
        /* L'attaque de zone laisse une fenetre pour se deplacer hors de la zone centrale. */
        if (bossSpecialDuration < 0.18f) {
            player.hp -= currentRegion == 1 ? 9 : 12;
            if (player.hp < 0) player.hp = 0;
            bossSpecialActive = false;
            if (player.hp <= 0) {
                TriggerDefeat();
                return;
            }
        }
    }
}

/* ---------------- AFFICHAGE DU JEU ---------------- */

static void DrawMenu(void)
{
    ClearBackground((Color){10, 16, 30, 255});
    DrawStars(0.12f);
    DrawText("THE LOST DUNGEON", 245, 125, 48, RAYWHITE);
    DrawText("Une mission pour retrouver la Terre", 300, 190, 22, SKYBLUE);

    const char *items[3] = {"NOUVELLE PARTIE", "CONTINUER", "QUITTER"};

    for (int i = 0; i < 3; i++) {
        if (i == menuChoice) DrawText(">", 365, 320 + i * 65, 32, GOLD);
        DrawText(items[i], 405, 325 + i * 65, 28,
                 i == menuChoice ? GOLD : LIGHTGRAY);
    }

    DrawText(message, 300, 535, 18, GOLD);
    DrawText("Fleches : choisir     ENTREE : valider", 300, 570, 18, GRAY);
}

static void DrawWorldMap(void)
{
    ClearBackground((Color){13, 20, 35, 255});
    DrawText("CARTE DE LA PLANETE", 35, 22, 28, RAYWHITE);

    const char *names[3] = {
        "1. RUINES STELLAIRES", "2. JUNGLE TOXIQUE", "3. SANCTUAIRE GLACIAL"
    };

    const char *descriptions[3] = {
        "Lieu du crash", "Vegetation hostile", "Sanctuaire final"
    };

    for (int i = 0; i < 3; i++) {
        int x = 100 + i * 285;
        Color panel = regions[i].unlocked ?
            (Color){35, 65, 75, 255} : (Color){35, 38, 48, 255};

        DrawRectangleRounded((Rectangle){(float)x, 190, 250, 260}, 0.08f, 8, panel);
        DrawRectangleLinesEx((Rectangle){(float)x, 190, 250, 260},
                             3, i == mapChoice ? GOLD : DARKGRAY);
        DrawText(names[i], x + 12, 205, 18, regions[i].unlocked ? RAYWHITE : GRAY);
        DrawText(descriptions[i], x + 15, 232, 16, LIGHTGRAY);

        /* Apercu du decor de la zone (assombri si elle est verrouillee). */
        Rectangle thumb = {(float)(x + 15), 260, 220, 154};
        if (zoneTex[i].id != 0) {
            Rectangle src = {0, 0, (float)zoneTex[i].width, (float)zoneTex[i].height};
            Color tint = regions[i].unlocked ? WHITE : (Color){70, 70, 70, 255};
            DrawTexturePro(zoneTex[i], src, thumb, (Vector2){0, 0}, 0.0f, tint);
        } else {
            DrawRectangleRec(thumb, regions[i].unlocked ? regions[i].ground : DARKGRAY);
        }
        DrawRectangleLinesEx(thumb, 2, Fade(RAYWHITE, 0.5f));

        if (regions[i].fragmentCollected) {
            DrawText("FRAGMENT OBTENU", x + 15, 422, 17, GOLD);
        } else {
            DrawText(regions[i].unlocked ? "ACCESSIBLE" : "VERROUILLEE",
                     x + 15, 422, 17, regions[i].unlocked ? GREEN : GRAY);
        }
    }

    DrawText("GAUCHE/DROITE : choisir une region", 290, 510, 19, LIGHTGRAY);
    DrawText("ENTREE : entrer     ECHAP : menu", 310, 545, 19, LIGHTGRAY);
    DrawText(TextFormat("PV %d/%d   ATQ %d   TROUSSES %d",
             player.hp, player.maxHp, player.attack, player.medkits),
             310, 610, 20, SKYBLUE);
    DrawText(message, 310, 650, 17, GOLD);
}

/* Decor de la zone : l'image PNG, ou des cases de couleur si l'image est absente. */
static void DrawZoneBackground(void)
{
    Texture2D tex = zoneTex[currentRegion];

    if (tex.id != 0) {
        Rectangle src = {0, 0, (float)tex.width, (float)tex.height};
        Rectangle dest = {(float)MAP_X, (float)MAP_Y, (float)(MAP_W * TILE), (float)(MAP_H * TILE)};
        DrawTexturePro(tex, src, dest, (Vector2){0, 0}, 0.0f, WHITE);
        return;
    }

    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            Rectangle tile = {
                (float)(MAP_X + x * TILE), (float)(MAP_Y + y * TILE),
                (float)TILE, (float)TILE
            };
            Color c = regions[currentRegion].ground;
            if (IsWall(x, y)) c = regions[currentRegion].wall;
            else if (IsToxic(x, y)) c = (Color){70, 200, 60, 255};
            DrawRectangleRec(tile, c);
            DrawRectangleLinesEx(tile, 1, (Color){20, 25, 30, 100});
        }
    }
}

static void DrawExploration(void)
{
    ClearBackground((Color){12, 17, 27, 255});

    DrawText(regions[currentRegion].name, 35, 20, 26, RAYWHITE);
    DrawText(TextFormat("PV %d/%d   ATQ %d   NIVEAU %d   XP %d",
             player.hp, player.maxHp, player.attack, player.level, player.xp),
             600, 25, 17, SKYBLUE);

    DrawZoneBackground();

    /* Les flaques toxiques pulsent legerement par-dessus le decor. */
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            Rectangle tile = {
                (float)(MAP_X + x * TILE), (float)(MAP_Y + y * TILE),
                (float)TILE, (float)TILE
            };
            if (IsToxic(x, y) && zoneTex[currentRegion].id != 0)
                DrawRectangleRec(tile, Fade(LIME, 0.12f + 0.08f * sinf((float)GetTime() * 3.0f)));

            if (showCollision) {
                if (IsWall(x, y)) DrawRectangleRec(tile, Fade(RED, 0.35f));
                else if (IsToxic(x, y)) DrawRectangleRec(tile, Fade(LIME, 0.45f));
                DrawRectangleLinesEx(tile, 1, Fade(BLACK, 0.45f));
            }
        }
    }

    /* Objets a ramasser, avec leur nom. */
    for (int i = 0; i < 4; i++) {
        Pickup p = regions[currentRegion].pickups[i];
        if (!p.collected) {
            Color c = p.type == PICKUP_MEDKIT ? GREEN :
                      p.type == PICKUP_PLASMA ? SKYBLUE :
                      p.type == PICKUP_BOMB ? ORANGE : PURPLE;
            const char *label = p.type == PICKUP_MEDKIT ? "SOIN" :
                                p.type == PICKUP_PLASMA ? "PLASMA" :
                                p.type == PICKUP_BOMB ? "BOMBE" : "BOUCLIER";
            int px = MAP_X + p.x * TILE;
            int py = MAP_Y + p.y * TILE;
            int cx = px + TILE / 2;
            float pulse = 10.0f + 2.0f * sinf((float)GetTime() * 4.0f + (float)i);

            DrawCircle(cx, py + 22, pulse, Fade(c, 0.95f));
            DrawCircleLines(cx, py + 22, pulse, RAYWHITE);

            int tw = MeasureText(label, 10);
            DrawRectangle(cx - tw / 2 - 3, py - 6, tw + 6, 14, Fade(BLACK, 0.75f));
            DrawText(label, cx - tw / 2, py - 4, 10, WHITE);
        }
    }

    /* Monstres : positions fluides, point d'exclamation quand ils poursuivent. */
    for (int i = 0; i < ENEMY_COUNT; i++) {
        Enemy *enemy = &regions[currentRegion].enemies[i];
        if (enemy->defeated) continue;

        float size = enemy->boss ? 42.0f : 34.0f;
        float offset = (TILE - size) / 2.0f;
        Rectangle destination = {
            (float)MAP_X + enemy->drawX + offset,
            (float)MAP_Y + enemy->drawY + offset,
            size, size
        };

        DrawSprite(enemy->boss ? bosses[currentRegion] : monsters[currentRegion],
                   destination, enemy->boss ? RED : ORANGE);

        if (enemy->alerted)
            DrawText("!", (int)(destination.x + size / 2) - 3, (int)destination.y - 18, 22, RED);
    }

    DrawSprite(astronaut, (Rectangle){
        (float)(MAP_X + player.x * TILE + 2),
        (float)(MAP_Y + player.y * TILE + 2), 36, 36
    }, WHITE);

    DrawText("Deplacement : fleches ou Z Q S D", 100, 665, 17, RAYWHITE);
    DrawText("M : carte    P : sauvegarder    C : collisions    ECHAP : menu", 390, 665, 15, RAYWHITE);
    DrawText(message, 100, 75, 17, GOLD);
}

static void DrawHealthBar(float x, float y, float width, int hp, int maxHp, Color color)
{
    float ratio = maxHp > 0 ? (float)hp / (float)maxHp : 0.0f;
    if (ratio < 0.0f) ratio = 0.0f;
    DrawRectangle((int)x, (int)y, (int)width, 16, DARKGRAY);
    DrawRectangle((int)x, (int)y, (int)(width * ratio), 16, color);
    DrawRectangleLines((int)x, (int)y, (int)width, 16, RAYWHITE);
}

static void DrawCombat(void)
{
    ClearBackground((Color){13, 18, 35, 255});
    Color arena = currentRegion == 0 ? (Color){67, 48, 43, 255} :
                  currentRegion == 1 ? (Color){23, 65, 48, 255} :
                                       (Color){40, 62, 92, 255};
    Color shotColor = currentRegion == 1 ? LIME :
                      currentRegion == 2 ? (Color){170, 220, 255, 255} : ORANGE;
    DrawRectangle(0, 0, SCREEN_W, 500, arena);
    DrawRectangle(0, 500, SCREEN_W, 200, (Color){24, 27, 39, 255});
    for (int i = 0; i < 12; i++)
        DrawLine(i * 90, 500, i * 90 + 45, 700, Fade(LIGHTGRAY, 0.12f));

    DrawText("COMBAT", 35, 18, 27, RAYWHITE);
    DrawText(TextFormat("CIBLE : %d/%d  [TAB] changer de cible",
             selectedTarget + 1, activeEnemyCount), 560, 22, 18, GOLD);

    DrawText("ASTRONAUTE", 35, 70, 20, SKYBLUE);
    DrawHealthBar(35, 100, 270, player.hp, player.maxHp, GREEN);
    DrawText(TextFormat("%d/%d PV", player.hp, player.maxHp), 35, 122, 16, RAYWHITE);

    for (int i = 0; i < activeEnemyCount; i++) {
        int idx = activeEnemies[i];
        if (idx < 0) continue;
        Enemy e = regions[currentRegion].enemies[idx];
        if (e.defeated) continue;
        float panelX = 540.0f + i * 215.0f;
        DrawText(e.name, (int)panelX, 70, 17, i == selectedTarget ? GOLD : RAYWHITE);
        DrawHealthBar(panelX, 100, 190, e.hp, e.maxHp, e.boss ? PURPLE : RED);
        DrawText(TextFormat("%d/%d PV", e.hp, e.maxHp), (int)panelX, 122, 15, RAYWHITE);
        float bob = sinf((float)GetTime() * 2.0f + i) * 5.0f;
        float size = e.boss ? 185.0f : 125.0f;
        float ex = 650.0f + i * 120.0f;
        DrawSprite(e.boss ? bosses[currentRegion] : monsters[currentRegion],
                   (Rectangle){ex, 270 + bob, size, size}, e.boss ? RED : ORANGE);
        if (i == selectedTarget)
            DrawRectangleLinesEx((Rectangle){ex - 5, 265, size + 10, size + 10}, 3, GOLD);
        if (enemyIsCharging[i]) {
            float pulse = 35.0f + 10.0f * sinf((float)GetTime() * 13.0f);
            DrawCircleLines((int)(ex + size/2), 350, pulse, ORANGE);
        }
        if (enemyShotActive[i]) {
            DrawCircle((int)enemyShotX[i], (int)enemyShotY[i], 12, shotColor);
        }
    }

    if (approachingEnemy >= 0) {
        float bobApproach = sinf((float)GetTime() * 3.0f) * 4.0f;
        DrawSprite(monsters[currentRegion],
                   (Rectangle){approachingEnemyX, 300 + bobApproach, 95, 95}, ORANGE);
        DrawText("APPROCHE...", (int)approachingEnemyX - 5, 280, 14, GOLD);
    }

    DrawSprite(astronaut, (Rectangle){astronautArenaX - 35, astronautArenaY - 55, 70, 100}, WHITE);
    if (playerCharging) {
        float pulse = 24.0f + 8.0f * sinf((float)GetTime() * 14.0f);
        DrawCircleLines((int)astronautArenaX, (int)astronautArenaY, pulse, SKYBLUE);
    }
    if (playerProjectileActive) {
        DrawCircle((int)playerProjectileX, (int)astronautArenaY, 12, playerProjectileColor);
        DrawCircle((int)playerProjectileX, (int)astronautArenaY, 5, WHITE);
    }
    if (playerIsDefending && defenseTimer > 0.0f)
        DrawCircleLines((int)astronautArenaX, (int)astronautArenaY, 65, SKYBLUE);
    if (bossSpecialActive)
        DrawRectangle(80, 210, 360, 250, Fade(RED, 0.20f));

    DrawRectangle(25, 525, 950, 150, Fade(BLACK, 0.72f));
    DrawText(fightActionText, 45, 540, 18, GOLD);
    DrawText("[Fleches/ZQSD] bouger   [ESPACE] laser   [1] plasma", 45, 575, 16, RAYWHITE);
    DrawText("[2] electricite   [3] bombe   [F] bouclier   [H] soin", 45, 602, 16, RAYWHITE);
    DrawText(TextFormat("Soin:%d  Plasma:%d  Bombes:%d  Boucliers:%d",
             player.medkits, player.plasmaCharges, player.bombCharges, player.shieldCharges),
             45, 638, 17, SKYBLUE);
}

static void DrawVictoryScreen(void)
{
    ClearBackground((Color){8, 15, 30, 255});
    DrawRectangleRounded((Rectangle){120, 115, 760, 470}, 0.08f, 12,
                         (Color){25, 39, 58, 255});
    DrawRectangleLinesEx((Rectangle){120, 115, 760, 470}, 3, GOLD);
    DrawText("VICTOIRE !", 365, 155, 42, GOLD);
    if (victoryWasBoss) {
        DrawText(TextFormat("FRAGMENT %d/3 RECUPERE", currentRegion + 1),
                 300, 245, 28, SKYBLUE);
        DrawText(currentRegion == 2 ?
                 "Les trois fragments reconstruisent le portail." :
                 "Le portail reagit : la region suivante est deverrouillee.",
                 190, 305, 20, RAYWHITE);
    } else {
        DrawText("Les ennemis de cette rencontre sont vaincus.", 205, 270, 22, RAYWHITE);
        DrawText("+25 XP", 435, 320, 22, GREEN);
    }
    Rectangle continueBtn = {190, 410, 620, 48};
    Rectangle retryBtn = {190, 470, 295, 48};
    Rectangle menuBtn = {515, 470, 295, 48};
    DrawRectangleRounded(continueBtn, 0.12f, 8, (Color){45, 105, 115, 255});
    DrawRectangleRounded(retryBtn, 0.12f, 8, (Color){65, 72, 95, 255});
    DrawRectangleRounded(menuBtn, 0.12f, 8, (Color){65, 72, 95, 255});
    DrawText(victoryWasBoss && currentRegion < 2 ?
             "ZONE SUIVANTE / CONTINUER" :
             victoryWasBoss ? "RETOUR A LA TERRE" : "CONTINUER L'EXPLORATION",
             285, 423, 21, RAYWHITE);
    DrawText("REJOUER", 280, 483, 20, RAYWHITE);
    DrawText("MENU PRINCIPAL", 570, 483, 20, RAYWHITE);
    DrawText("Tu peux aussi utiliser ENTREE, R ou M.", 335, 545, 16, LIGHTGRAY);
}

static void DrawDefeatScreen(void)
{
    ClearBackground((Color){22, 10, 20, 255});
    DrawStars(0.1f);

    DrawRectangleRounded((Rectangle){120, 105, 760, 440}, 0.08f, 12, (Color){38, 24, 40, 255});
    DrawRectangleLinesEx((Rectangle){120, 105, 760, 440}, 3, (Color){220, 90, 90, 255});

    const char *title = "MISSION ECHOUEE";
    DrawText(title, (SCREEN_W - MeasureText(title, 42)) / 2, 140, 42, (Color){255, 120, 110, 255});

    const char *funny = defeatMessages[defeatMsgIndex];
    DrawText(funny, (SCREEN_W - MeasureText(funny, 22)) / 2, 225, 22, RAYWHITE);

    const char *info = "La zone est reinitialisee : monstres, gardien et fragment reviennent.";
    DrawText(info, (SCREEN_W - MeasureText(info, 18)) / 2, 280, 18, LIGHTGRAY);

    const char *cheer = "Allez, courage astronaute : tu vas y arriver !";
    DrawText(cheer, (SCREEN_W - MeasureText(cheer, 18)) / 2, 315, 18, GOLD);

    Rectangle buttons[2] = { defeatRetryBtn, defeatMenuBtn };
    const char *labels[2] = { "REESSAYER LA ZONE", "RETOUR AU MENU" };
    for (int i = 0; i < 2; i++) {
        DrawRectangleRounded(buttons[i], 0.15f, 8,
            i == defeatChoice ? (Color){45, 105, 115, 255} : (Color){65, 72, 95, 255});
        if (i == defeatChoice) DrawRectangleRoundedLines(buttons[i], 0.15f, 8, GOLD);
        DrawText(labels[i],
                 (int)(buttons[i].x + (buttons[i].width - (float)MeasureText(labels[i], 24)) / 2),
                 (int)(buttons[i].y + 16), 24, RAYWHITE);
    }

    DrawText("Haut/Bas : choisir   ENTREE : valider   (R : reessayer, M : menu)",
             250, 530, 15, LIGHTGRAY);
}

static void UpdateEnding(void)
{
    if (IsKeyPressed(KEY_ENTER)) {
        screen = MENU;
        return;
    }

    if (IsKeyPressed(KEY_SPACE) || GetTime() - endingSceneStart > 6.0) {
        if (endingScene == 0) {
            endingScene = 1;
            endingSceneStart = GetTime();
        } else {
            screen = MENU;
        }
    }
}

static void DrawEnding(void)
{
    Texture2D image = storyTex[endingScene == 0 ? 4 : 5];
    DrawStoryImage(image);

    DrawRectangle(0, 535, SCREEN_W, 165, Fade(BLACK, 0.78f));
    if (endingScene == 0) {
        DrawText("LE PORTAIL EST REACTIVE", 285, 555, 30, GOLD);
        DrawText("Les trois fragments ont retrouve leur place.",
                 245, 605, 21, RAYWHITE);
        DrawText("ESPACE : continuer", 410, 665, 16, LIGHTGRAY);
    } else {
        DrawText("MISSION ACCOMPLIE", 335, 555, 34, GOLD);
        DrawText("L'astronaute retrouve enfin le chemin de la Terre.",
                 190, 605, 21, RAYWHITE);
        DrawText("ENTREE : revenir au menu", 365, 665, 16, LIGHTGRAY);
    }
}

/* ---------------- COMMANDES DU JEU ---------------- */

static void UpdateMenu(void)
{
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) menuChoice--;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) menuChoice++;

    if (menuChoice < 0) menuChoice = 2;
    if (menuChoice > 2) menuChoice = 0;

    if (IsKeyPressed(KEY_ENTER)) {
        if (menuChoice == 0) {
            NewGame();
        } else if (menuChoice == 1) {
            if (LoadGame()) {
                ResetEnemyPositions(currentRegion);
                explorationGrace = 2.0f;
                if (loadedWasCombat && loadedCombatEnemy >= 0 &&
                    loadedCombatEnemy < ENEMY_COUNT &&
                    !regions[currentRegion].enemies[loadedCombatEnemy].defeated) {
                    StartCombat(loadedCombatEnemy);
                    Say("Combat restaure : tu peux continuer.");
                } else if (loadedWasVictory) {
                    screen = VICTORY_SCREEN;
                    victoryWasBoss = true;
                    Say("Zone terminee : reprends a l'ecran de victoire.");
                } else {
                    screen = EXPLORATION;
                    Say("Partie chargee : tu continues dans la meme zone.");
                }
            } else {
                Say("Aucune sauvegarde trouvee.");
            }
        } else {
            quitRequested = true;
        }
    }
}

static void UpdateWorldMap(void)
{
    if (IsKeyPressed(KEY_LEFT)) mapChoice--;
    if (IsKeyPressed(KEY_RIGHT)) mapChoice++;

    if (mapChoice < 0) mapChoice = 2;
    if (mapChoice > 2) mapChoice = 0;

    if (IsKeyPressed(KEY_ESCAPE)) {
        SaveGame();
        screen = MENU;
        Say("Partie sauvegardee.");
    }

    if (IsKeyPressed(KEY_ENTER)) {
        if (regions[mapChoice].unlocked) {
            StartRegion(mapChoice);
            Say("Explore la region et trouve son gardien.");
        } else {
            Say("Cette region est encore verrouillee.");
        }
    }
}

static void UpdateExploration(void)
{
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_Z) || IsKeyPressed(KEY_W))
        MovePlayer(0, -1);
    else if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S))
        MovePlayer(0, 1);
    else if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_A))
        MovePlayer(-1, 0);
    else if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D))
        MovePlayer(1, 0);

    /* Si le deplacement a lance un combat ou une defaite, on s'arrete la. */
    if (screen != EXPLORATION) return;

    if (IsKeyPressed(KEY_M)) { screen = WORLD_MAP; return; }
    if (IsKeyPressed(KEY_P)) SaveGame();
    if (IsKeyPressed(KEY_C)) showCollision = !showCollision;
    if (IsKeyPressed(KEY_ESCAPE)) {
        SaveGame();
        screen = MENU;
        Say("Partie sauvegardee.");
        return;
    }

    UpdateEnemiesExploration(GetFrameTime());
}

static void UpdateCombat(void)
{
    UpdateCombatAnimation();
}

static void UpdateDefeat(void)
{
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) ||
        IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S))
        defeatChoice = 1 - defeatChoice;

    bool confirm = IsKeyPressed(KEY_ENTER);
    int chosen = defeatChoice;

    if (IsKeyPressed(KEY_R)) { confirm = true; chosen = 0; }
    if (IsKeyPressed(KEY_M)) { confirm = true; chosen = 1; }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 mouse = GetMousePosition();
        if (CheckCollisionPointRec(mouse, defeatRetryBtn)) { confirm = true; chosen = 0; }
        if (CheckCollisionPointRec(mouse, defeatMenuBtn)) { confirm = true; chosen = 1; }
    }

    if (!confirm) return;

    if (chosen == 0) {
        StartRegion(currentRegion);
        SaveGame();
        Say("La zone a ete reinitialisee. Bonne chance !");
    } else {
        SaveGame();
        screen = MENU;
        Say("Partie sauvegardee.");
    }
}

int main(void)
{
    InitWindow(SCREEN_W, SCREEN_H, "The Lost Dungeon");
    SetExitKey(KEY_NULL);   /* ECHAP ne ferme plus la fenetre : il sert au menu */
    SetTargetFPS(60);

    LoadTextures();
    InitializeStars();
    InitializeRegions();
    CheckMapsAtStartup();

    player = (Player){7, 10, 100, 100, 12, 2, 0, 1, 2, 1, 1};
    introSceneStart = GetTime();

    while (!quitRequested && !WindowShouldClose()) {
        switch (screen) {
            case INTRO:
                UpdateIntro();
                break;
            case MENU:
                UpdateMenu();
                break;
            case WORLD_MAP:
                UpdateWorldMap();
                break;
            case EXPLORATION:
                UpdateExploration();
                break;
            case COMBAT:
                UpdateCombat();
                break;
            case VICTORY_SCREEN: {
                bool continuePressed = IsKeyPressed(KEY_ENTER);
                bool retryPressed = IsKeyPressed(KEY_R);
                bool menuPressed = IsKeyPressed(KEY_M);
                Vector2 mouse = GetMousePosition();
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    continuePressed = CheckCollisionPointRec(mouse, (Rectangle){190, 410, 620, 48});
                    retryPressed = CheckCollisionPointRec(mouse, (Rectangle){190, 470, 295, 48});
                    menuPressed = CheckCollisionPointRec(mouse, (Rectangle){515, 470, 295, 48});
                }
                if (continuePressed) {
                    if (victoryWasBoss && currentRegion == 2) {
                        endingScene = 0;
                        endingSceneStart = GetTime();
                        screen = ENDING;
                    } else if (victoryWasBoss && currentRegion < 2) {
                        StartRegion(currentRegion + 1);
                    } else {
                        screen = EXPLORATION;
                        explorationGrace = 1.5f;
                        activeEnemyCount = 0;
                        currentEnemy = -1;
                    }
                } else if (menuPressed) {
                    SaveGame();
                    screen = MENU; activeEnemyCount = 0; currentEnemy = -1;
                } else if (retryPressed) {
                    /* Rejouer signifie recommencer toute la zone, pas seulement le boss. */
                    ResetZoneProgress(currentRegion);
                    player.hp = player.maxHp;
                    StartRegion(currentRegion);
                    SaveGame();
                    Say("La zone a ete reinitialisee. Bonne chance !");
                }
                break;
            }
            case DEFEAT_SCREEN:
                UpdateDefeat();
                break;
            case ENDING:
                UpdateEnding();
                break;
        }

        BeginDrawing();

        switch (screen) {
            case INTRO:
                DrawIntro();
                break;
            case MENU:
                DrawMenu();
                break;
            case WORLD_MAP:
                DrawWorldMap();
                break;
            case EXPLORATION:
                DrawExploration();
                break;
            case COMBAT:
                DrawCombat();
                break;
            case VICTORY_SCREEN:
                DrawVictoryScreen();
                break;
            case DEFEAT_SCREEN:
                DrawDefeatScreen();
                break;
            case ENDING:
                DrawEnding();
                break;
        }

        EndDrawing();
    }

    UnloadTextures();
    CloseWindow();
    return 0;
}
