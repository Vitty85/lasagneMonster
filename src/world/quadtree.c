/*
Copyright (C) 2018 Parallel Realities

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

#include "quadtree.h"

static int getIndex(Quadtree *root, int x, int y, int w, int h);
static void removeEntity(Entity *e, Quadtree *root);
static void getAllEntsWithinNode(int x, int y, int w, int h, Entity **candidates, Entity *ignore, Quadtree *root);
static void destroyQuadtreeNode(Quadtree *root);
static void clearQuadtreeNode(Quadtree *root);
static void resizeQTEntCapacity(Quadtree *root);

static int cIndex;
static int cCapacity;
static int totalDepth;
static int numCells;

void initQuadtree(Quadtree *root)
{
	Quadtree *node;
	int i, w, h;

	/* entire map */
	if (root->depth == 0)
	{
		root->w = MAP_WIDTH * TILE_SIZE;
		root->h = MAP_HEIGHT * TILE_SIZE;
		root->capacity = QT_INITIAL_CAPACITY;
		root->ents = malloc(sizeof(Entity*) * root->capacity);
		memset(root->ents, 0, sizeof(Entity*) * root->capacity);

		totalDepth = 0;
		numCells = 0;

		cIndex = 0;
		cCapacity = QT_INITIAL_CAPACITY;
	}

	w = root->w / 2;
	h = root->h / 2;

	if (w > QT_CELL_SIZE || h > QT_CELL_SIZE)
	{
		for (i = 0 ; i < 4 ; i++)
		{
			node = malloc(sizeof(Quadtree));
			memset(node, 0, sizeof(Quadtree));
			root->node[i] = node;

			node->depth = root->depth + 1;
			node->capacity = QT_INITIAL_CAPACITY;
			node->ents = malloc(sizeof(Entity*) * node->capacity);
			memset(node->ents, 0, sizeof(Entity*) * node->capacity);

			totalDepth = MAX(node->depth, totalDepth);
			numCells++;

			switch (i)
			{
				case 0:
					node->x = root->x;
					node->y = root->y;
					node->w = w;
					node->h = h;
					break;

				case 1:
					node->x = root->x + w;
					node->y = root->y;
					node->w = w;
					node->h = h;
					break;

				case 2:
					node->x = root->x;
					node->y = root->y + h;
					node->w = w;
					node->h = h;
					break;

				default:
					node->x = root->x + w;
					node->y = root->y + h;
					node->w = w;
					node->h = h;
					break;
			}

			initQuadtree(node);
		}
	}

	if (root->depth == 0)
	{
		SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_DEBUG, "Quadtree: [totalDepth = %d, numCells = %d, memory = %llukb]\n", totalDepth, numCells, (unsigned long long)((sizeof(Quadtree) * numCells) / 1024));
	}
}

void addToQuadtree(Entity *e, Quadtree *root)
{
	int index;

	root->addedTo = 1;

	if (root->node[0])
	{
		index = getIndex(root, e->x, e->y, e->w, e->h);

		if (index != -1)
		{
			addToQuadtree(e, root->node[index]);
			return;
		}
	}

	if (root->numEnts == root->capacity)
	{
		resizeQTEntCapacity(root);
	}

	root->ents[root->numEnts++] = e;
}

static void resizeQTEntCapacity(Quadtree *root)
{
	int n;

	n = root->capacity + QT_INITIAL_CAPACITY;

	SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_DEBUG, "Resizing QT node: %d -> %d", root->capacity, n);

	root->ents = resize(root->ents, sizeof(Entity*) * root->capacity, sizeof(Entity*) * n);
	root->capacity = n;
}

