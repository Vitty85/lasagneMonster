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

#include "mapEditor.h"
#include "json/cJSON.h"

static void capFrameRate(long *then, float *remainder);
static void drawControls(void);
static void drawControlsMenu(void);
static void doEditorLogic(void);
static void logic(void);
static void openControlsMenu(void);
static void closeControlsMenu(void);
static void doControlsMenuLogic(void);
static void loadEditorControls(void);
static void saveEditorControls(void);
static int isEditorControl(int type);
static void clearEditorControl(int type);

/*
 * Mapping tasti dedicato del map editor: indipendente dalla config di gioco
 * (app.config.keyControls) e persistente su file proprio, cosi l'utente puo
 * personalizzare i tasti dell'editor senza toccare quelli del gioco.
 */
static int editorKeyControls[CONTROL_MAX];
static int editorJoypadControls[CONTROL_MAX];

/*
 * Nome del tasto configurato per un controllo (es. "A", "SPACE").
 * Serve per mostrare nei suggerimenti on-screen i tasti realmente
 * usati dall'utente (importante su Anbernic dove i tasti sono pochi).
 */
static const char *controlKeyName(int type)
{
	/* buffer a rotazione: serve perche drawText puo formattare piu
	 * chiavi %s nella stessa stringa e ogni chiamata deve avere
	 * un buffer indipendente (SDL_GetScancodeName restituisce un
	 * puntatore statico interno sovrascritto a ogni chiamata) */
	static char names[4][32];
	static int slot;
	char *name;
	SDL_Scancode key;

	slot = (slot + 1) % 4;
	name = names[slot];

	key = (SDL_Scancode)editorKeyControls[type];

	if (key == 0 || key >= MAX_KEYBOARD_KEYS)
	{
		return "?";
	}

	/* SDL_GetScancodeName restituisce un puntatore statico: lo copiamo */
	strncpy(name, SDL_GetScancodeName(key), sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';

	return name;
}

static int tile;
static int cameraTimer;
static Entity **entities;
static int numEnts;
static int entIndex;
static Entity *entity;
static Entity *selectedEntity;
static int usingEndpoint;
static int mode;
static int showControls = 1;
static int showControlsMenu = 0;
static int controlsMenuSelected = 0;
static int controlsMenuAwaiting = 0;
static Node nodeListHead, *nodeListTail;

static void createEntity(void)
{
	Entity *e;
	int x, y;

	x = (app.mouse.x / 8) * 8;
	y = (app.mouse.y / 8) * 8;

	x += world.camera.x;
	y += world.camera.y;

	e = spawnEditorEntity(entity->typeName, x, y);

	addToQuadtree(e, &world.quadtree);
}

static void deleteEntity(void)
{
	Entity *e, *prev;

	prev = &stage->entityHead;

	for (e = stage->entityHead.next ; e != NULL ; e = e->next)
	{
		if (collision(app.mouse.x + world.camera.x, app.mouse.y + world.camera.y, 1, 1, e->x, e->y, e->w, e->h))
		{
			if (e == stage->entityTail)
			{
				stage->entityTail = prev;
			}

			prev->next = e->next;

			/* L'entita' esce dalla lista della stage: il flag viene
			 * azzerato perche' entityInStage() e' ora O(1). */
			e->inStage = 0;

			removeFromQuadtree(e, &world.quadtree);

			/* loaded, so safe to delete */
			if (e->id != -1)
			{
				free(e->data);
			}

			free(e);

			e = prev;
		}

		prev = e;
	}
}

static void cycleTile(int dir)
{
	int ok;

	do
	{
		tile += dir;

		if (tile < 0)
		{
			tile = MAX_TILES - 1;
		}
		else if (tile >= MAX_TILES)
		{
			tile = 0;
		}

		ok = world.tiles[tile] != NULL;
	}
	while (!ok);
}

static void cycleEnt(int dir)
{
	entIndex += dir;

	if (entIndex < 0)
	{
		entIndex = numEnts - 1;
	}
	else if (entIndex >= numEnts)
	{
		entIndex = 0;
	}

	entity = entities[entIndex];
}

static void toggleSelectEntity(void)
{
	Entity *e;
	Door *d;
	Platform *p;
	int x, y;

	if (selectedEntity == NULL)
	{
		for (e = stage->entityHead.next ; e != NULL ; e = e->next)
		{
			if (collision(app.mouse.x + world.camera.x, app.mouse.y + world.camera.y, 1, 1, e->x, e->y, e->w, e->h))
			{
				usingEndpoint = 0;
				selectedEntity = e;
				return;
			}

			if (e->type == ET_DOOR || e->type == ET_HORIZONTAL_DOOR)
			{
				d = (Door*)e->data;

				if (collision(app.mouse.x + world.camera.x, app.mouse.y + world.camera.y, 1, 1, d->ex, d->ey, e->w, e->h))
				{
					usingEndpoint = 1;
					selectedEntity = e;
					return;
				}
			}

			if (e->type == ET_PLATFORM)
			{
				p = (Platform*)e->data;

				if (collision(app.mouse.x + world.camera.x, app.mouse.y + world.camera.y, 1, 1, p->ex, p->ey, e->w, e->h))
				{
					usingEndpoint = 1;
					selectedEntity = e;
					return;
				}
			}
		}
	}
	else
	{
		x = ((app.mouse.x / 8) * 8) + world.camera.x;
		y = ((app.mouse.y / 8) * 8) + world.camera.y;

		if (!usingEndpoint)
		{
			removeFromQuadtree(selectedEntity, &world.quadtree);

			selectedEntity->x = x;
			selectedEntity->y = y;

			addToQuadtree(selectedEntity, &world.quadtree);
		}
		else
		{
			if (selectedEntity->type == ET_DOOR || selectedEntity->type == ET_HORIZONTAL_DOOR)
			{
				d = (Door*)selectedEntity->data;

				d->ex = x;
				d->ey = y;
			}

			if (selectedEntity->type == ET_PLATFORM)
			{
				p = (Platform*)selectedEntity->data;

				p->ex = x;
				p->ey = y;
			}
		}

		selectedEntity = NULL;
	}
}

static void flipSelectedEntity(void)
{
	Entity *e;

	if (selectedEntity != NULL)
	{
		selectedEntity->facing = !selectedEntity->facing;
	}
	else
	{
		for (e = stage->entityHead.next ; e != NULL ; e = e->next)
		{
			if (collision(app.mouse.x + world.camera.x, app.mouse.y + world.camera.y, 1, 1, e->x, e->y, e->w, e->h))
			{
				e->facing = !e->facing;
				return;
			}
		}
	}
}

static void save(void)
{
	char filename[MAX_FILENAME_LENGTH];

	sprintf(filename, "data/stages/%03d.json", stage->id);

	printf("Saving %s ...\n", filename);

	saveStage(filename);

	printf("Saving %s ... - done\n", filename);
}

/* cambia stage a runtime: salva prima quello corrente, poi carica il nuovo */
static void changeStage(int n)
{
	Stage *s;

	if (n < 0 || n == stage->id)
	{
		return;
	}

	/* salva il stage corrente prima di lasciarlo */
	save();

	s = getStage(n);

	if (s == NULL)
	{
		s = malloc(sizeof(Stage));

		if (s == NULL)
		{
			return;
		}

		memset(s, 0, sizeof(Stage));
		world.stagesTail->next = s;
		world.stagesTail = s;

		s->id = n;
		s->entityTail = &s->entityHead;
	}

	stage = s;

	initQuadtree(&world.quadtree);

	selectedEntity = NULL;

	printf("Stage %d caricato\n", n);
}

static void addNode(int x, int y)
{
	Node *n;

	n = malloc(sizeof(Node));

	if (n == NULL)
	{
		return;
	}

	memset(n, 0, sizeof(Node));
	nodeListTail->next = n;
	nodeListTail = n;

	n->x = x;
	n->y = y;
}

static void floodFill(int to)
{
	Node *n;
	int x, y, from;

	x = (app.mouse.x + world.camera.x) / TILE_SIZE;
	y = (app.mouse.y + world.camera.y) / TILE_SIZE;

	if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT)
	{
		return;
	}

	from = stage->map[x][y];

	if (from != to)
	{
		memset(&nodeListHead, 0, sizeof(Node));
		nodeListTail = &nodeListHead;

		addNode(x, y);

		while (nodeListHead.next)
		{
			n = nodeListHead.next;

			if (n->x >= 0 && n->y >= 0 && n->x < MAP_WIDTH && n->y < MAP_HEIGHT)
			{
				if (stage->map[n->x][n->y] == from)
				{
					stage->map[n->x][n->y] = to;

					addNode(n->x, n->y - 1);
					addNode(n->x, n->y + 1);
					addNode(n->x - 1, n->y);
					addNode(n->x + 1, n->y);
				}
			}

			nodeListHead.next = n->next;
			free(n);
		}
	}
}

