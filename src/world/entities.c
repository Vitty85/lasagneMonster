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

#include "entities.h"

static void move(Entity *e);
static void clipToMap(Entity *e);
static int push(Entity *e, float dx, float dy);
static void moveToWorld(Entity *e, float dx, float dy);
static void moveToEntities(Entity *e, float dx, float dy, Entity **candidates, int background);
static int canPush(Entity *e, Entity *other);
static int entityComparator(const void *a, const void *b);
static int entityInStage(Entity *e);
static int isAlive(Entity *e);

static Entity deadListHead, *deadListTail;

void initEntities(cJSON *root)
{
	memset(&deadListHead, 0, sizeof(Entity));
	deadListTail = &deadListHead;

	loadEntities(cJSON_GetObjectItem(root, "entities"));
}

void doEntities(void)
{
	Entity *e, *prev;

	prev = &stage->entityHead;

	app.dev.collisions = app.dev.ents = 0;

	for (e = stage->entityHead.next ; e != NULL ; e = e->next)
	{
		removeFromQuadtree(e, &world.quadtree);

		app.dev.ents++;

		self = e;

		if (e->tick)
		{
			e->tick();
		}

		if (!(e->flags & EF_STATIC))
		{
			move(e);
		}

		e->cx = e->x + (e->w / 2);
		e->cy = e->y + (e->h / 2);

		if (e->alive != ALIVE_DEAD)
		{
			addToQuadtree(e, &world.quadtree);
		}
		else
		{
			/*
			 * CRASH FIX (SIGBUS/SIGSEGV dopo l'uccisione di un nemico):
			 * e->die() spawna pusBalls/monete (spawnEntity -> addToQuadtree)
			 * e puo' collidere con entita' ancora nel quadtree. Se l'entita'
			 * morente e' ancora presente nel quadtree, le touch() delle nuove
			 * entita' possono raggiungerla e, nel ramo EF_DELETE, questa viene
			 * free()ata: da quel momento e' un puntatore fantasma nel quadtree
			 * (draw/drawLight/collisioni su memoria deallocata -> SIGBUS su ARM).
			 * Rimuovendola PRIMA di die() il fantasma non puo' piu' formarsi.
			 */
			removeFromQuadtree(e, &world.quadtree);

			if (e->die)
			{
				e->die();
			}

			if (e == stage->entityTail)
			{
				stage->entityTail = prev;
			}

			prev->next = e->next;

			/* L'entita' esce dalla lista della stage: il flag viene
			 * azzerato perche' entityInStage() e' ora O(1). */
			e->inStage = 0;

			/* add to dead list */
			if (!(e->flags & EF_DELETE))
			{
				deadListTail->next = e;
				deadListTail = e;
				deadListTail->next = NULL;
			}
			else
			{
				/* Se l'entita' liberata e' il player, azzera world.player
				 * per evitare dangling pointer (use-after-free) che
				 * causerebbero SIGSEGV nelle touch() dei mostri. */
				if (e == world.player)
				{
					world.player = NULL;
				}

				/*
				 * CRASH FIX (use-after-free su e->riding): altre entita'
				 * possono avere riding == e (es. rider su una piattaforma).
				 * Se e viene free()ata, move() (e->riding->dy) e la
				 * seconda passata di doEntities() (push su e->riding->dx)
				 * leggerebbero memoria gia' deallocata. Azzeriamo il
				 * riferimento prima di liberare l'entita'.
				 */
				for (Entity *o = stage->entityHead.next ; o != NULL ; o = o->next)
				{
					if (o->riding == e)
					{
						o->riding = NULL;
					}
				}

				/*
				 * CRASH FIX: l'entita' puo' essere ancora presente nel
				 * quadtree (aggiunta da moveToEntities/dropToFloor o
				 * riaggiunta durante la push() ricorsiva). Se viene
				 * free()ata senza rimozione diventa un puntatore
				 * fantasma: la memoria liberata, riutilizzata dal
				 * malloc, contiene spazzatura non-NULL sia in drawLight
				 * che in inStage, quindi la guardia di drawEntityLights
				 * passa e viene invocato un puntatore spazzatura
				 * (SIGSEGV in self->drawLight()).
				 */
				removeFromQuadtree(e, &world.quadtree);

				if (e->data)
				{
					free(e->data);
				}

				free(e);
			}

			e = prev;
		}

		prev = e;
	}

	/*
	 * Seconda passata: spinta dei rider e clip ai confini della
	 * mappa. Il quadtree contiene ancora tutte le entita' della
	 * prima passata (a meno di quelle morte durante la push(),
	 * scartate da isAlive in moveToEntities), quindi le collisioni
	 * della spinta sono complete come nel codice originale.
	 */
	for (e = stage->entityHead.next ; e != NULL ; e = e->next)
	{
		if (e->riding != NULL)
		{
			push(e, e->riding->dx, 0);
		}

		if (!(e->flags & (EF_NO_WORLD_CLIP|EF_NO_MAP_BOUNDS)))
		{
			clipToMap(e);
		}
	}

	/*
	 * CRASH FIX (SIGSEGV in drawEntityLights): ricostruisci il
	 * quadtree dalla lista della stage. removeFromQuadtree puo'
	 * trattenere puntatori fantasma (entita' free()ate) quando il
	 * flag addedTo e' incoerente o l'entita' e' duplicata in piu'
	 * nodi: la memoria freeata, riutilizzata dal malloc, contiene
	 * spazzatura non-NULL e le guardie (drawLight/inStage) passano
	 * -> SIGSEGV in self->drawLight(). Svuotando il quadtree e
	 * riaggiungendo solo le entita' vive della lista, i fantasmi
	 * non possono piu' esistere.
	 */
	clearQuadtree();

	for (e = stage->entityHead.next ; e != NULL ; e = e->next)
	{
		addToQuadtree(e, &world.quadtree);
	}
}