static int getIndex(Quadtree *root, int x, int y, int w, int h)
{
	int index, verticalMidpoint, horizontalMidpoint, topQuadrant, bottomQuadrant;

	index = -1;

	verticalMidpoint = root->x + (root->w / 2);
	horizontalMidpoint = root->y + (root->h / 2);

	/*
	 * Un'entita' va assegnata a un singolo nodo foglia solo se e'
	 * COMPLETAMENTE dentro quel quadrante. La versione precedente
	 * usava condizioni non simmetriche (es. bottomQuadrant = y >
	 * horizontalMidpoint senza controllare il bordo inferiore), con
	 * il risultato che entita' che attraversano un confine o che si
	 * trovano vicino ai bordi non venivano assegnate a nessun nodo e
	 * restavano "persi" nel quadtree: non disegnate ne' collise.
	 */
	topQuadrant = (y + h <= horizontalMidpoint);
	bottomQuadrant = (y >= horizontalMidpoint);

	if (x + w <= verticalMidpoint)
	{
		if (topQuadrant)
		{
			index = 0;
		}
		else if (bottomQuadrant)
		{
			index = 2;
		}
	}
	else if (x >= verticalMidpoint)
	{
		if (topQuadrant)
		{
			index = 1;
		}
		else if (bottomQuadrant)
		{
			index = 3;
		}
	}

	return index;
}

void removeFromQuadtree(Entity *e, Quadtree *root)
{
	int index;

	if (root->addedTo)
	{
		if (root->node[0])
		{
			/*
			 * L'entita' potrebbe essere stata spostata da un nodo
			 * foglia a un altro (o alla radice) tra add e remove:
			 * getIndex() usa la posizione ATTUALE, quindi non basta
			 * scendere solo nel nodo corrente. Per evitare che
			 * entita' morte o free()ate restino "fantasma" nei nodi
			 * figli (che causano collisioni spurie e crash), cerchiamo
			 * in tutti i figli e nella radice.
			 *
			 * NOTA: una discesa "selettiva" (solo nei figli che
			 * contengono l'entita') sembrerebbe piu' economica ma e'
			 * SBAGLIATA: un'entita' free()ata puo' avere x/y/w/h
			 * spazzatura e non "contenere" in nessun figlio, restando
			 * comunque nel quadtree (fantasma -> SIGSEGV in draw).
			 * La visita di tutti i figli e' l'unica corretta.
			 */
			for (index = 0 ; index < 4 ; index++)
			{
				removeFromQuadtree(e, root->node[index]);
			}
		}

		removeEntity(e, root);

		if (root->numEnts == 0)
		{
			root->addedTo = 0;

			if (root->node[0])
			{
				root->addedTo = root->node[0]->addedTo || root->node[1]->addedTo || root->node[2]->addedTo || root->node[3]->addedTo;
			}
		}
	}
}

static void removeEntity(Entity *e, Quadtree *root)
{
	int i, j;

	/*
	 * CRASH FIX (heap-use-after-free segnalato da ASAN): la
	 * compattazione deve scorrere SOLO fino a numEnts, non fino a
	 * capacity. Scorrendo fino a capacity si raccoglievano anche i
	 * residui oltre numEnts (puntatori gia' rimossi in precedenza,
	 * eventualmente free()ati): al passo successivo venivano
	 * "risorti" dentro numEnts e restituiti da getAllEntsWithin.
	 *
	 * Esempio con nodo [A, B, C] (C = proiettile):
	 *   rimuovi B -> [A, C, C-residuo]  numEnts=2
	 *   rimuovi C -> [A, C, C, C]       numEnts=1   (C freeato!)
	 *   rimuovi A -> [C, C, ...]        numEnts=2   (C risorto)
	 * Il proiettile freeato tornava cosi' nei candidates e
	 * isAlive()/touch() leggevano memoria deallocata -> SIGSEGV.
	 *
	 * Iterando solo su [0, numEnts) la coda oltre numEnts viene
	 * ignorata e non puo' piu' risorgere.
	 */
	for (i = 0, j = 0 ; i < root->numEnts ; i++)
	{
		if (root->ents[i] != e)
		{
			root->ents[j++] = root->ents[i];
		}
	}

	root->numEnts = j;

	/*
	 * PERFORMANCE: il qsort qui era un no-op costoso. Il comparatore
	 * entityComparator restituisce 0 per due entita' non-NULL (e 1/-1
	 * solo per i NULL, ormai assenti dopo la compattazione), quindi
	 * l'ordinamento non cambiava mai l'ordine degli elementi ma
	 * costava O(n log n) PER OGNI RIMOZIONE. Le rimozioni avvengono
	 * ~2 volte per entita' per frame (doEntities) piu' quelle delle
	 * collisioni (moveToEntities): su SoC lenti (Anbernic) questo
	 * pesava parecchio. Rimosso del tutto.
	 */
}