static void doEditorLogic(void)
{
	int x, y;

	if (app.mouse.buttons[SDL_BUTTON_LEFT])
	{
		switch (mode)
		{
			case MODE_TILE:
				x = (app.mouse.x + world.camera.x) / TILE_SIZE;
				y = (app.mouse.y + world.camera.y) / TILE_SIZE;

				if (x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT)
				{
					stage->map[x][y] = tile;
				}
				break;

			case MODE_ENT:
				app.mouse.buttons[SDL_BUTTON_LEFT] = 0;
				createEntity();
				break;

			case MODE_PICK:
				app.mouse.buttons[SDL_BUTTON_LEFT] = 0;
				toggleSelectEntity();
				break;
		}
	}

	if (app.mouse.buttons[SDL_BUTTON_RIGHT])
	{
		switch (mode)
		{
			case MODE_TILE:
				x = (app.mouse.x + world.camera.x) / TILE_SIZE;
				y = (app.mouse.y + world.camera.y) / TILE_SIZE;

				if (x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT)
				{
					stage->map[x][y] = 0;
				}
				break;

			case MODE_ENT:
				deleteEntity();
				break;

			case MODE_PICK:
				app.mouse.buttons[SDL_BUTTON_RIGHT] = 0;
				flipSelectedEntity();
				break;
		}
	}

	if (app.mouse.buttons[SDL_BUTTON_X1])
	{
		app.mouse.buttons[SDL_BUTTON_X1] = 0;

		if (mode == MODE_TILE)
		{
			cycleTile(1);
		}
		else if (mode == MODE_ENT)
		{
			cycleEnt(1);
		}
	}

	if (app.mouse.buttons[SDL_BUTTON_X2])
	{
		app.mouse.buttons[SDL_BUTTON_X2] = 0;

		if (mode == MODE_TILE)
		{
			cycleTile(-1);
		}
		else if (mode == MODE_ENT)
		{
			cycleEnt(-1);
		}
	}

	/* salva con il tasto "use" configurato dall'utente (mapping dedicato editor) */
	if (isEditorControl(CONTROL_USE))
	{
		clearEditorControl(CONTROL_USE);

		save();
	}

	/* tasti modalita (1/2/3 nel default): cambiano la modalita di lavoro */
	if (isEditorControl(CONTROL_MODE_TILE))
	{
		clearEditorControl(CONTROL_MODE_TILE);

		mode = MODE_TILE;
	}

	if (isEditorControl(CONTROL_MODE_ENT))
	{
		clearEditorControl(CONTROL_MODE_ENT);

		mode = MODE_ENT;
	}

	if (isEditorControl(CONTROL_MODE_PICK))
	{
		clearEditorControl(CONTROL_MODE_PICK);

		mode = MODE_PICK;
	}

	/* F1 (o tasto configurato): toggle luci */
	if (isEditorControl(CONTROL_TOGGLE_LIGHTS))
	{
		clearEditorControl(CONTROL_TOGGLE_LIGHTS);

		app.dev.disableLights = !app.dev.disableLights;
	}

	/* esci con il tasto "pause" configurato (ESC nel default) */
	if (isEditorControl(CONTROL_PAUSE))
	{
		clearEditorControl(CONTROL_PAUSE);

		save();

		exit(0);
	}

	/* stage precedente/successivo: fire/map configurati (Q/E nel default) */
	if (isEditorControl(CONTROL_FIRE))
	{
		clearEditorControl(CONTROL_FIRE);

		changeStage(stage->id - 1);
	}

	if (isEditorControl(CONTROL_MAP))
	{
		clearEditorControl(CONTROL_MAP);

		changeStage(stage->id + 1);
	}

	/* TAB: nascondi/mostra la barra dei controlli */
	if (app.keyboard[SDL_SCANCODE_TAB])
	{
		app.keyboard[SDL_SCANCODE_TAB] = 0;

		showControls = !showControls;
	}

	if (mode == MODE_TILE)
	{
		/* F2 (o tasto configurato): floodFill col tile corrente */
		if (isEditorControl(CONTROL_FLOOD_FILL))
		{
			clearEditorControl(CONTROL_FLOOD_FILL);

			floodFill(tile);
		}

		/* F3 (o tasto configurato): azzera i tile (floodFill 0) */
		if (isEditorControl(CONTROL_FLOOD_CLEAR))
		{
			clearEditorControl(CONTROL_FLOOD_CLEAR);

			floodFill(0);
		}
	}

	if (--cameraTimer <= 0)
	{
		cameraTimer = 3;

		/* movimento camera con i controlli configurati (mapping dedicato editor) */
		if (isEditorControl(CONTROL_UP))
		{
			world.camera.y -= TILE_SIZE;
		}

		if (isEditorControl(CONTROL_DOWN))
		{
			world.camera.y += TILE_SIZE;
		}

		if (isEditorControl(CONTROL_LEFT))
		{
			world.camera.x -= TILE_SIZE;
		}

		if (isEditorControl(CONTROL_RIGHT))
		{
			world.camera.x += TILE_SIZE;
		}

		/* use 64, so things don't look wonky on the right-hand side */
		world.camera.x = MIN(MAX(world.camera.x, -(TILE_SIZE * 4)), (MAP_WIDTH * TILE_SIZE) - SCREEN_WIDTH + ((TILE_SIZE * 4) - 64));
		world.camera.y = MIN(MAX(world.camera.y, -(TILE_SIZE * 4)), (MAP_HEIGHT * TILE_SIZE) - SCREEN_HEIGHT + ((TILE_SIZE * 4) - 64));
	}
}

