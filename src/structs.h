/*
Copyright (C) 2019 Parallel Realities

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

/*
 * Valore "magic" a 64 bit impresso in ogni Entity viva. Viene
 * verificato da entityInStage() per distinguere in modo affidabile
 * un'entita' valida da una freeata la cui memoria e' stata gia'
 * riutilizzata da malloc: in quel caso i campi (alive/inStage)
 * contengono spazzatura che puo' passare isAlive(), portando a
 * SIGSEGV quando other->damage (puntatore spazzatura) viene
 * invocato. Un int casuale passa il filtro inStage con probabilita'
 * ~50%; un magic a 64 bit con probabilita' ~2^-64.
 */
#define ENTITY_MAGIC 0x4C415341474E452FULL /* "LASAGNE!" */

typedef struct Texture Texture;
typedef struct Entity Entity;
typedef struct Quadtree Quadtree;
typedef struct InitFunc InitFunc;
typedef struct Particle Particle;
typedef struct cJSON cJSON;
typedef struct AtlasImage AtlasImage;
typedef struct Lookup Lookup;
typedef struct GameText GameText;
typedef struct Widget Widget;
typedef struct Stage Stage;
typedef struct Node Node;

struct Texture {
	char name[MAX_NAME_LENGTH];
	SDL_Texture *texture;
	Texture *next;
};

struct Lookup {
	char name[MAX_NAME_LENGTH];
	long value;
	Lookup *next;
};

struct InitFunc {
	char id[MAX_NAME_LENGTH];
	void (*init)(Entity *e);
	InitFunc *next;
};

struct AtlasImage {
	char filename[MAX_DESCRIPTION_LENGTH];
	SDL_Texture *texture;
	SDL_Rect rect;
	AtlasImage *next;
};

struct Entity {
	unsigned long id;
	unsigned int type;
	char *typeName;
	char name[MAX_NAME_LENGTH];
	float x;
	float y;
	int w;
	int h;
	int facing;
	float dx;
	float dy;
	int cx;
	int cy;
	int alive;
	int isOnGround;
	int background;
	void (*data);
	AtlasImage *atlasImage;
	void (*init)(void);
	void (*tick)(void);
	void (*draw)(void);
	void (*drawLight)(void);
	void (*touch)(Entity *other);
	void (*damage)(int damage, int damageType);
	void (*activate)(int active);
	void (*die)(void);
	void (*load)(cJSON *root);
	void (*save)(cJSON *root);
	long flags;
	Entity *owner;
	Entity *riding;
	Entity *next;
	/*
	 * Flag O(1): l'entita' e' attualmente nella lista della stage.
	 * Sostituisce la scansione O(n) di entityInStage() che veniva
	 * chiamata per ogni candidato del quadtree (draw/collisioni),
	 * causando O(candidati x entita) per frame: pesante sui SoC lenti.
	 */
	int inStage;
	/*
	 * Firma di validita' a 64 bit, in lockstep con inStage: viene
	 * impressa in spawnEntity/initAllEnts (accoppiata a inStage=1)
	 * e azzerata alla rimozione dalla lista (accoppiata a inStage=0).
	 * entityInStage() la verifica per scartare le entita' freeate la
	 * cui memoria e' stata riutilizzata (vedi ENTITY_MAGIC).
	 */
	unsigned long long magic;
};

typedef struct {
	float bobValue;
	int thinkTime;
	int health;
	int touchDelay;
	int value;
	int frame;
	int frameTime;
} Item;

typedef struct {
	int health;
	int maxHealth;
	int thinkTime;
	int reload, reloadTime;
	int shotsToFire, minShotsToFire, maxShotsToFire;
	int touchDamage;
	int hitTimer;
	int coins;
	int alert;
	long aiFlags;
} Monster;

typedef struct {
	int immuneTimer;
	int health, maxHealth;
	float ammo, maxAmmo;
	int reload;
	int canAirJump;
	float refillRate;
	int hasDoubleJump;
	int hasRadarUpgrade;
	SDL_Point checkpoint;
	int checkpointTimer;
	SDL_Point oldPosition;
} Walter;

typedef struct {
	int health;
	int damage;
	int damageType;
} Bullet;

typedef struct {
	int sx;
	int sy;
	int ex;
	int ey;
	int open;
	int requires;
	int speed;
} Door;

typedef struct {
	int destinationStage;
	int destinationName[MAX_NAME_LENGTH];
} Portal;

typedef struct {
	int targetStage;
	char targetFlag[MAX_NAME_LENGTH];
	int w, h;
} TransferCube;

typedef struct {
	float sx;
	float sy;
	float ex;
	float ey;
	int speed;
	int pause;
	int pauseTimer;
	int enabled;
	float dx;
	float dy;
} Platform;