Entity **getAllEntsWithin(int x, int y, int w, int h, Entity **candidates, Entity *ignore)
{
	cIndex = 0;

	memset(candidates, 0, sizeof(Entity*) * MAX_QT_CANDIDATES);

	getAllEntsWithinNode(x, y, w, h, candidates, ignore, &world.quadtree);

	return candidates;
}

static void getAllEntsWithinNode(int x, int y, int w, int h, Entity **candidates, Entity *ignore, Quadtree *root)
{
	int i;

	if (root->addedTo)
	{
		if (root->node[0])
		{
			/*
			 * Visita TUTTI i nodi figli il cui rettangolo interseca
			 * l'area richiesta. La versione precedente scendeva in un
			 * solo nodo (getIndex): se l'area attraversava piu'
			 * quadranti (es. camera 1280x720 che copre piu' di un
			 * QT_CELL_SIZE=128) le entita' negli altri nodi non
			 * venivano mai trovate: sparivano da disegno e collisioni.
			 */
			for (i = 0 ; i < 4 ; i++)
			{
				if (x < root->node[i]->x + root->node[i]->w &&
				    x + w > root->node[i]->x &&
				    y < root->node[i]->y + root->node[i]->h &&
				    y + h > root->node[i]->y)
				{
					getAllEntsWithinNode(x, y, w, h, candidates, ignore, root->node[i]);
				}
			}
		}

		for (i = 0 ; i < root->numEnts ; i++)
		{
			if (root->ents[i] == ignore)
			{
				continue;
			}

			/*
			 * Deduplica: se l'entita' e' gia' stata raccolta da un
			 * altro nodo (duplicato nel quadtree) non aggiungerla di
			 * nuovo. I duplicati saturavano il buffer dei candidati
			 * (MAX_QT_CANDIDATES) facendo sparire entita' reali da
			 * disegno e collisioni.
			 */
			if (cIndex > 0 && root->ents[i] == candidates[cIndex - 1])
			{
				continue;
			}

			if (cIndex < MAX_QT_CANDIDATES)
			{
				candidates[cIndex++] = root->ents[i];
			}
			else
			{
				/*
				 * Overflow del buffer dei candidati: invece di uscire
				 * (exit(1)) logghiamo un warning e continuiamo. Il
				 * peggior caso e' che alcune entita' non vengano
				 * disegnate/collise in questo frame, ma il gioco
				 * non muore.
				 */
				static int warned = 0;

				if (!warned)
				{
					SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_WARN, "Quadtree candidate space full (%d), skipping extra entities", MAX_QT_CANDIDATES);
					warned = 1;
				}

				break;
			}
		}
	}
}

void destroyQuadtree(void)
{
	destroyQuadtreeNode(&world.quadtree);

	memset(&world.quadtree, 0, sizeof(Quadtree));
}

/*
 * Svuota il quadtree senza liberare la memoria dei nodi: azzera
 * numEnts e addedTo in ogni nodo ricorsivamente. Serve per
 * ricostruire il quadtree dalla lista della stage (doEntities)
 * eliminando i puntatori fantasma (entita' free()ate) che
 * removeFromQuadtree puo' trattenere quando il flag addedTo e'
 * incoerente o l'entita' e' duplicata in piu' nodi.
 */
void clearQuadtree(void)
{
	clearQuadtreeNode(&world.quadtree);
}

static void clearQuadtreeNode(Quadtree *root)
{
	int i;

	root->numEnts = 0;
	root->addedTo = 0;

	if (root->node[0])
	{
		for (i = 0 ; i < 4 ; i++)
		{
			clearQuadtreeNode(root->node[i]);
		}
	}
}

static void destroyQuadtreeNode(Quadtree *root)
{
	int i;

	free(root->ents);

	root->ents = NULL;

	if (root->node[0])
	{
		for (i = 0 ; i < 4 ; i++)
		{
			destroyQuadtreeNode(root->node[i]);

			free(root->node[i]);

			root->node[i] = NULL;
		}
	}
}

/*
 * entityComparator rimossa: era usata solo dal qsort in removeEntity,
 * che e' stato eliminato (ordinamento no-op costoso O(n log n) a ogni
 * rimozione dal quadtree).
 */