/*
 * Mapping tasti dedicato del map editor: indipendente dalla config di gioco
 * (app.config.keyControls) e persistente su file proprio (editorControls.json
 * nella saveDir), cosi l'utente puo personalizzare i tasti dell'editor senza
 * toccare quelli del gioco e li ritrova alla sessione successiva.
 */

/* controlli editabili nel menù dell'editor (JUMP escluso: inutilizzato) */
static const int menuControls[] = {CONTROL_LEFT, CONTROL_RIGHT, CONTROL_UP, CONTROL_DOWN, CONTROL_FIRE, CONTROL_USE, CONTROL_MAP, CONTROL_PAUSE, CONTROL_MODE_TILE, CONTROL_MODE_ENT, CONTROL_MODE_PICK, CONTROL_TOGGLE_LIGHTS, CONTROL_FLOOD_FILL, CONTROL_FLOOD_CLEAR};
#define MENU_CONTROLS_COUNT ((int)(sizeof(menuControls) / sizeof(menuControls[0])))

static int getControlValue(cJSON *controls, const char *name, int fallback)
{
	cJSON *item;

	item = cJSON_GetObjectItem(controls, name);

	if (item == NULL)
	{
		return fallback;
	}

	return item->valueint;
}

static void loadEditorControls(void)
{
	char filename[MAX_PATH_LENGTH];
	cJSON *root, *controls;
	char *json;
	int i;

	/* default: stessa mappa del gioco (gia caricata in app.config) */
	for (i = 0 ; i < CONTROL_MAX ; i++)
	{
		editorKeyControls[i] = app.config.keyControls[i];
		editorJoypadControls[i] = app.config.joypadControls[i];
	}

	/* i 3 controlli dedicati dell'editor non esistono nella config di gioco:
	 * default F1/F2/F3 senza joypad */
	editorKeyControls[CONTROL_MODE_TILE] = SDL_SCANCODE_1;
	editorKeyControls[CONTROL_MODE_ENT] = SDL_SCANCODE_2;
	editorKeyControls[CONTROL_MODE_PICK] = SDL_SCANCODE_3;
	editorKeyControls[CONTROL_TOGGLE_LIGHTS] = SDL_SCANCODE_F1;
	editorKeyControls[CONTROL_FLOOD_FILL] = SDL_SCANCODE_F2;
	editorKeyControls[CONTROL_FLOOD_CLEAR] = SDL_SCANCODE_F3;
	editorJoypadControls[CONTROL_MODE_TILE] = -1;
	editorJoypadControls[CONTROL_MODE_ENT] = -1;
	editorJoypadControls[CONTROL_MODE_PICK] = -1;
	editorJoypadControls[CONTROL_TOGGLE_LIGHTS] = -1;
	editorJoypadControls[CONTROL_FLOOD_FILL] = -1;
	editorJoypadControls[CONTROL_FLOOD_CLEAR] = -1;

	sprintf(filename, "%s/editorControls.json", app.saveDir);

	if (!fileExists(filename))
	{
		return;
	}

	json = readFile(filename);

	root = cJSON_Parse(json);

	if (root != NULL)
	{
		controls = cJSON_GetObjectItem(root, "keyControls");

		if (controls != NULL)
		{
			editorKeyControls[CONTROL_LEFT] = getControlValue(controls, "left", editorKeyControls[CONTROL_LEFT]);
			editorKeyControls[CONTROL_RIGHT] = getControlValue(controls, "right", editorKeyControls[CONTROL_RIGHT]);
			editorKeyControls[CONTROL_UP] = getControlValue(controls, "up", editorKeyControls[CONTROL_UP]);
			editorKeyControls[CONTROL_DOWN] = getControlValue(controls, "down", editorKeyControls[CONTROL_DOWN]);
			editorKeyControls[CONTROL_JUMP] = getControlValue(controls, "jump", editorKeyControls[CONTROL_JUMP]);
			editorKeyControls[CONTROL_FIRE] = getControlValue(controls, "fire", editorKeyControls[CONTROL_FIRE]);
			editorKeyControls[CONTROL_USE] = getControlValue(controls, "use", editorKeyControls[CONTROL_USE]);
			editorKeyControls[CONTROL_MAP] = getControlValue(controls, "map", editorKeyControls[CONTROL_MAP]);
			editorKeyControls[CONTROL_PAUSE] = getControlValue(controls, "pause", editorKeyControls[CONTROL_PAUSE]);
			editorKeyControls[CONTROL_MODE_TILE] = getControlValue(controls, "modeTile", SDL_SCANCODE_1);
			editorKeyControls[CONTROL_MODE_ENT] = getControlValue(controls, "modeEnt", SDL_SCANCODE_2);
			editorKeyControls[CONTROL_MODE_PICK] = getControlValue(controls, "modePick", SDL_SCANCODE_3);
			editorKeyControls[CONTROL_TOGGLE_LIGHTS] = getControlValue(controls, "toggleLights", SDL_SCANCODE_F1);
			editorKeyControls[CONTROL_FLOOD_FILL] = getControlValue(controls, "floodFill", SDL_SCANCODE_F2);
			editorKeyControls[CONTROL_FLOOD_CLEAR] = getControlValue(controls, "floodClear", SDL_SCANCODE_F3);
		}

		controls = cJSON_GetObjectItem(root, "joypadControls");

		if (controls != NULL)
		{
			editorJoypadControls[CONTROL_LEFT] = getControlValue(controls, "left", editorJoypadControls[CONTROL_LEFT]);
			editorJoypadControls[CONTROL_RIGHT] = getControlValue(controls, "right", editorJoypadControls[CONTROL_RIGHT]);
			editorJoypadControls[CONTROL_UP] = getControlValue(controls, "up", editorJoypadControls[CONTROL_UP]);
			editorJoypadControls[CONTROL_DOWN] = getControlValue(controls, "down", editorJoypadControls[CONTROL_DOWN]);
			editorJoypadControls[CONTROL_JUMP] = getControlValue(controls, "jump", editorJoypadControls[CONTROL_JUMP]);
			editorJoypadControls[CONTROL_FIRE] = getControlValue(controls, "fire", editorJoypadControls[CONTROL_FIRE]);
			editorJoypadControls[CONTROL_USE] = getControlValue(controls, "use", editorJoypadControls[CONTROL_USE]);
			editorJoypadControls[CONTROL_MAP] = getControlValue(controls, "map", editorJoypadControls[CONTROL_MAP]);
			editorJoypadControls[CONTROL_PAUSE] = getControlValue(controls, "pause", editorJoypadControls[CONTROL_PAUSE]);
			editorJoypadControls[CONTROL_MODE_TILE] = getControlValue(controls, "modeTile", -1);
			editorJoypadControls[CONTROL_MODE_ENT] = getControlValue(controls, "modeEnt", -1);
			editorJoypadControls[CONTROL_MODE_PICK] = getControlValue(controls, "modePick", -1);
			editorJoypadControls[CONTROL_TOGGLE_LIGHTS] = getControlValue(controls, "toggleLights", -1);
			editorJoypadControls[CONTROL_FLOOD_FILL] = getControlValue(controls, "floodFill", -1);
			editorJoypadControls[CONTROL_FLOOD_CLEAR] = getControlValue(controls, "floodClear", -1);
		}

		cJSON_Delete(root);
	}

	free(json);
}

