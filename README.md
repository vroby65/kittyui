# KittyUI

[English](https://github.com/vroby65/kittyui) · Italiano

KittyUI interpreta documenti OpenUI Lang e li disegna in un terminale compatibile con il protocollo grafico Kitty. Il prototipo statico usa C++20, Cairo e Pango. Supporta Kitty, Kitilix e una vista testuale ANSI, anche su un host senza sessione grafica.

## Installazione rapida

La [release v0.1.1](https://github.com/vroby65/kittyui/releases/tag/v0.1.1) contiene i binari Linux per x86-64 e ARM64. Servono glibc 2.35 o successiva, il runtime C++ e le librerie Cairo e Pango. Su Mint, Debian e Ubuntu puoi installare così le dipendenze.

```bash
sudo apt install curl openssh-client libstdc++6 libcairo2 libpango-1.0-0 libpangocairo-1.0-0 fonts-dejavu-core
```

L'installer scarica la versione v0.1.1, verifica la firma del manifest e lo SHA-256 dell'eseguibile, quindi lo installa in `~/.local/bin/kittyui`.

```bash
curl -fsSL https://raw.githubusercontent.com/vroby65/kittyui/faf521aa3da95dd78893ee577cde7220958f7dc6/scripts/install-binary.sh -o kittyui-install.sh
sh kittyui-install.sh
"$HOME/.local/bin/kittyui" --help
```

La [chiave pubblica della release](keys/kittyui-release.pub) ha impronta OpenSSH `SHA256:SU3I5fiVb2ksD6dlT+UqkEQRfcPJYwAGa4eocbwVCUU`.

Questi comandi usano il binario installato per aprire gli esempi italiani.

```bash
git clone --branch italiano https://github.com/vroby65/kittyui.git
cd kittyui
export PATH="$HOME/.local/bin:$PATH"
kittyui examples/dashboard.oui
./examples/bash/panoramica.sh
./examples/python/ncdu.py "$HOME"
```

## Compilazione

Servono un compilatore C++20, CMake 3.16+, pkg-config e i pacchetti di sviluppo di Cairo e Pango. Per i test CLI e PTY serve Python 3.9+. A runtime servono le librerie condivise di Cairo e Pango, il runtime del compilatore e almeno un font. Il renderer usa la famiglia «Sans».

| Distribuzione | Pacchetti per compilare |
| --- | --- |
| Mint, Debian, Ubuntu | `build-essential cmake pkg-config libcairo2-dev libpango1.0-dev fonts-dejavu-core` |
| Arch Linux | `base-devel cmake pkgconf cairo pango ttf-dejavu` |
| Alpine Linux | `build-base cmake pkgconf cairo-dev pango-dev font-dejavu` |

La compilazione è stata verificata su Linux Mint 22.3 x86-64.

```bash
./scripts/build.sh
cmake --build build --target test
./scripts/install.sh
```

Per impostazione predefinita lo script di installazione usa `~/.local`. Accetta un prefisso alternativo come primo argomento.

## Esempi

```bash
./build/kittyui examples/hello.oui
./build/kittyui examples/dashboard.oui
./build/kittyui < examples/dashboard.oui
cat examples/dashboard.oui | ./build/kittyui
./build/kittyui --backend kitty examples/dashboard.oui
./build/kittyui --backend ansi examples/dashboard.oui
./build/kittyui --validate examples/dashboard.oui
./build/kittyui --help
```

La rilevazione automatica interroga il terminale. Su output rediretto KittyUI stampa testo semplice. La modalità `--backend kitty` richiede un terminale di controllo in primo piano. Per una sessione SSH, l'host remoto deve fornire una PTY e il terminale locale deve accettare il protocollo grafico.

```bash
ssh -t host 'kittyui dashboard.oui'
```

Nella vista grafica le frecce e PagSu/PagGiù scorrono il documento. Home e Fine raggiungono le estremità. F4 cambia tema, F5 forza il ridisegno, F10 o `q` escono.

### Dati reali con Bash

Ogni script in [examples/bash/](examples/bash/) è eseguibile da solo e apre KittyUI quando lo lanci in un terminale. Se sposti lo script in un'altra cartella, serve `kittyui` nel `PATH`. Kitty e Kitilix mostrano la vista grafica. Negli altri terminali si vede la versione testuale. Premi F10 o `q` per uscire dalla vista grafica.

```bash
./examples/bash/panoramica.sh
./examples/bash/disco.sh "$HOME"
./examples/bash/ram.sh
TZ=Europe/Rome ./examples/bash/orologio.sh
./examples/bash/sistema.sh
./examples/bash/carico.sh
./examples/bash/carico-linee.sh
./examples/bash/pulsante.sh
./examples/bash/calcolatrice.sh
```

Da un'altra cartella puoi usare il percorso completo dello script, per esempio `~/sviluppo/Progetti/kittyui/examples/bash/panoramica.sh`. Disco e panoramica accettano il percorso del filesystem da misurare e usano `/` se lo ometti.

`carico.sh` disegna un grafico a barre con i valori del carico medio a 1, 5 e 15 minuti. `carico-linee.sh` campiona la percentuale di utilizzo della CPU una volta al secondo e apre il grafico dopo circa sei secondi. `pulsante.sh` mostra un esempio minimo di pulsante. In Kitty e Kitilix puoi chiudere queste schermate cliccando **Esci** oppure premendo Tab e Invio.

`calcolatrice.sh` apre una calcolatrice in Kitty e Kitilix. Puoi usare il mouse o digitare numeri, operatori e `=`. Il separatore decimale da tastiera può essere il punto o la virgola. Premi **C** per azzerare e **F10** per chiudere.

Se colleghi stdout a una pipe o a un file, lo script emette il sorgente OpenUI.

```bash
./examples/bash/panoramica.sh > monitor.oui
./build/kittyui --validate monitor.oui
```

Per aggiornare l'orologio ogni secondo o l'intera panoramica ogni due secondi, usa il backend ANSI con `watch`. Premi Ctrl+C per uscire.

```bash
watch -n 1 'examples/bash/orologio.sh | ./build/kittyui --backend ansi'
watch -n 2 'examples/bash/panoramica.sh | ./build/kittyui --backend ansi'
watch -n 2 'examples/bash/carico.sh | ./build/kittyui --backend ansi'
```

### Mappa dello spazio su disco con Python

Apri Kitty o Kitilix e avvia l'esempio con Python 3.10 o successivo.

```bash
./examples/python/ncdu.py "$HOME"
```

Il programma scansiona la cartella indicata e mostra lo spazio allocato. Clicca su una cartella colorata per entrarci e su **Su** per risalire. I file sono mostrati in un colore neutro. Usa **Precedente** e **Successiva** nelle cartelle con più di 12 elementi. Premi F10 oppure clicca **Esci** per chiudere. Se ometti il percorso, lo script analizza la cartella corrente.

La scansione resta sul filesystem di partenza e considera lo spazio effettivamente allocato. I link simbolici sono mostrati come elementi e i loro bersagli restano fuori dalla scansione.

## Catalogo del prototipo

`Stack`, `Card`, `CardHeader`, `TextContent`, `Text` e `Separator` usano l'ordine degli argomenti della libreria ufficiale `openuiLibrary`. Il catalogo KittyUI aggiunge `Heading(text)`, `Row(children, gap?)`, `Column(children, gap?)` e `Divider()`. L'esempio dashboard usa solo componenti ufficiali.

`BarChart` e `LineChart` accettano una serie di valori. Il pulsante `Button(label, @Exit())` chiude la vista grafica. Il backend ANSI mostra una rappresentazione testuale dei grafici e del pulsante.

`Calculator()` è un componente KittyUI con display e tastierino per le quattro operazioni.

`CellGrid(colonne, righe, segmenti, cursore?, superfici?)` occupa l'intera vista con testo e colori posizionati a celle. Le superfici OpenUI `Surface` aggiungono forme arrotondate dietro al testo. Un programma come `fm.kui` può aggiornare i pannelli e i dialoghi inviando documenti OpenUI a `kittyui --grid-stream`. Il programma chiamante gestisce tastiera e mouse. La vista testuale di un documento statico mostra il contenuto della griglia.

`Treemap([Tile(...)])` mostra riquadri proporzionali ai pesi. L'azione `@Emit(id)` invia un evento al programma che ospita la vista quando è configurato un socket di sessione.

File e pipe vengono letti fino a EOF. Tabelle, immagini come componenti, altri widget, aggiornamento in streaming e modalità watch fanno parte delle fasi successive. Le firme supportate, i confini di compatibilità e le decisioni sul protocollo sono descritti in [docs/architecture.md](docs/architecture.md).

## Licenza

MIT. Vedi [LICENSE](LICENSE).