static void clipToMap(Entity *e)
{
	e->x = MIN(MAX(e->x, stage->bounds.x), stage->bounds.w - (e->w + 16));
	e->y = MIN(MAX(e->y, stage->bounds.y), stage->bounds.h);

	if ((e->x == stage->bounds.x && e->dx < 0) || (e->x == stage->bounds.w - (e->w + 16) && e->dx > 0))
	{
		e->dx = 0;
	}

	if ((e->y == stage->bounds.y && e->dy < 0) || (e->y == stage->bounds.h && e->dy > 0))
	{
		e->dy = 0;
	}
}

static void move(Entity *e)
{
	if (!(e->flags & EF_WEIGHTLESS))
	{
		e->dy += 1.5;
		e->dy = MAX(MIN(e->dy, 18), -999);
	}

	if (e->riding != NULL && e->riding->dy > 0)
	{
		e->dy = e->riding->dy + 1;
	}

	e->riding = NULL;

	e->isOnGround = 0;

	push(e, e->dx, 0);

	push(e, 0, e->dy);
}

static int push(Entity *e, float dx, float dy)
{
	float ex, ey;
	Entity *candidates[MAX_QT_CANDIDATES];

	ex = e->x + dx;
	ey = e->y + dy;

	if (dx != 0 || dy != 0)
	{
		e->x += dx;
		e->y += dy;

		getAllEntsWithin(e->x, e->y, e->w, e->h, candidates, e);

		moveToEntities(e, dx, dy, candidates, 0);

		if (!(e->flags & EF_NO_WORLD_CLIP))
		{
			moveToWorld(e, dx, dy);
		}

		moveToEntities(e, dx, dy, candidates, 1);
	}

	return e->x == ex && e->y == ey;
}

static void moveToWorld(Entity *e, float dx, float dy)
{
	int mx, my, hit, n, adj;

	hit = 0;

	if (dx != 0)
	{
		mx = dx > 0 ? (e->x + e->w) : e->x;
		mx /= TILE_SIZE;

		my = (e->y / TILE_SIZE);

		hit = 0;

		if (isSolidMap(mx, my, &n))
		{
			hit = 1;
		}

		my = (e->y + e->h - 1) / TILE_SIZE;

		if (isSolidMap(mx, my, &n))
		{
			hit = 1;
		}

		if (hit)
		{
			adj = dx > 0 ? -e->w : TILE_SIZE;

			e->x = (mx * TILE_SIZE) + adj;

			if (e->flags & EF_BOUNCES)
			{
				e->dx = -e->dx;
			}
			else
			{
				e->dx = 0;
			}
		}
	}

	if (dy != 0)
	{
		my = dy > 0 ? (e->y + e->h) : e->y;
		my /= TILE_SIZE;

		mx = e->x / TILE_SIZE;

		hit = 0;

		if (isSolidMap(mx, my, &n))
		{
			hit = 1;
		}

		mx = (e->x + e->w - 1) / TILE_SIZE;

		if (isSolidMap(mx, my, &n))
		{
			hit = 1;
		}

		if (hit)
		{
			adj = dy > 0 ? -e->h : TILE_SIZE;

			e->y = (my * TILE_SIZE) + adj;

			if (e->flags & EF_BOUNCES)
			{
				e->dy = -e->dy;
			}
			else
			{
				e->dy = 0;
			}

			if (dy > 0)
			{
				e->isOnGround = 1;

				if (e->flags & EF_FRICTION)
				{
					e->dx *= 0.975;
				}
			}
		}
	}

	if (hit)
	{
		if (e->damage)
		{
			if (n >= TILE_SLIME && n < TILE_FOREGROUND)
			{
				e->damage(3, DT_SLIME);
			}
		}

		if (e->touch)
		{
			e->touch(NULL);
		}
	}
}

