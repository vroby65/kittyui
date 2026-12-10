# Architettura di KittyUI 0.1

## Riferimenti verificati

- OpenUI, commit `8c5d67df8ea34ecd9faffa43907274b861752f35`. La documentazione pubblica descrive la versione 1.0 e la specifica nel repository alla revisione esaminata è intitolata 1.1. Il parser TypeScript ufficiale separa preelaborazione, tokenizzazione, partizione in statement, parsing delle espressioni e materializzazione guidata dal catalogo. Il parser nativo segue la sintassi comune delle due revisioni per la visualizzazione statica. [Specifica nel repository](https://github.com/thesysdev/openui/blob/8c5d67df8ea34ecd9faffa43907274b861752f35/spec/language.md) · [Parser ufficiale](https://github.com/thesysdev/openui/tree/8c5d67df8ea34ecd9faffa43907274b861752f35/packages/lang-core/src/parser) · [Specifica pubblica](https://www.openui.com/docs/openui-lang/specification)
- Le firme dei componenti derivano dall'ordine dei campi degli schemi Zod della libreria applicativa `openuiLibrary`, con radice predefinita `Stack`. La libreria chat usa `Card` come radice e ha alcune firme omonime diverse, tra cui `Card(children, sources?)`. [Libreria applicativa](https://github.com/thesysdev/openui/blob/8c5d67df8ea34ecd9faffa43907274b861752f35/packages/react-ui/src/genui-lib/openuiLibrary.tsx) · [Libreria chat](https://github.com/thesysdev/openui/blob/8c5d67df8ea34ecd9faffa43907274b861752f35/packages/react-ui/src/genui-lib/openuiChatLibrary.tsx)
- Kitilix, commit `75c8c4092d2fb6cedc956e5f263de6860270481a`. Integra Kitty 0.51.0. Le patch di Kitilix riguardano il frontend e la gestione delle sessioni e conservano il percorso upstream per le immagini. KittyUI usa il sottoinsieme del protocollo condiviso con Kitty 0.32.2, disponibile sulla macchina di test. [Architettura di Kitilix](https://github.com/vroby65/kitilix/blob/75c8c4092d2fb6cedc956e5f263de6860270481a/ARCHITECTURE.md) · [Protocollo grafico Kitty](https://sw.kovidgoyal.net/kitty/graphics-protocol/)

## Dal sorgente alla vista

| Modulo | Responsabilità |
| --- | --- |
| `src/parser/` | Estrae il sorgente da testo o blocchi Markdown OpenUI, esclude i blocchi di script, tokenizza e costruisce l'albero delle espressioni. Risolve i riferimenti e valuta la parte statica del programma. |
| `src/components/` | Applica le firme posizionali albero per albero, verifica i tipi di base e costruisce i nodi grafici. |
| `src/layout/` | Calcola rettangoli, spaziatura, margini, righe con o senza ritorno a capo e allineamenti. Le righe distribuiscono lo spazio tra colonne di uguale larghezza. `baseline` viene trattato come `start`. |
| `src/graphics/` | Misura e disegna il testo con Pango, disegna schede e separatori con Cairo e codifica in PNG la sola area visibile. |
| `src/backends/` | Genera i pacchetti Kitty per il PNG oppure presenta il contenuto in ordine di lettura con il backend testuale. |
| `src/events/` | Gestisce il terminale di controllo, la geometria, lo scorrimento, tastiera e mouse della vista grafica. |
| `src/main.cpp` | Gestisce CLI, lettura del sorgente e selezione del backend. |

La grammatica rimane quella di OpenUI Lang. Sono supportati i riferimenti anche in avanti, l'ultima definizione di uno statement, i valori iniziali `$variabile`, le chiamate posizionali annidate, array, oggetti, accesso ai campi e agli indici, operatori aritmetici, confronti, operatori logici e ternari. Le funzioni pure disponibili sono `@Count`, `@First`, `@Last`, `@Sum`, `@Avg`, `@Min` e `@Max`. I riferimenti mancanti o ciclici vengono omessi dagli array. Il limite del sorgente è 1 MiB e il parser limita la profondità e il lavoro di valutazione.

`--validate` controlla se il documento può diventare una vista KittyUI. Riporta il primo errore con il numero di riga. La suite ufficiale di conformità completa richiede anche il runtime interattivo, lo streaming, il modello ufficiale delle diagnostiche e le coercizioni ECMAScript. Il prototipo adotta controlli più restrittivi per argomenti o espressioni non validi, feed troncati e chiamate raggiungibili non supportate. Le azioni locali sono `@Exit()` per chiudere la vista e `@Emit(id)` per inviare un identificativo al programma ospite. Nessun testo del documento può avviare processi o aprire connessioni di rete.

## Catalogo

| Richiesta | Corrispondenza nella libreria applicativa ufficiale | KittyUI 0.1 |
| --- | --- | --- |
| Text | `Text(variant, value, subtext?, subtextVariant?, size?)`, `TextContent(text, size?)` | Sì. Lo stile distintivo di `subtextVariant` è approssimato. |
| Heading | `CardHeader(title?, subtitle?)`, `InlineHeader` e varianti di `TextContent` | `CardHeader` e il componente personalizzato `Heading(text)` |
| Card | `Card(children, variant?, direction?, gap?, align?, justify?, wrap?)` | Sì |
| Row, Column | `Stack(children, direction?, gap?, align?, justify?, wrap?)` | `Stack` e i componenti personalizzati `Row(children, gap?)`, `Column(children, gap?)` |
| Divider | `Separator(orientation?, decorative?)` | `Separator` e il componente personalizzato `Divider()` |
| Grid, ProgressBar | Richiedono componenti personalizzati per queste firme | Fase successiva |
| Badge | `Tag` e `TagBlock` | Fase successiva |
| BarChart | `BarChart(labels, series, variant?, xLabel?, yLabel?, height?)` | `BarChart(labels, [Series(category, values)])` con una sola serie |
| LineChart | `LineChart(labels, series, variant?, xLabel?, yLabel?, height?)` | `LineChart(labels, [Series(category, values)])` con segmenti lineari e una sola serie |
| Button | `Button(label, action?, variant?, type?, size?)` | `Button(label, action?)` con l'azione locale `@Exit()` |
| Calculator | Componente personalizzato KittyUI | `Calculator()` con stato locale e tastierino |
| Treemap | Componente personalizzato KittyUI | `Treemap([Tile(label, weight, caption?, action?)])` |
| CellGrid | Componente personalizzato KittyUI | `CellGrid(columns, rows, [[row, column, style, text], ...], [row, column]?, surfaces?)` |
| Image, Table, PieChart | Componenti ufficiali con questi nomi | Fase successiva |
| RadioGroup, Select, Slider, Tabs | Componenti ufficiali con questi nomi | Fase successiva |
| TextInput | `Input` | Fase successiva |
| Checkbox | `CheckBoxGroup` e `CheckBoxItem` | Fase successiva |

Gli esempi Bash `carico.sh`, `carico-linee.sh` e `pulsante.sh` usano `BarChart`, `LineChart` e `Button`. Nei grafici la scala si adatta ai valori e comprende lo zero. Un valore `null` lascia uno spazio vuoto e interrompe la linea. L'esempio CPU usa le differenze tra letture successive della riga aggregata di `/proc/stat`. [Documentazione del kernel Linux](https://docs.kernel.org/filesystems/proc.html)

`calcolatrice.sh` usa `Calculator()`. Ogni calcolatrice mantiene il proprio stato e disegna il tastierino con gli stessi pulsanti usati dalla vista grafica. Il calcolo applica le operazioni in sequenza, come in una calcolatrice tascabile. Il backend ANSI mostra il tastierino in forma testuale.

L'esempio `examples/python/ncdu.py` scansiona un filesystem e mantiene l'albero delle dimensioni allocate in Python. Gli inode con più hard link vengono contati una volta. La treemap raggruppa le voci in pagine da 12 e divide l'area della pagina lungo il lato più lungo in proporzione ai pesi. Una dimensione minima aiuta a selezionare i riquadri piccoli.

Con `--session-fd FD`, KittyUI riceve il primo documento da stdin e usa il socket stream ereditato per gli aggiornamenti su richiesta. Un clic o l'attivazione da tastiera di `@Emit(id)` invia una riga JSON `{"id":42}`. Il programma ospite risponde con un documento OpenUI in una singola riga UTF-8 terminata da newline, fino a 1 MiB. La risposta sostituisce la vista nello stesso schermo alternativo. Le sequenze grafiche e di input continuano a usare `/dev/tty`.

## Griglia a celle

`CellGrid` è un componente radice. Le coordinate partono da 1. Ogni segmento scrive testo a partire da una cella e si ferma al bordo destro. Lo stile è una stringa di parametri SGR numerici senza sequenze di escape, vuota per i colori predefiniti. Con `cursore` assente o `null` la griglia non disegna il cursore. Il renderer usa un font monospaziato e le dimensioni in celle dell'applicazione.

`Surface(riga, colonna, altezza, larghezza, riempimento, bordo?, raggio?)` definisce una forma dietro al testo. Accetta anche frazioni di cella nella geometria, colori `#RRGGBB` e un raggio in pixel. Il bordo è opzionale e il raggio predefinito è 11. Le superfici sono disegnate nell'ordine dell'array. Quando il documento contiene un array di superfici, il testo usa uno sfondo trasparente. Negli aggiornamenti dello stream l'array sostituisce le superfici precedenti. Omettere il campo o passare `null` mantiene l'array già applicato. Un cambio di dimensioni lo reimposta insieme alle celle.

`--grid-stream` legge da stdin una riga alla volta e scrive le conferme su stdout. Dopo la verifica del terminale scrive `ready`. Ogni riga OpenUI applica i segmenti alla griglia. Un cambio di dimensioni inizializza una griglia vuota. `paint` invia il frame a `/dev/tty` e risponde `ok`. `reset` svuota la griglia logica e lascia visibile il frame corrente. `hide` elimina il frame e svuota la griglia, poi risponde `ok`. `quit` o EOF chiudono il renderer e rimuovono il frame. Il chiamante gestisce input, schermo alternativo e modalità del terminale dopo la verifica iniziale.

## Presentazione e terminale

KittyUI legge il documento da file o stdin e apre `/dev/tty` per tastiera, richieste e immagini. Il rilevamento Kitty usa una richiesta `a=q` seguita da DA. In modalità `--grid-stream` attende fino a otto secondi per consentire anche l'avvio del renderer della console. `TIOCGWINSZ` fornisce celle e pixel. Se mancano i pixel, KittyUI interroga il terminale con CSI 14t e infine assume celle da 9×18 pixel. Oltre 4096 pixel per lato, riduce la risoluzione di rendering mantenendo le proporzioni. L'immagine occupa comunque l'intera area in celle.

Con `TERM_PROGRAM=bcon` lo stream invia anche CSI X dopo ogni immagine. Questo aggiorna una cella di testo sotto l'immagine e attiva il ridisegno in bcon 1.7.1.

Cairo scrive il PNG in memoria. KittyUI trasferisce i byte direttamente con `t=d,f=100`, in blocchi Base64 da al massimo 4096 caratteri. Il primo blocco include la destinazione e il controllo del cursore. I successivi indicano solo la continuazione. Per aggiornare la vista, KittyUI mostra il nuovo frame con un secondo identificativo e libera il precedente. Ridisegna a seguito di cambiamenti di geometria, scorrimento, tema o F5.

La sessione grafica usa uno schermo alternativo. Se sono presenti pulsanti attivi, abilita il mouse SGR e calcola il bersaglio del clic con la geometria dell'ultimo frame, tenendo conto dello scorrimento. Tab e Maiusc+Tab spostano il focus, Invio o Spazio attivano il pulsante. All'uscita elimina l'immagine applicativa e ripristina schermo, cursore, modalità mouse e termios. Vengono gestiti SIGINT, SIGTERM, SIGHUP, SIGQUIT e SIGTSTP. SIGKILL e la perdita improvvisa della PTY impediscono la pulizia del terminale da parte del processo.

La vista grafica abilita il bracketed paste e ripristina lo stato precedente quando il terminale lo comunica. I dati tra i delimitatori di incolla vengono scartati. I tasti di interruzione vengono interpretati fuori da questi delimitatori.

Il processo KittyUI usa superfici raster e non richiede un server X11 o Wayland. Nella build Linux Mint, il pacchetto di sistema di Cairo carica comunque librerie client X11/XCB come dipendenze transitive. Kitty e Kitilix possono usare un sistema grafico sul dispositivo che presenta la finestra. Via SSH il processo può restare sull'host remoto e inviare le immagini sulla PTY. Multiplexer e passthrough dedicati sono da verificare.

Il backend ANSI conserva testo e raggruppamenti con uno scorrimento gestito dal terminale. È stato preferito a una modalità ibrida per il prototipo. Una modalità ibrida richiederebbe un layout comune in celle per sincronizzare testo e posizionamento delle immagini, con compromessi per font proporzionali e testo multilingue.

## Verifica del prototipo

CTest verifica parser, catalogo, PNG, blocchi Kitty e CLI. Il test PTY copre la lettura da pipe con tastiera sul terminale, negoziazione Kitty, geometria, ridimensionamento, scorrimento, uscita da mouse e tastiera, ripristino dopo un segnale e fallback ANSI. Gli esempi statici `hello.oui` e `dashboard.oui` sono stati confrontati con le etichette ottenute dal parser e valutatore ufficiali lang-core 1.3.0 usando le firme posizionali applicative corrispondenti.

La dashboard è stata visualizzata in Kitty 0.32.2 e in Kitilix 0.51.0 su Linux Mint 22.3, dentro una sessione Xvfb isolata. In Kitty è stata provata anche una sessione OpenSSH su loopback con PTY. In tutti e tre i casi sono stati verificati il rendering dei due temi e l'uscita con F10, con le variabili del display rimosse dal processo KittyUI.

## Pubblicazione delle release

Il workflow di `main` compila e testa x86-64 e ARM64 partendo dal tag e carica gli eseguibili in una bozza. Scarica i binari della bozza e crea `SHA256SUMS` con `# KittyUI <tag>` come prima riga, seguita dalle due voci SHA-256. Firma il file in locale con `ssh-keygen -Y sign -f "$signing_key" -n kittyui-release SHA256SUMS`. Dopo aver verificato la firma con la [chiave pubblica](../keys/kittyui-release.pub) e gli hash dei due eseguibili, carica `SHA256SUMS` e `SHA256SUMS.sig` nella bozza e pubblicala. La chiave privata resta fuori dal repository e da GitHub Actions.

## Fasi successive

Tabelle, grafici a più serie e a torta, immagini, altri widget, F1–F3, `--watch`, parsing incrementale, `--stream`, integrazioni Ollama e API, catalogo estensibile e installazione dell'API C++ pubblica. Il prototipo condivide già il nucleo con i test tramite una libreria CMake interna.
