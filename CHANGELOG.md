# Changelog

Tutte le modifiche rilevanti di questo progetto sono documentate in questo file.

## [1.0.0] - 2026-12-26

### Corretto
- Crash heap-use-after-free dopo aver battuto il boss del livello 33: al passaggio al livello finale (credits) `transfer()` chiamava `destroyStage()` che liberava la memoria del boss (`e->data`), ma il puntatore globale `world.boss` restava puntato a memoria deallocata. Durante i credits `ending.c` richiama `draw() → drawGame() → drawHud() → drawBossHealth()` (hud.c) che leggeva `world.boss->health` da memoria già freeata (rilevato da ASan). Ora `world.boss` viene azzerato subito dopo `destroyStage()` in `src/world/stage.c::transfer()`.

### Modificato
- Versione del progetto portata a 1.0.0.

## [0.9.0] - 2026-12-26

### Aggiunto
- Schermata finale dei credits (`src/world/ending.c`, `src/world/ending.h`): toccare il transferCube del livello finale (id 34) avvia `initEnding()` invece di caricare uno stage.
- Nuovo semaforo (`trafficLight`) nello stage 028 che controlla la porta del boss (`bossDoor`).

### Corretto
- Stage 032 → 033: il transferCube usava `targetFlag: "right"` ma il punto di partenza non esisteva, causando un crash al passaggio di livello. Ora il passaggio avviene dal punto `top`.
- Stage 033 → 034: il transferCube puntava allo stage 21 creando un loop infinito; ora porta al livello finale 34 (schermata dei credits).

### Modificato
- Versione del progetto portata a 0.9.0.

## [0.8.0] - 2026-12-25

### Corretto
- Crash SIGSEGV in `touch -> other->damage`: un'entità freeata la cui memoria veniva subito riutilizzata da `malloc` poteva passare il filtro `entityInStage()` (il solo flag `inStage` conteneva spazzatura). Aggiunta una firma di validità a 64 bit (`ENTITY_MAGIC`, campo `Entity::magic`) impressa in `spawnEntity`/`initAllEnts` e verificata da `entityInStage()`: il falso positivo scende da ~50% a ~2^-64.
- Crash use-after-free su `e->riding`: se un'entità cavalcata (es. piattaforma) veniva rimossa, `move()` e la seconda passata di `doEntities()` leggevano memoria deallocata. Ora il riferimento `riding` viene azzerato su tutte le entità che la puntano prima del `free()`.
- Crash heap-use-after-free nel quadtree (segnalato da ASAN): la compattazione in `removeEntity()` scorreva fino a `capacity` invece che fino a `numEnts`, facendo "risorgere" puntatori già rimossi e freeati (es. proiettili) che tornavano nei candidati. Ora si itera solo su `[0, numEnts)`.
- Rimosso il transferCube shortcut stage 021 → 033: il livello 033 (arena `giantSlimeBoss`) si raggiunge ora solo col percorso normale 021 → 022 → … → 033. Fix applicato sia in `data/stages/021.json` sia nei file di salvataggio (`save1.json`, `save2.json`), poiché il gioco carica le entità dei livelli dal save.

### Modificato
- Versione del progetto portata a 0.8.0.

## [0.7.0] - 2026-12-22

### Aggiunto
- Nuovo boss `giantSlimeBoss` (arena nello stage 033, raggiungibile dallo stage 021 tramite transferCube).
- Schermata "Credits" nel menu titolo (mostra musiche, suoni e grafica con relative licenze).
- Sezioni Crediti complete nel README (musiche, suoni Freesound, grafica).
- Target `dist` nel makefile per archivi linux-x86 (tar.gz) e src-dist.
- Creazione automatica dello zip di release in `build_win32.bat`.

### Modificato
- Versione del progetto portata a 0.7.0.

## [0.6.0] - versione precedente

### Aggiunto
- Crash handler con log su `crash.log` (modulo difettoso, registro, stack trace).
- Sistema di slot di salvataggio multipli.
- Fase 1-4 del piano di completamento: stabilizzazione, HUD, opzioni, stage.