static void moveToEntities(Entity *e, float dx, float dy, Entity **candidates, int background)
{
	Entity *other, *oldSelf;
	int adj, i;
	float pushPower;

	for (i = 0, other = candidates[0] ; i < MAX_QT_CANDIDATES && other != NULL ; other = candidates[++i])
	{
		/*
		 * Scarta le entita' non piu' valide: un'entita' morta (alive
		 * == ALIVE_DEAD) o free()ata ma ancora presente nel quadtree
		 * (fantasma) non deve piu' collidere ne' bloccare proiettili,
		 * ne' causare touch() su memoria deallocata.
		 */
		if (!isAlive(other))
		{
			continue;
		}

		if (other->background == background && (!(other->flags & EF_NO_COLS)) && collision(e->x, e->y, e->w, e->h, other->x, other->y, other->w, other->h))
		{
			if (!(e->flags & EF_NO_ENT_CLIP) && !(other->flags & EF_NO_ENT_CLIP))
			{
				if (canPush(e, other))
				{
					removeFromQuadtree(other, &world.quadtree);

					pushPower = (e->flags & EF_SLOW_PUSH) ? 0.5f : 1.0f;

					oldSelf = self;

					self = other;

					if (dx != 0)
					{
						if (!push(other, e->dx * pushPower, 0))
						{
							e->x = other->x;

							if (e->dx > 0)
							{
								e->x -= e->w;
							}
							else
							{
								e->x += other->w;
							}
						}
					}

					if (dy != 0)
					{
						if (!push(other, 0, e->dy * pushPower))
						{
							e->y = other->y;

							if (e->dy > 0)
							{
								e->y -= e->h;
							}
							else
							{
								e->y += other->h;
							}
						}
					}

					self = oldSelf;

					/*
					 * Riaggiungi solo se l'entita' e' ancora viva: la
					 * push() ricorsiva puo' aver ucciso 'other' (es.
					 * proiettile che lo distrugge). isAlive() scarta
					 * anche le entita' free()ate (EF_DELETE) che
					 * potrebbero essere rimaste nel quadtree: senza
					 * questa guardia un fantasma verrebbe riaggiunto e
					 * causerebbe SIGSEGV in draw/drawLight.
					 */
					if (isAlive(other))
					{
						addToQuadtree(other, &world.quadtree);
					}
				}

				if (other->flags & EF_SOLID)
				{
					if (dy != 0)
					{
						adj = dy > 0 ? -e->h : other->h;

						e->y = other->y + adj;

						if (e->flags & EF_BOUNCES)
						{
							e->dy = -e->dy;
						}
						else
						{
							e->dy = 0;
						}

						if (dy > 0)
						{
							e->isOnGround = 1;

							if (!(e->flags & EF_WEIGHTLESS))
							{
								e->riding = other;
							}
						}
					}

					if (dx != 0)
					{
						adj = dx > 0 ? -e->w : other->w;

						e->x = other->x + adj;

						if (e->flags & EF_BOUNCES)
						{
							e->dx = -e->dx;
						}
						else
						{
							e->dx = 0;
						}
					}
				}
			}

			if (e->touch)
			{
				e->touch(other);
			}

			if (other->flags & EF_STATIC && other->touch)
			{
				oldSelf = self;

				self = other;

				other->touch(e);

				self = oldSelf;
			}
		}
	}
}