static void saveEditorControls(void)
{
	char filename[MAX_PATH_LENGTH], *out;
	cJSON *root, *controlsJSON;
	/* L'ordine DEVE corrispondere all'enum dei controlli (defs.h):
	 * 9=TOGGLE_LIGHTS, 10=FLOOD_FILL, 11=FLOOD_CLEAR, 12=MODE_TILE,
	 * 13=MODE_ENT, 14=MODE_PICK. Un disallineamento qui incrocia i valori
	 * tra modalita e luci/riempimenti nel file JSON. */
	static const char *names[CONTROL_MAX] = {"left", "right", "up", "down", "jump", "fire", "use", "map", "pause", "toggleLights", "floodFill", "floodClear", "modeTile", "modeEnt", "modePick"};
	int i;

	root = cJSON_CreateObject();

	controlsJSON = cJSON_CreateObject();

	for (i = 0 ; i < CONTROL_MAX ; i++)
	{
		cJSON_AddNumberToObject(controlsJSON, names[i], editorKeyControls[i]);
	}
	cJSON_AddItemToObject(root, "keyControls", controlsJSON);

	controlsJSON = cJSON_CreateObject();

	for (i = 0 ; i < CONTROL_MAX ; i++)
	{
		cJSON_AddNumberToObject(controlsJSON, names[i], editorJoypadControls[i]);
	}
	cJSON_AddItemToObject(root, "joypadControls", controlsJSON);

	sprintf(filename, "%s/editorControls.json", app.saveDir);

	out = cJSON_Print(root);

	writeFile(filename, out);

	cJSON_Delete(root);

	free(out);
}

