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

#include "load.h"

static void loadGameData(cJSON *root);
static void loadStages(cJSON *root);
static void loadStats(cJSON *root);

/* Costruisce il path completo del file di salvataggio per lo slot indicato.
 * Lo slot è 1-based (1..SAVE_SLOT_COUNT). */
static void getSlotFilename(char *filename, int slot)
{
	if (slot < 1)
	{
		slot = 1;
	}

	if (slot > SAVE_SLOT_COUNT)
	{
		slot = SAVE_SLOT_COUNT;
	}

	sprintf(filename, "%s/" SAVE_FILENAME_FMT, app.saveDir, slot);
}

/* Retrocompatibilita': se esiste il vecchio game.json e non esiste ancora
 * save1.json, lo rinomina in save1.json (migrazione automatica). */
static void migrateOldSave(void)
{
	char oldPath[MAX_PATH_LENGTH], newPath[MAX_PATH_LENGTH];

	sprintf(oldPath, "%s/%s", app.saveDir, SAVE_FILENAME);
	sprintf(newPath, "%s/" SAVE_FILENAME_FMT, app.saveDir, 1);

	if (fileExists(oldPath) && !fileExists(newPath))
	{
		if (rename(oldPath, newPath) == 0)
		{
			SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_INFO,
				"Migrated old save '%s' to '%s'", oldPath, newPath);
		}
		else
		{
			SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_WARN,
				"Failed to migrate old save '%s'", oldPath);
		}
	}
}

void loadGame(int slot)
{
	char filename[MAX_PATH_LENGTH], *json;
	cJSON *root;

	migrateOldSave();

	destroyGame();

	initGame();

	getSlotFilename(filename, slot);

	json = readFile(filename);

	if (json == NULL)
	{
		SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_ERROR,
			"Could not read save file '%s'", filename);

		return;
	}

	root = cJSON_Parse(json);

	if (root == NULL)
	{
		SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_ERROR,
			"Could not parse save file '%s'", filename);

		free(json);

		return;
	}

	loadGameData(cJSON_GetObjectItem(root, "game"));

	loadStages(cJSON_GetObjectItem(root, "stages"));

	loadStats(cJSON_GetObjectItem(root, "stats"));

	game.currentSlot = slot;

	free(json);

	cJSON_Delete(root);
}

static void loadGameData(cJSON *root)
{
	game.stageId = cJSON_GetObjectItem(root, "stageId")->valueint;
	game.coins = cJSON_GetObjectItem(root, "coins")->valueint;
	game.keys = cJSON_GetObjectItem(root, "keys")->valueint;
	game.time = cJSON_GetObjectItem(root, "time")->valueint;
}

static void loadStages(cJSON *root)
{
	cJSON *node;

	for (node = root->child ; node != NULL ; node = node->next)
	{
		loadStageData(node);
	}
}

static void loadStats(cJSON *root)
{
	cJSON *node, *key, *value;
	unsigned long index;

	if (root == NULL)
	{
		return;
	}

	for (node = root->child ; node != NULL ; node = node->next)
	{
		key = cJSON_GetObjectItem(node, "key");
		value = cJSON_GetObjectItem(node, "value");

		if (key == NULL || value == NULL || key->valuestring == NULL)
		{
			continue;
		}

		index = lookup(key->valuestring);

		if (index < STAT_MAX)
		{
			game.stats[index] = value->valueint;
		}
	}
}
