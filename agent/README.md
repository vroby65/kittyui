# Manutenzione di KittyUI

KittyUI è un renderer OpenUI Lang C++20 per terminali Kitty. La compilazione richiede CMake, pkg-config, Cairo e Pango. Le istruzioni per l'utente si trovano nel [README](../README.md) e i confini del prototipo in [docs/architecture.md](../docs/architecture.md).

- La CLI in `src/main.cpp` legge il documento da file o stdin. `src/events/terminal.cpp` usa il terminale di controllo per l'input interattivo e le sequenze terminali. Conservare questa separazione e il ripristino di termios.
- La grammatica e la valutazione statica sono in `src/parser/`. Le firme e la costruzione dei componenti sono in `src/components/`. Il documento è dati e i suoi valori non devono avviare processi o attività di rete.
- Il layout è in `src/layout/` e la composizione Cairo/Pango in `src/graphics/`. Il codice di presentazione Kitty e ANSI è in `src/backends/`. Il protocollo Kitty deve restare un trasporto diretto in memoria.
- `CellGrid` applica segmenti posizionati in `src/components/grid.cpp`. Ogni aggiornamento può sostituire l'array di superfici, disegnate dietro ai segmenti. Lo stream di `fm.kui` riceve documenti OpenUI e usa stdout per le conferme. Il chiamante mantiene l'input e termios dopo la verifica iniziale. Il renderer rimuove il frame quando il chiamante cede il terminale a un altro programma.
- `tests/unit.cpp` verifica parser, catalogo, rendering e pacchetti Kitty. `tests/cli.py` verifica la CLI e gli scambi su PTY, inclusi stdin separato, ridimensionamento e recupero dello stato del terminale.

Compilare con `./scripts/build.sh`, eseguire `cmake --build build --target test` e, per variazioni che interessano la presentazione, aprire `./build/kittyui examples/dashboard.oui` in Kitty e Kitilix. Una modifica alle firme, alla CLI, ai comandi o al trasporto deve aggiornare l'esempio o i test pertinenti e riallineare la documentazione.