/* equivalente di isControl ma sul mapping dedicato dell'editor */
static int isEditorControl(int type)
{
	int key, btn;

	key = editorKeyControls[type];
	btn = editorJoypadControls[type];

	if (type == CONTROL_LEFT && app.joypadAxis[JOYPAD_AXIS_X] < -app.config.deadzone)
	{
		return 1;
	}

	if (type == CONTROL_RIGHT && app.joypadAxis[JOYPAD_AXIS_X] > app.config.deadzone)
	{
		return 1;
	}

	if (type == CONTROL_UP && app.joypadAxis[JOYPAD_AXIS_Y] < -app.config.deadzone)
	{
		return 1;
	}

	if (type == CONTROL_DOWN && app.joypadAxis[JOYPAD_AXIS_Y] > app.config.deadzone)
	{
		return 1;
	}

	if (key != 0 && key < MAX_KEYBOARD_KEYS && app.keyboard[key])
	{
		return 1;
	}

	if (btn != -1 && btn < SDL_CONTROLLER_BUTTON_MAX && app.joypadButton[btn])
	{
		return 1;
	}

	return 0;
}

static void clearEditorControl(int type)
{
	int key, btn;

	key = editorKeyControls[type];
	btn = editorJoypadControls[type];

	if (key != 0 && key < MAX_KEYBOARD_KEYS)
	{
		app.keyboard[key] = 0;
	}

	if (btn != -1 && btn < SDL_CONTROLLER_BUTTON_MAX)
	{
		app.joypadButton[btn] = 0;
	}

	if (type == CONTROL_LEFT || type == CONTROL_RIGHT)
	{
		app.joypadAxis[JOYPAD_AXIS_X] = 0;
	}

	if (type == CONTROL_UP || type == CONTROL_DOWN)
	{
		app.joypadAxis[JOYPAD_AXIS_Y] = 0;
	}
}

static void openControlsMenu(void)
{
	showControlsMenu = 1;
	controlsMenuSelected = 0;
	controlsMenuAwaiting = 0;

	/* azzera i latch di input per non captare tasti premuti prima */
	app.lastKeyPressed = -1;
	app.lastButtonPressed = -1;
}

static void closeControlsMenu(void)
{
	/* salva il mapping dedicato alla chiusura del menù */
	saveEditorControls();

	showControlsMenu = 0;
	controlsMenuAwaiting = 0;
}

static void doControlsMenuLogic(void)
{
	if (controlsMenuAwaiting)
	{
		if (app.lastKeyPressed != -1)
		{
			editorKeyControls[menuControls[controlsMenuSelected]] = app.lastKeyPressed;

			app.keyboard[app.lastKeyPressed] = 0;
			app.lastKeyPressed = -1;

			controlsMenuAwaiting = 0;
		}

		if (app.lastButtonPressed != -1)
		{
			editorJoypadControls[menuControls[controlsMenuSelected]] = app.lastButtonPressed;

			app.joypadButton[app.lastButtonPressed] = 0;
			app.lastButtonPressed = -1;

			controlsMenuAwaiting = 0;
		}

		return;
	}

	if (app.keyboard[SDL_SCANCODE_UP] || isEditorControl(CONTROL_UP))
	{
		clearEditorControl(CONTROL_UP);

		app.keyboard[SDL_SCANCODE_UP] = 0;

		controlsMenuSelected = (controlsMenuSelected + MENU_CONTROLS_COUNT - 1) % MENU_CONTROLS_COUNT;
	}

	if (app.keyboard[SDL_SCANCODE_DOWN] || isEditorControl(CONTROL_DOWN))
	{
		clearEditorControl(CONTROL_DOWN);

		app.keyboard[SDL_SCANCODE_DOWN] = 0;

		controlsMenuSelected = (controlsMenuSelected + 1) % MENU_CONTROLS_COUNT;
	}

	/* conferma con RETURN (SPACE apre/chiude il menù, quindi non è conferma) */
	if (app.keyboard[SDL_SCANCODE_RETURN] || isEditorControl(CONTROL_USE) || isEditorControl(CONTROL_FIRE))
	{
		clearEditorControl(CONTROL_USE);
		clearEditorControl(CONTROL_FIRE);

		app.keyboard[SDL_SCANCODE_RETURN] = 0;

		/* il tasto di conferma non deve essere catturato come nuovo mapping */
		app.lastKeyPressed = -1;
		app.lastButtonPressed = -1;

		controlsMenuAwaiting = 1;
	}

	if (app.keyboard[SDL_SCANCODE_BACKSPACE])
	{
		app.keyboard[SDL_SCANCODE_BACKSPACE] = 0;

		editorKeyControls[menuControls[controlsMenuSelected]] = 0;
		editorJoypadControls[menuControls[controlsMenuSelected]] = -1;
	}

	if (app.keyboard[SDL_SCANCODE_ESCAPE])
	{
		app.keyboard[SDL_SCANCODE_ESCAPE] = 0;

		closeControlsMenu();
	}
}