static int canPush(Entity *e, Entity *other)
{
	if (e->flags & EF_SOLID || other->flags & EF_SOLID)
	{
		if (e->flags & EF_PUSH && other->flags & EF_PUSHABLE)
		{
			return 1;
		}
	}

	return 0;
}

void dropToFloor(void)
{
	int onGround;

	onGround = 0;

	for (self = stage->entityHead.next ; self != NULL ; self = self->next)
	{
		/*
		 * Rimuovi prima di riaggiungere: addToQuadtree non deduplica,
		 * quindi senza removeFromQuadtree le entita' verrebbero
		 * aggiunte piu' volte al quadtree. I duplicati saturano il
		 * buffer dei candidati (MAX_QT_CANDIDATES) e causano la
		 * scomparsa casuale di entita' da disegno e collisioni.
		 */
		removeFromQuadtree(self, &world.quadtree);

		/* Riaggiungi solo le entita' vive: self->init() puo' ucciderla
		 * (es. entita' gia' morta o distrutta all'init). Le entita'
		 * morte non devono finire nel quadtree. */
		if (self->alive != ALIVE_DEAD)
		{
			addToQuadtree(self, &world.quadtree);
		}

		if (self->init)
		{
			self->init();
		}
	}

	while (!onGround)
	{
		onGround = 1;

		for (self = stage->entityHead.next ; self != NULL ; self = self->next)
		{
			if ((!(self->flags & EF_WEIGHTLESS)) && !self->isOnGround && self != world.player)
			{
				removeFromQuadtree(self, &world.quadtree);

				push(self, 0, 8);

				/* Riaggiungi solo se l'entita' e' ancora viva: le
				 * entita' morte non devono finire nel quadtree. */
				if (self->alive != ALIVE_DEAD)
				{
					addToQuadtree(self, &world.quadtree);
				}

				onGround = 0;
			}
		}
	}
}

void drawEntities(int background)
{
	Entity *candidates[MAX_QT_CANDIDATES];
	int i, n;

	getAllEntsWithin(world.camera.x, world.camera.y, SCREEN_WIDTH, SCREEN_HEIGHT, candidates, NULL);

	n = 0;

	for (i = 0, self = candidates[0] ; i < MAX_QT_CANDIDATES && self != NULL ; self = candidates[++i]) {n++;}

	qsort(candidates, n, sizeof(Entity*), entityComparator);

	for (i = 0, self = candidates[0] ; i < MAX_QT_CANDIDATES && self != NULL ; self = candidates[++i])
	{
		/*
		 * Difesa contro entita' deallocata: se un'entita' e' stata
		 * free()ata (EF_DELETE in doEntities) ma e' rimasta nel quadtree,
		 * self->draw potrebbe essere un puntatore spazzatura non-NULL.
		 * Verifichiamo che l'entita' sia ancora nella lista della stage.
		 */
		if (entityInStage(self) && self->background == background && !(self->flags & EF_INVISIBLE))
		{
			app.dev.drawing++;

			/* Check difensivo: alcune entita' (es. pusBall) possono
			 * avere draw == NULL; chiamarlo causerebbe una eccezione
			 * 0xC0000005 all'indirizzo 0x0. */
			if (self->draw)
			{
				self->draw();
			}
		}
	}
}

void drawEntityLights(void)
{
	Entity *candidates[MAX_QT_CANDIDATES];
	int i;

	getAllEntsWithin(world.camera.x, world.camera.y, SCREEN_WIDTH, SCREEN_HEIGHT, candidates, NULL);

	for (i = 0, self = candidates[0] ; i < MAX_QT_CANDIDATES && self != NULL ; self = candidates[++i])
	{
		/*
		 * Difesa contro entita' deallocata: se un'entita' e' stata
		 * free()ata (EF_DELETE in doEntities) ma e' rimasta nel quadtree,
		 * self->drawLight potrebbe essere un puntatore spazzatura non-NULL.
		 * isAlive() scarta sia le entita' morte (ALIVE_DEAD) sia quelle
		 * fuori dalla lista della stage (inStage azzerato alla rimozione).
		 */
		if (self->drawLight && isAlive(self))
		{
			self->drawLight();
		}
	}
}

void activateEntities(char *targetName, int active)
{
	Entity *e, *oldSelf;

	oldSelf = self;

	for (e = stage->entityHead.next ; e != NULL ; e = e->next)
	{
		if (e->activate && strcmp(e->name, targetName) == 0)
		{
			self = e;

			e->activate(active);
		}
	}

	self = oldSelf;
}