typedef struct {
	int on;
	char targetName[MAX_NAME_LENGTH];
} TrafficLight;

typedef struct {
	int active;
	int frame;
	int frameTime;
} SavePoint;

typedef struct {
	int open;
	int coins;
	int delay;
	int nextRefill;
	int found;
} Chest;

typedef struct {
	int frame;
	int frameTime;
	int requiredCoins;
	int pauseTime;
	char targetName[MAX_NAME_LENGTH];
} PiggyBank;

typedef struct {
	int cageType;
	float swingX;
	float swingY;
	int health;
	int chainX;
	int chainY;
	int hitTimer;
} BBBBB;

typedef struct {
	int r, g, b, a;
} Lamp;

typedef struct {
	int dx;
	int dy;
} StartPoint;

typedef struct {
	int health;
	int maxHealth;
} Boss;

struct Particle {
	float x;
	float y;
	float dx;
	float dy;
	int life;
	AtlasImage *atlasImage;
	SDL_Color color;
	int weightless;
	Particle *next;
};

struct Quadtree {
	int depth;
	int x, y, w, h;
	Entity **ents;
	int capacity;
	int numEnts;
	int addedTo;
	Quadtree *node[4];
};

struct GameText {
	char text[MAX_NAME_LENGTH];
	int x, y;
	int health;
	GameText *next;
};

struct Stage {
	int id;
	int x, y;
	int visited;
	int map[MAP_WIDTH][MAP_HEIGHT];
	int numMonsters;
	int numGirls;
	int numChests;
	int numSavePoints;
	int numBatteries;
	int numWaterBottles;
	int numHearts;
	Entity entityHead, *entityTail;
	SDL_Rect bounds;
	struct {
		int n;
		int s;
		int e;
		int w;
	} exits;
	Stage *next;
};

typedef struct {
	int showHUD;
	int selectComputer;
	Entity *player;
	Boss *boss;
	Stage stagesHead, *stagesTail;
	AtlasImage *tiles[MAX_TILES];
	Particle particleHead, *particleTail;
	GameText gameTextHead, *gameTextTail;
	Quadtree quadtree;
	TransferCube *transferCube;
	SDL_Point camera;
} World;

typedef struct {
	unsigned int stageId;
	int coins;
	int keys;
	int totalMonsters;
	int totalGirls;
	int totalStatEntities;
	long time;
	unsigned int stats[STAT_MAX];
	int currentSlot;
} Game;

struct Widget {
	char name[MAX_NAME_LENGTH];
	char groupName[MAX_NAME_LENGTH];
	char text[MAX_NAME_LENGTH];
	int type;
	int x;
	int y;
	int w;
	int h;
	int value;
	int disabled;
	int visible;
	int numOptions;
	char **options;
	void (*action)(void);
	Widget *prev;
	Widget *next;
};

struct Node {
	Node *next;
	int x, y;
};

typedef struct {
	float x;
	float y;
} PointF;

typedef struct {
	char saveDir[MAX_FILENAME_LENGTH];
	SDL_Renderer *renderer;
	SDL_Window *window;
	SDL_Texture *backBuffer;
	SDL_Texture *lightMap;
	int keyboard[MAX_KEYBOARD_KEYS];
	int joypadButton[SDL_CONTROLLER_BUTTON_MAX];
	int joypadAxis[JOYPAD_AXIS_MAX];
	Texture texturesHead, *texturesTail;
	Widget widgetsHead, *widgetsTail, *selectedWidget;
	SDL_Joystick *joypad;
	int awaitingWidgetInput;
	int lastKeyPressed;
	int lastButtonPressed;
	struct {
		void (*logic)(void);
		void (*draw)(void);
	} delegate;
	struct {
		SDL_Color red;
		SDL_Color orange;
		SDL_Color yellow;
		SDL_Color green;
		SDL_Color blue;
		SDL_Color cyan;
		SDL_Color purple;
		SDL_Color white;
		SDL_Color black;
		SDL_Color lightGrey;
		SDL_Color darkGrey;
	} colors;
	struct Mouse {
		int x;
		int y;
		int buttons[MAX_MOUSE_BUTTONS];
	} mouse;
	struct Config {
		int winWidth;
		int winHeight;
		int soundVolume;
		int musicVolume;
		int fullscreen;
		int gameOverAction;
		int keyControls[CONTROL_MAX];
		int joypadControls[CONTROL_MAX];
		int deadzone;
	} config;
	struct {
		unsigned int wrap;
	} text;
	struct {
		int type;
		int value;
	} wipe;
	struct {
		int saving;
		float pulse;
		AtlasImage *atlasImage;
	} save;
	struct {
		int debug;
		int fps;
		int ents;
		int collisions;
		int drawing;
		int editor;
		int disableLights;
		int boots;
		int weakMonsters;
	} dev;
} App;