static void drawControlsMenu(void)
{
	static const char *labels[MENU_CONTROLS_COUNT] = {"Camera left", "Camera right", "Camera up", "Camera down", "Stage prec.", "Salva", "Stage succ.", "Salva ed esci", "Modalita tile", "Modalita entita", "Modalita pick", "Toggle lights", "Flood fill", "Flood clear"};
	int i, y;

	drawText(SCREEN_WIDTH / 2, 25, 96, TEXT_CENTER, app.colors.white, "MAP EDITOR CONTROLS");

	/* Layout: 14 voci con font 24 e passo 36 per evitare la sovrapposizione
	 * con il footer (ultima riga a y = 110 + 13*36 = 578, footer a 645). */
	y = 110;

	for (i = 0 ; i < MENU_CONTROLS_COUNT ; i++)
	{
		char keyName[32], pad[32];

		if (editorKeyControls[menuControls[i]] != 0 && editorKeyControls[menuControls[i]] < MAX_KEYBOARD_KEYS)
		{
			strncpy(keyName, SDL_GetScancodeName(editorKeyControls[menuControls[i]]), sizeof(keyName) - 1);
			keyName[sizeof(keyName) - 1] = '\0';
		}
		else
		{
			strcpy(keyName, "-");
		}

		if (editorJoypadControls[menuControls[i]] != -1)
		{
			sprintf(pad, "Btn %d", editorJoypadControls[menuControls[i]]);
		}
		else
		{
			strcpy(pad, "");
		}

		if (i == controlsMenuSelected)
		{
			drawText(SCREEN_WIDTH / 2 - 320, y, 24, TEXT_LEFT, app.colors.yellow, ">");
			drawText(SCREEN_WIDTH / 2 - 270, y, 24, TEXT_LEFT, app.colors.yellow, "%s", labels[i]);
			drawText(SCREEN_WIDTH / 2 + 80, y, 24, TEXT_LEFT, app.colors.yellow, "%s", keyName);
			drawText(SCREEN_WIDTH / 2 + 280, y, 24, TEXT_LEFT, app.colors.yellow, "%s", pad);
		}
		else
		{
			drawText(SCREEN_WIDTH / 2 - 270, y, 24, TEXT_LEFT, app.colors.white, "%s", labels[i]);
			drawText(SCREEN_WIDTH / 2 + 80, y, 24, TEXT_LEFT, app.colors.white, "%s", keyName);
			drawText(SCREEN_WIDTH / 2 + 280, y, 24, TEXT_LEFT, app.colors.white, "%s", pad);
		}

		y += 36;
	}

	if (!controlsMenuAwaiting)
	{
		drawText(SCREEN_WIDTH / 2, SCREEN_HEIGHT - 75, 32, TEXT_CENTER, app.colors.yellow, "[Return] Change :: [Backspace] Clear :: [SPACE/ESC] Back (salva)");
	}
	else
	{
		drawText(SCREEN_WIDTH / 2, SCREEN_HEIGHT - 75, 32, TEXT_CENTER, app.colors.yellow, "Press key or joypad button to use");
	}
}

static void logic(void)
{
	/* SPACE: apri/chiudi il menù di rimappatura tasti dell'editor.
	 * Il tasto viene azzerato subito cosi la stessa pressione non viene
	 * consumata come conferma dentro il menù (la conferma e solo RETURN). */
	if (app.keyboard[SDL_SCANCODE_SPACE])
	{
		app.keyboard[SDL_SCANCODE_SPACE] = 0;

		if (showControlsMenu)
		{
			closeControlsMenu();
		}
		else
		{
			openControlsMenu();
		}
	}

	if (showControlsMenu)
	{
		doControlsMenuLogic();
	}
	else
	{
		doEditorLogic();
	}
}

static void drawCurrentTile(void)
{
	int x, y;
	SDL_Rect r;

	x = (app.mouse.x / TILE_SIZE) * TILE_SIZE;
	y = (app.mouse.y / TILE_SIZE) * TILE_SIZE;

	blitAtlasImage(world.tiles[tile], x, y, 0, SDL_FLIP_NONE);

	r.x = x;
	r.y = y;
	r.w = TILE_SIZE;
	r.h = TILE_SIZE;

	SDL_SetRenderDrawColor(app.renderer, 255, 255, 0, 255);
	SDL_RenderDrawRect(app.renderer, &r);
}

static void drawCurrentEnt(void)
{
	int x, y;

	x = (app.mouse.x / 8) * 8;
	y = (app.mouse.y / 8) * 8;

	entity->x = x + world.camera.x;
	entity->y = y + world.camera.y;

	entity->cx = entity->x + (entity->w / 2);
	entity->cy = entity->y + (entity->h / 2);

	blitAtlasImage(entity->atlasImage, x, y, 0, SDL_FLIP_NONE);
}

static void drawSelectedEnt(void)
{
	int x, y;
	Door *d;
	Platform *p;

	if (selectedEntity != NULL)
	{
		x = ((app.mouse.x / 8) * 8) + world.camera.x;
		y = ((app.mouse.y / 8) * 8) + world.camera.y;

		if (!usingEndpoint)
		{
			removeFromQuadtree(selectedEntity, &world.quadtree);

			selectedEntity->x = x;
			selectedEntity->y = y;

			selectedEntity->cx = selectedEntity->x + (selectedEntity->w / 2);
			selectedEntity->cy = selectedEntity->y + (selectedEntity->h / 2);

			addToQuadtree(selectedEntity, &world.quadtree);

			if (selectedEntity->type == ET_DOOR || selectedEntity->type == ET_HORIZONTAL_DOOR)
			{
				d = (Door*)selectedEntity->data;

				d->sx = x;
				d->sy = y;
			}

			if (selectedEntity->type == ET_PLATFORM)
			{
				p = (Platform*)selectedEntity->data;

				p->sx = x;
				p->sy = y;
			}
		}
		else
		{
			if (selectedEntity->type == ET_DOOR || selectedEntity->type == ET_HORIZONTAL_DOOR)
			{
				d = (Door*)selectedEntity->data;

				d->ex = x;
				d->ey = y;
			}

			if (selectedEntity->type == ET_PLATFORM)
			{
				p = (Platform*)selectedEntity->data;

				p->ex = x;
				p->ey = y;
			}

			drawText(x + (selectedEntity->w / 2) - world.camera.x, y - 32 - world.camera.y, 32, TEXT_CENTER, app.colors.white, "%d,%d", x, y);
		}
	}
}