void removeFromDeadlist(Entity *candidate)
{
	Entity *e, *prev;

	prev = &deadListHead;

	for (e = deadListHead.next ; e != NULL ; e = e->next)
	{
		if (e == candidate)
		{
			if (e == deadListTail)
			{
				deadListTail = prev;
			}

			prev->next = e->next;
			e->next = NULL;

			e = prev;
		}

		prev = e;
	}
}

void destroyEntities(void)
{
	Entity *e, *prev;

	prev = &stage->entityHead;

	for (e = stage->entityHead.next ; e != NULL ; e = e->next)
	{
		if (e->flags & EF_TRANSIENT)
		{
			if (e == stage->entityTail)
			{
				stage->entityTail = prev;
			}

			prev->next = e->next;

			e->inStage = 0;

			/* Se l'entita' transient e' il player, azzera world.player */
			if (e == world.player)
			{
				world.player = NULL;
			}

			/* CRASH FIX: rimuovi dal quadtree prima di free(): un'
			 * entita' transient freeata resterebbe nel quadtree come
			 * puntatore fantasma (SIGSEGV in draw/drawLight). */
			removeFromQuadtree(e, &world.quadtree);

			free(e);
			e = prev;
		}

		prev = e;
	}

	while (deadListHead.next)
	{
		e = deadListHead.next;
		deadListHead.next = e->next;

		e->inStage = 0;

		/* Se l'entita' nella dead list e' il player, azzera world.player */
		if (e == world.player)
		{
			world.player = NULL;
		}

		/* CRASH FIX: rimuovi dal quadtree prima di free() per evitare
		 * puntatori fantasma (SIGSEGV in draw/drawLight). */
		removeFromQuadtree(e, &world.quadtree);

		free(e->data);
		free(e);
	}

	deadListTail = &deadListHead;
}

/*
 * Verifica che l'entita' sia ancora viva e presente nella lista della
 * stage. Scarta sia le entita' morte (alive == ALIVE_DEAD) sia quelle
 * free()ate (EF_DELETE) che potrebbero essere rimaste nel quadtree.
 */
static int isAlive(Entity *e)
{
	if (e == NULL)
	{
		return 0;
	}

	if (e->alive == ALIVE_DEAD)
	{
		return 0;
	}

	return entityInStage(e);
}

/*
 * Verifica che l'entita' sia ancora presente nella lista della stage.
 * Serve a scartare entita' free()ate (EF_DELETE) che potrebbero essere
 * rimaste nel quadtree e causare crash su draw/drawLight.
 *
 * PERFORMANCE: la versione precedente scansionava l'intera lista delle
 * entita' (O(n)) e veniva chiamata per ogni candidato in drawEntities,
 * drawEntityLights e moveToEntities: con N entita' e C candidati il
 * costo era O(N*C) PER FRAME, una delle cause del rallentamento su
 * dispositivi lenti. Ora il flag Entity::inStage viene mantenuto da
 * spawnEntity (impostato) e da doEntities/destroyEntities/mapEditor
 * (azzerato alla rimozione dalla lista), rendendo il test O(1).
 *
 * CRASH FIX (SIGSEGV in touch -> other->damage): il solo flag inStage
 * NON basta. Un'entita' free()ata la cui memoria viene subito
 * riutilizzata da malloc puo' avere inStage != 0 per spazzatura e
 * passare il filtro: moveToEntities chiamava poi touch() su di essa
 * e invocava other->damage (indirizzo casuale non mappato, es.
 * 0x31ff31) -> SIGSEGV. Il campo magic a 64 bit (ENTITY_MAGIC,
 * impresso da spawnEntity/initAllEnts) rende il test affidabile:
 * la memoria riutilizzata contiene quasi certamente magic !=
 * ENTITY_MAGIC (probabilita' di falso positivo ~2^-64 contro ~50%
 * di un int casuale), quindi il fantasma viene scartato qui.
 */
static int entityInStage(Entity *e)
{
	if (e == NULL)
	{
		return 0;
	}

	return e->magic == ENTITY_MAGIC && e->inStage;
}

static int entityComparator(const void *a, const void *b)
{
	int r;

	Entity *e1 = *((Entity**)a);
	Entity *e2 = *((Entity**)b);

	r = e2->type - e1->type;

	return r != 0 ? r : e2->id - e1->id;
}
