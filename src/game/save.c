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

#include "save.h"
#include <time.h>

static void saveGameData(cJSON *root);
static void saveStages(cJSON *root);
static void saveMap(Stage *s, cJSON *root);
static void saveEntities(Stage *s, cJSON *root);
static void saveStats(cJSON *root);
static void saveMeta(cJSON *root);

void saveGame(int slot)
{
	char filename[MAX_PATH_LENGTH], *out;
	cJSON *root;

	if (slot < 1 || slot > SAVE_SLOT_COUNT)
	{
		slot = 1;
	}

	game.currentSlot = slot;

	sprintf(filename, "%s/" SAVE_FILENAME_FMT, app.saveDir, slot);

	SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_INFO, "Saving game '%s' ...", filename);

	root = cJSON_CreateObject();

	saveGameData(root);

	saveStages(root);

	saveStats(root);

	saveMeta(root);

	if (!writeFile(filename, out = cJSON_Print(root)))
	{
		SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_CRITICAL, "Failed to save game '%s'", filename);
	}

	cJSON_Delete(root);

	free(out);
}

/* Restituisce 1 se il salvataggio nello slot esiste */
int saveSlotExists(int slot)
{
	char filename[MAX_PATH_LENGTH];

	if (slot < 1 || slot > SAVE_SLOT_COUNT)
	{
		return 0;
	}

	sprintf(filename, "%s/" SAVE_FILENAME_FMT, app.saveDir, slot);

	return fileExists(filename);
}

/* Cancella il salvataggio nello slot */
void deleteSaveSlot(int slot)
{
	char filename[MAX_PATH_LENGTH];

	if (slot < 1 || slot > SAVE_SLOT_COUNT)
	{
		return;
	}

	sprintf(filename, "%s/" SAVE_FILENAME_FMT, app.saveDir, slot);

	deleteFile(filename);
}

static void saveGameData(cJSON *root)
{
	cJSON *gameJSON;

	gameJSON = cJSON_CreateObject();

	cJSON_AddNumberToObject(gameJSON, "stageId", game.stageId);
	cJSON_AddNumberToObject(gameJSON, "coins", game.coins);
	cJSON_AddNumberToObject(gameJSON, "keys", game.keys);
	cJSON_AddNumberToObject(gameJSON, "time", game.time);

	cJSON_AddItemToObject(root, "game", gameJSON);
}

static void saveStages(cJSON *root)
{
	Stage *s;
	cJSON *stagesJSON, *stageJSON;

	stagesJSON = cJSON_CreateArray();

	for (s = world.stagesHead.next ; s != NULL ; s = s->next)
	{
		stageJSON = cJSON_CreateObject();

		cJSON_AddNumberToObject(stageJSON, "id", s->id);
		cJSON_AddNumberToObject(stageJSON, "visited", s->visited);
		cJSON_AddNumberToObject(stageJSON, "x", s->x);
		cJSON_AddNumberToObject(stageJSON, "y", s->y);

		saveEntities(s, stageJSON);

		saveMap(s, stageJSON);

		cJSON_AddItemToArray(stagesJSON, stageJSON);
	}

	cJSON_AddItemToObject(root, "stages", stagesJSON);
}

static void saveEntities(Stage *s, cJSON *root)
{
	Entity *e;
	cJSON *entityJSON, *entitiesJSON;

	entitiesJSON = cJSON_CreateArray();

	for (e = s->entityHead.next ; e != NULL ; e = e->next)
	{
		if (!(e->flags & EF_TRANSIENT))
		{
			self = e;

			entityJSON = cJSON_CreateObject();

			cJSON_AddStringToObject(entityJSON, "type", e->typeName);
			cJSON_AddStringToObject(entityJSON, "name", e->name);
			cJSON_AddNumberToObject(entityJSON, "x", e->x);
			cJSON_AddNumberToObject(entityJSON, "y", e->y);
			cJSON_AddStringToObject(entityJSON, "facing", getLookupName("FACING_", e->facing));

			if (e->save)
			{
				e->save(entityJSON);
			}

			cJSON_AddItemToArray(entitiesJSON, entityJSON);
		}
	}

	cJSON_AddItemToObject(root, "entities", entitiesJSON);
}

static void saveMap(Stage *s, cJSON *root)
{
	int x, y;
	size_t dLen;
	unsigned long eLen, cLen;
	char *buff, *cData;
	cJSON *mapJSON;

	/* Nota: non usiamo open_memstream (non esiste su mingw-w64 e il fallback
	 * a tmpfile() non popola il buffer, causando un crash in compressData).
	 * Serializziamo la mappa direttamente in un buffer allocato: ogni tile
	 * occupa al massimo 11 caratteri (es. "-2147483648 "). */
	buff = malloc((MAP_WIDTH * MAP_HEIGHT * 12) + 1);

	if (buff == NULL)
	{
		return;
	}

	dLen = 0;

	for (y = 0 ; y < MAP_HEIGHT ; y++)
	{
		for (x = 0 ; x < MAP_WIDTH ; x++)
		{
			dLen += (size_t) sprintf(buff + dLen, "%d ", s->map[x][y]);
		}
	}

	cData = compressData(buff, &eLen, &cLen);

	mapJSON = cJSON_CreateObject();

	cJSON_AddStringToObject(mapJSON, "data", cData);
	cJSON_AddNumberToObject(mapJSON, "eLen", eLen);
	cJSON_AddNumberToObject(mapJSON, "cLen", cLen);
	cJSON_AddNumberToObject(mapJSON, "dLen", dLen);

	cJSON_AddItemToObject(root, "map", mapJSON);

	free(buff);

	free(cData);
}

static void saveStats(cJSON *root)
{
	cJSON *statsJSON, *statJSON;
	int i;

	statsJSON = cJSON_CreateArray();

	for (i = 0 ; i < STAT_MAX ; i++)
	{
		statJSON = cJSON_CreateObject();

		cJSON_AddStringToObject(statJSON, "key", getLookupName("STAT_", i));
		cJSON_AddNumberToObject(statJSON, "value", game.stats[i]);

		cJSON_AddItemToArray(statsJSON, statJSON);
	}

	cJSON_AddItemToObject(root, "stats", statsJSON);
}

/* Metadata dello slot: stage corrente, tempo di gioco e timestamp unix */
static void saveMeta(cJSON *root)
{
	cJSON *metaJSON;

	metaJSON = cJSON_CreateObject();

	cJSON_AddNumberToObject(metaJSON, "stageId", game.stageId);
	cJSON_AddNumberToObject(metaJSON, "time", game.time);
	cJSON_AddNumberToObject(metaJSON, "timestamp", (long)time(NULL));

	cJSON_AddItemToObject(root, "meta", metaJSON);
}

/* used by map editor */
void saveStage(const char *filename)
{
	char *out;
	cJSON *root;

	root = cJSON_CreateObject();

	cJSON_AddNumberToObject(root, "id", stage->id);
	cJSON_AddNumberToObject(root, "visited", stage->visited);
	cJSON_AddNumberToObject(root, "x", stage->x);
	cJSON_AddNumberToObject(root, "y", stage->y);

	saveEntities(stage, root);

	saveMap(stage, root);

	out = cJSON_Print(root);

	writeFile(filename, out);

	cJSON_Delete(root);

	free(out);
}