static void drawInfo(void)
{
	Entity *e;
	Door *d;
	int x, y, numEnts, keys, keyDoors, remotes, remoteDoors;

	x = ((app.mouse.x + world.camera.x) / TILE_SIZE) * TILE_SIZE;
	y = ((app.mouse.y + world.camera.y) / TILE_SIZE) * TILE_SIZE;

	drawRect(0, 0, SCREEN_WIDTH, 30, 0, 0, 0, 192);

	drawText(10, 0, 32, TEXT_LEFT, app.colors.white, "Stage: %d", stage->id);

	drawText(210, 0, 32, TEXT_LEFT, app.colors.white, "Pos: %d,%d", x, y);

	numEnts = keys = keyDoors = remotes = remoteDoors = 0;

	for (e = stage->entityHead.next ; e != NULL ; e = e->next)
	{
		numEnts++;

		keys += (strcmp(e->typeName, "key") == 0) ? 1 : 0;
		remotes += (strcmp(e->typeName, "trafficLight") == 0 || strcmp(e->typeName, "piggyBank") == 0) ? 1 : 0;

		if (strcmp(e->typeName, "door") == 0 || strcmp(e->typeName, "horizontalDoor") == 0)
		{
			d = (Door*)e->data;

			if (d->requires == DR_KEY)
			{
				drawText(e->cx - world.camera.x, e->y - 32 - world.camera.y, 32, TEXT_CENTER, app.colors.white, "(key)");

				keyDoors++;
			}
			else if (d->requires == DR_REMOTE)
			{
				remoteDoors++;
			}
		}

		if (mode == MODE_PICK && collision(app.mouse.x + world.camera.x, app.mouse.y + world.camera.y, 1, 1, e->x, e->y, e->w, e->h))
		{
			drawText(e->cx - world.camera.x, e->y - 32 - world.camera.y, 32, TEXT_CENTER, app.colors.white, "%d,%d", (int)e->x, (int)e->y);
		}
		else if (strlen(e->name) > 0)
		{
			drawText(e->cx - world.camera.x, e->y - 32 - world.camera.y, 32, TEXT_CENTER, app.colors.white, e->name);
		}
	}

	drawText(410, 0, 32, TEXT_LEFT, app.colors.white, "Ents: %d", numEnts);

	drawText(610, 0, 32, TEXT_LEFT, app.colors.white, "Key: %d (%d)", keys, keyDoors);

	drawText(810, 0, 32, TEXT_LEFT, app.colors.white, "Remote: %d (%d)", remotes, remoteDoors);

	if (showControls)
	{
		drawControls();
	}
}

/* barra in basso con i controlli: senza questa non si capiva come si usa l'editor.
 * Il testo e' su piu righe con font 20 perche le stringhe lunghe venivano
 * tagliate ai bordi dello schermo (1280px) con font 24. */
static void drawControls(void)
{
	const char *modeName;

	switch (mode)
	{
		case MODE_TILE:
			modeName = "TILE";
			break;

		case MODE_ENT:
			modeName = "ENTITY";
			break;

		default:
			modeName = "PICK/MOVE";
			break;
	}

	drawRect(0, SCREEN_HEIGHT - 84, SCREEN_WIDTH, 84, 0, 0, 0, 192);

	drawText(10, SCREEN_HEIGHT - 84, 20, TEXT_LEFT, app.colors.white, "Modalita: %s  (%s=tile %s=entita %s=sposta)", modeName,
		controlKeyName(CONTROL_MODE_TILE), controlKeyName(CONTROL_MODE_ENT), controlKeyName(CONTROL_MODE_PICK));

	if (mode == MODE_TILE)
	{
		drawText(10, SCREEN_HEIGHT - 56, 20, TEXT_LEFT, app.colors.white, "Tile: %d  (rotellina=cambia, SX=piazza, DX=cancella)", tile);
		drawText(10, SCREEN_HEIGHT - 28, 20, TEXT_LEFT, app.colors.white, "%s/%s=riempi zona", controlKeyName(CONTROL_FLOOD_FILL), controlKeyName(CONTROL_FLOOD_CLEAR));
	}
	else if (mode == MODE_ENT)
	{
		drawText(10, SCREEN_HEIGHT - 56, 20, TEXT_LEFT, app.colors.white, "Entita: %s  (rotellina=cambia, SX=crea, DX=elimina)", entity->typeName);
	}
	else
	{
		drawText(10, SCREEN_HEIGHT - 56, 20, TEXT_LEFT, app.colors.white, "SX=prendi/posa, DX=inverti");
		drawText(10, SCREEN_HEIGHT - 28, 20, TEXT_LEFT, app.colors.white, "endpoint porte/piattaforme trascinabili");
	}

	/* i nomi dei tasti vengono dalla configurazione salvata dall'utente:
	 * cosi su Anbernic (pochi tasti) si vedono i tasti realmente usati */
	drawText(660, SCREEN_HEIGHT - 84, 20, TEXT_LEFT, app.colors.white, "%s=camera  %s=salva  %s/%s=stage prec/succ",
		controlKeyName(CONTROL_UP), controlKeyName(CONTROL_USE), controlKeyName(CONTROL_FIRE), controlKeyName(CONTROL_MAP));
	drawText(660, SCREEN_HEIGHT - 56, 20, TEXT_LEFT, app.colors.white, "%s/%s/%s=tile/ent/pick  %s=luci",
		controlKeyName(CONTROL_MODE_TILE), controlKeyName(CONTROL_MODE_ENT), controlKeyName(CONTROL_MODE_PICK), controlKeyName(CONTROL_TOGGLE_LIGHTS));
	drawText(660, SCREEN_HEIGHT - 28, 20, TEXT_LEFT, app.colors.white, "TAB=nascondi aiuti  %s=salva ed esci", controlKeyName(CONTROL_PAUSE));
}

