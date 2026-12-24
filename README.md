# Lasagne Monsters

A simple monster-catching RPG.

## Dependencies

To build Lasagne Monsters, you will need the following libraries:

*   SDL2
*   SDL2_image
*   SDL2_mixer
*   SDL2_ttf

## Building

To compile the game, simply run `make`:

```bash
make
```

This will create two executables: `lasagneMonsters` (the game) and `mapEditor` (the map editor).

## Running the Game

To run the game, execute the `lasagneMonsters` binary:

```bash
./lasagneMonsters
```

### Command-Line Arguments

You can use the following command-line arguments to modify the game's behavior:

*   `-debug`: Enables debug mode.
*   `-info`: Sets the log level to info.
*   `-title`: Starts the game at the title screen.
*   `-stage <n>`: Starts the game at a specific stage number.
*   `-load`: Loads a saved game.
*   `-boots`: Gives the player the boots item.
*   `-weakMonsters`: Makes all monsters weak.

## License

This project is licensed under the GNU General Public License v2.0.

## Credits

*   **Programming:** Parallel Realities
*   **Music:**
    *   "Mini_Epic_Theme" — title theme
    *   "Monsterous" (OGG)
    *   "MonsterVania - Ghost Land"
    *   "30th Street", "Collesium", "Hades", "Light/Dark", "Phil", "Zander Noriega - Darker Waves"
    *   Le tracce musicali sono distribuite con il gioco; verificare le licenze originali prima di un uso commerciale.
*   **Sound:** effetti sonori provenienti da [Freesound](https://freesound.org), distribuiti con licenze Creative Commons (CC0 / CC-BY / CC-BY-SA) dai rispettivi autori: bradwesson, d-w, keemocore, someonesilly, kastenfrosch, under7dude, alterr, 18hiltc, danmitch3ll, jagadamba, kickhat, littlerobotsoundfactory, qubodup, mccormick-iain, cribbler, causticlasagne, thedcheck, dersuperanton, justinvoke, breviceps, ricniclas, timtube, flasher21.
*   **Graphics:** sprite originali creati per il progetto (atlas `gfx/atlas/atlas.png`); il logo della licenza `gfx/by-nc-sa.png` proviene dalla Creative Commons.

### License compatibility note

Il codice sorgente è distribuito sotto **GPL v2.0**. Alcuni effetti sonori provengono da Freesound con licenza **CC-BY-SA** (share-alike): la loro ridistribuzione nel gioco è compatibile a condizione che il gioco stesso venga distribuito con licenza equivalente o compatibile. Eventali asset **CC-BY-NC** (non commerciale) escludono l'uso commerciale del gioco: prima di una pubblicazione commerciale verificare e sostituire gli asset con licenza non commerciale.