static void drawLights(void)
{
	SDL_SetRenderTarget(app.renderer, app.lightMap);

	drawEntityLights();

	drawMapLights();

	if (entity->drawLight)
	{
		self = entity;

		self->drawLight();
	}

	SDL_SetRenderTarget(app.renderer, app.backBuffer);
}

static void draw(void)
{
	if (showControlsMenu)
	{
		drawControlsMenu();

		return;
	}

	drawEntities(1);
	drawMap(1);

	drawEntities(0);
	drawMap(0);

	for (self = stage->entityHead.next ; self != NULL ; self = self->next)
	{
		if (self->type == ET_PLATFORM || self->type == ET_DOOR || self->type == ET_HORIZONTAL_DOOR)
		{
			self->draw();
		}
	}

	if (!app.dev.disableLights)
	{
		drawLights();

		drawLightMap();
	}

	switch (mode)
	{
		case MODE_TILE:
			drawCurrentTile();
			break;

		case MODE_ENT:
			drawCurrentEnt();
			break;

		case MODE_PICK:
			drawSelectedEnt();
			break;
	}

	drawInfo();
}

/* defaults */
static void loadTiles(void)
{
	int i;
	char filename[MAX_FILENAME_LENGTH];

	for (i = 1 ; i < MAX_TILES ; i++)
	{
		sprintf(filename, "gfx/tiles/%d.png", i);

		world.tiles[i] = getAtlasImage(filename, 0);
	}
}

static void centreOnPlayer(void)
{
	Entity *e;

	for (e = stage->entityHead.next ; e != NULL ; e = e->next)
	{
		if (e->type == ET_PLAYER)
		{
			world.camera.x = e->x;
			world.camera.y = e->y;

			world.camera.x -= SCREEN_WIDTH / 2;
			world.camera.y -= SCREEN_HEIGHT / 2;

			world.camera.x /= TILE_SIZE;
			world.camera.y /= TILE_SIZE;

			world.camera.x *= TILE_SIZE;
			world.camera.y *= TILE_SIZE;
		}

		e->flags &= ~EF_INVISIBLE;
	}
}

static void tryLoadStage(int n)
{
	int x, y;

	stage = getStage(n);

	if (stage == NULL)
	{
		stage = malloc(sizeof(Stage));

		if (stage == NULL)
		{
			return;
		}

		memset(stage, 0, sizeof(Stage));
		world.stagesHead.next = stage;

		stage->id = n;
		stage->entityTail = &stage->entityHead;
	}

	initStage(n, WIPE_NONE);

	printf("Bounds: %d,%d %d,%d\n", stage->bounds.x, stage->bounds.y, stage->bounds.w, stage->bounds.h);

	for (y = 1 ; y < MAP_HEIGHT ; y++)
	{
		for (x = 0 ; x < MAP_WIDTH ; x++)
		{
			if (stage->map[x][y] == 1 && stage->map[x][y - 1] == 0)
			{
				stage->map[x][y] = 5;
			}
		}
	}
}

static void resaveAll(void)
{
	Stage *s;

	for (s = world.stagesHead.next ; s != NULL ; s = s->next)
	{
		stage = s;

		save();
	}

	exit(0);
}

static void handleCommandLine(int argc, char *argv[])
{
	int i;

	for (i = 1 ; i < argc ; i++)
	{
		if (strcmp(argv[i], "-stage") == 0)
		{
			tryLoadStage(atoi(argv[i + 1]));
		}

		if (strcmp(argv[i], "-resave") == 0)
		{
			resaveAll();
		}
	}
}

int main(int argc, char *argv[])
{
	long then;
	float remainder;

	memset(&app, 0, sizeof(App));
	app.texturesTail = &app.texturesHead;
	app.dev.editor = 1;
	app.dev.disableLights = 1;

	tile = 1;
	cameraTimer = 0;
	mode = MODE_TILE;
	entIndex = 0;
	selectedEntity = NULL;

	nodeListTail = &nodeListHead;

	initLookups();

	initSDL();

	atexit(cleanup);

	SDL_ShowCursor(1);

	initGameSystem();

	/* il mapping tasti del map editor e' indipendente da quello di gioco:
	 * viene caricato dal suo file (o default) e salvato alla chiusura del menù */
	loadEditorControls();

	loadAllStages();

	handleCommandLine(argc, argv);

	entities = initAllEnts(&numEnts);
	entity = entities[0];

	loadTiles();

	centreOnPlayer();

	then = SDL_GetTicks();

	remainder = 0;

	while (1)
	{
		prepareScene();

		doInput();

		logic();

		draw();

		presentScene();

		capFrameRate(&then, &remainder);
	}

	return 0;
}

static void capFrameRate(long *then, float *remainder)
{
	long wait, frameTime;

	wait = 16 + *remainder;

	*remainder -= (int)*remainder;

	frameTime = SDL_GetTicks() - *then;

	wait -= frameTime;

	if (wait < 1)
	{
		wait = 1;
	}

	SDL_Delay(wait);

	*remainder += 0.667;

	*then = SDL_GetTicks();
}
