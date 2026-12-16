# BassRack

Rack de efectos VST3 para **bass music** (dubstep, riddim, neuro / DnB, brostep).
Reúne en un solo plugin los procesos que los productores más conocidos del género
usan en sus drops. Es el primer rack de **GenreRack**: después vendrán EDM y
Progressive House.

> No copia ningún plugin comercial. Cada módulo implementa el **proceso** que se hace
> con ese tipo de herramienta. Los nombres entre paréntesis solo indican en qué se inspira.

## Orden de la cadena (arrastrar paneles)

**Split** (sub mono / saturación del sub) y **LFO / Sidechain** van fijos al inicio. Los 8 efectos
siguientes (**Drive, Formant, OTT, Dispersor, Reverb, EQ, Clipper, Limiter**) se pueden poner en
cualquier orden: toma un panel desde su título (cursor de mano, agarradera de puntos) y suéltalo
donde quieras. Una barra naranja marca dónde caerá. Los números de etapa se actualizan solos y el
orden se guarda con el proyecto. Cargar un preset vuelve al orden por defecto.

Con el orden libre, el Split ya no protege el sub automáticamente: para que un efecto no toque los
graves, usa su **MB** con la banda de graves apagada. Los presets de fábrica ya vienen así.

Ejemplo medido: con EQ +12 dB y luego Clipper, el pico queda en -0.30 dB; con Clipper y luego
EQ +12 dB, el pico sube a +5.98 dB.

## Cadena de señal (orden por defecto)

```
Entrada ─► 1 SPLIT ─┬─ medios ─► 2 DRIVE ─► 3 FORMANT ─► 4 OTT ─► 5 DISPERSOR ─┐
                    └─ sub (mono, saturación suave, alineado en latencia) ─────┤
                                                                               ▼
              Salida ◄─ 9 LIMITER ◄─ 8 CLIPPER ◄─ 7 EQ ◄─ 6 LFO / SIDECHAIN (suma)
```

| # | Módulo | Qué hace | Inspirado en |
|---|--------|----------|--------------|
| 1 | Split sub / mids | Cruce Linkwitz-Riley: el sub va limpio y en mono, los medios reciben toda la agresividad | Calyx & Teebee (separar en bandas), Kilohearts Multipass |
| 2 | Drive | 5 tipos de distorsión (tubo, duro, plegado, rectificado, bitcrush), asimetría y tono, con sobremuestreo x4 | iZotope Trash (Noisia, Skrillex, Sullivan King), Ohmicide, Saturn |
| 3 | Formant | 3 filtros que forman las vocales A-E-I-O-U; el LFO puede moverlas para lograr un bajo que "habla" | Bajos de formantes estilo Skrillex |
| 4 | Multibanda OTT | Estructura del preset OTT de Ableton: cruces 88.3 Hz / 2.5 kHz, +5.2 dB de entrada, Above 66.7:1 e ∞:1, Below 4:1 hacia arriba, salida +10.3 / +5.7 / +10.3 dB, detección RMS | Preset OTT de Ableton |
| 5 | Dispersor | Hasta 32 filtros all-pass en cadena: rota la fase y da golpe sin subir picos | Kilohearts Disperser (Noisia) |
| 6 | LFO / Sidechain | Volumen rítmico sincronizado al tempo (6 formas) o ducking con un kick por la entrada sidechain; destino: todo, solo sub o solo medios | Xfer LFO Tool, sidechain al kick |
| 7 | Reverb | Red de retardos (FDN) de 4/8/16 líneas con las funciones del Reverb de Ableton (ver abajo) | Ableton Reverb |
| 8 | EQ 8 bandas | 8 bandas con las funciones del EQ Eight de Ableton Live (ver abajo) | Ableton EQ Eight |
| 9 | Clipper | Recorte suave o duro con sobremuestreo x4 | StandardCLIP, KClip |
| 10 | Limiter | Limitador de picos con lookahead de 1.5 ms y techo | FabFilter Pro-L |

Global: entrada, salida y **mix** (mezcla paralela con la señal seca, alineada en latencia).

Un módulo apagado no colorea el sonido: con todo apagado, el plugin devuelve la señal
idéntica bit a bit, solo con la latencia (unos 4 ms).

## Reverb (funciones del Reverb de Ableton)

- Filtro de entrada **Lo Cut / Hi Cut**, **Predelay** (0-250 ms).
- **Reflexiones tempranas** con **Spin** (modulación) y **Shape** (cuánto se solapan con la cola).
- **Size** y **Decay** (tiempo hasta -60 dB). Medido con un impulso: 2.5 s → 2.48-2.50 s,
  6 s → 5.95-5.99 s.
- **Density** Baja / Media / Alta = 4 / 8 / 16 líneas de retardo (calidad contra CPU; Alta usa
  ~2 % de un núcleo).
- **Diffusion** y **Scale** (difusores de entrada), **Hi shelf** y **Lo shelf** dentro de la cola
  (los agudos y graves se apagan antes), **Chorus** (cantidad y velocidad).
- **Freeze** (sostiene la cola), **Flat** (salta los shelves con Freeze), **Cut** (con Freeze, la
  entrada deja de sumarse).
- **Stereo** de 0 (mono) a 120 grados (canales independientes), **Reflect**, **Diffuse**, **Dry/Wet**.
- Con **MB** puedes dejar los graves sin reverb (preset "Espacio sin ensuciar el sub").

Los controles están en dos páginas: **PRINCIPAL** y **AVANZADO**.

## Multibanda por módulo (MB)

Drive, Formant, OTT, Dispersor, Reverb y Clipper tienen un botón **MB** en su cabecera. Al activarlo
aparece una barra con **graves / medios / altos**, todas encendidas (el efecto sigue actuando en
todo). Luego:

- **Clic en una banda** para apagarla: el efecto deja de actuar ahí y esa banda pasa limpia.
- **Arrastra las divisiones** para agrandar o achicar cada banda (cruce graves 30 Hz-2 kHz,
  cruce agudos 300 Hz-16 kHz).

Cómo procesa (pensado para ser eficiente):
- La señal se divide **antes** del efecto con filtros Linkwitz-Riley de **48 dB/oct**. Las bandas
  encendidas se juntan y pasan **una sola vez** por el efecto, así que el consumo es el mismo que
  sin MB (solo se suman los filtros de división). Las bandas apagadas se vuelven a sumar limpias,
  alineadas en latencia.
- Con MB apagado, o con las 3 bandas encendidas, el efecto trabaja sobre toda la señal sin filtros extra.
- Medido: Drive Duro 30 dB con graves apagados deja un tono de 60 Hz en +0.01 dB (limpio)
  mientras distorsiona 1 kHz (+14.8 dB); en los puntos de cruce no hay cancelaciones (±0.02 dB).

El EQ y el Limiter no tienen MB: trabajan sobre la mezcla completa.

## Eficiencia (revisión de procesos de más)

Medido con todos los módulos encendidos (48 kHz, estéreo): **6.9 % → 4.0 %** de un núcleo, y
latencia **5.1 ms → 2.8 ms**.

- **Drive y Clipper**: sobremuestreo x4 con filtros IIR polifásicos en vez de FIR de máxima
  calidad. Drive 2.1 % → 0.9 %, Clipper 1.1 % → 0.4 %. Aliasing medido (tono de 4.1 kHz, +30 dB):
  Duro 46.9 → 46.8 dB bajo la señal (igual); Plegado 74.9 → 67.1 dB (inaudible).
- **EQ**: las bandas de campana o shelf en 0 dB no se procesan (no cambian nada).
- **Reverb**: la modulación (Chorus y Spin) usa osciladores por rotación en vez de 17 senos por
  muestra, y los shelves en 0 dB no se procesan.
- **Interfaz**: las curvas fijas solo se redibujan cuando mueves un parámetro; en cada cuadro solo
  se redibujan el espectro, los medidores y los gráficos que se mueven solos (LFO, OTT, Limiter,
  vocal modulada, analizador del EQ).
- Probado y descartado: calcular la ganancia del OTT cada 8 muestras ahorraba CPU pero dejaba
  pasar picos en los agudos (cambiaba el sonido), así que se mantiene el cálculo en cada muestra.

## Transparencia (sin clics ni suciedad)

Revisión medida con `BassRackTest --artifacts` (tono de 55 Hz, se mide lo que aparece fuera de la señal):

| Qué | Antes | Ahora |
|---|---|---|
| Encender / apagar Drive | -10.6 dBFS | -59.6 dBFS |
| Encender / apagar OTT | -8.0 dBFS | -66.7 dBFS |
| Encender / apagar Dispersor | -10.8 dBFS | -64.1 dBFS |
| Encender / apagar EQ | -37.7 dBFS | -95.4 dBFS |
| Encender / apagar Clipper | -15.0 dBFS | -58.7 dBFS |
| Encender / apagar Split | -14.8 dBFS | -68.2 dBFS |
| Activar MB / cambiar bandas | -12.4 dBFS | -46.5 dBFS |
| LFO Sidechain / Cuadrada / Sierras | -16.8 dBFS | -54 dBFS |
| Girar Drive / Clipper / Limiter | -56 / -58 / -53 dBFS | -62 / -79 / -83 dBFS |
| Limiter limitando 4 dB en un bajo de 55 Hz (armónicos) | -50.7 dB | -103 dB |
| OTT 100 % en 55 Hz (armónicos) | -54 dB | -61 dB |

- Cada efecto entra y sale con un fundido de 10 ms. Antes de entrar procesa un bloque en silencio para llenar sus filtros.
- Los cambios de MB, de bandas y de etapas del Dispersor se aplican con el efecto en silencio: sale, cambia y vuelve a entrar.
- El Split también entra con fundido.
- Los bordes del LFO se suavizan en ~1.5 ms.
- Las perillas de Drive, Mix, Clipper, Limiter, OTT y Reverb Mix se suavizan muestra a muestra.
- Limiter: retención de 25 ms. Ya no "respira" dentro de cada ciclo del bajo, que era lo que lo distorsionaba.
- OTT: detector más lento en graves para no seguir la onda del sub. Medios y agudos suenan igual que antes.
- Reverb: Chorus 10 % y Spin 15 % por defecto, antes 20 % y 30 %. La modulación de la cola es parte de su sonido; súbela si la quieres.

## Interfaz

- **Analizador de espectro** de la salida en tiempo real (FFT 4096, pendiente +3 dB/oct).
- **Medidor estéreo** con escala en dB y retención de pico.
- Cada módulo tiene **su propio gráfico**, calculado con las mismas fórmulas que el DSP:
  curvas del cruce, curva de transferencia del drive y del clipper, respuesta de la vocal
  (se mueve con el LFO), ganancia por banda del OTT, retardo de grupo del dispersor, forma del
  LFO con cursor sincronizado (o historial del sidechain), respuesta del EQ e historial de
  reducción del limitador.
- Ventana **redimensionable** (60 % a 160 %) desde la esquina inferior derecha.
- Doble clic en una perilla la devuelve a su valor por defecto.

Fuente: [Chakra Petch](https://github.com/google/fonts/tree/main/ofl/chakrapetch), licencia
SIL Open Font License (ver `Resources/OFL.txt`).

## Presets de fábrica

| Preset | Idea |
|--------|------|
| Init (todo apagado) | Punto de partida neutro |
| Brostep Growl 2011 | Distorsión fuerte + OTT agresivo (Trash/Ohmicide + OTT) |
| Bajo que habla (formantes) | Distorsión dura + vocales movidas por el LFO a 1/8 |
| Neuro Midrange | Sub aparte, medios plegados, OTT, dispersor y EQ (Noisia, Calyx & Teebee) |
| Riddim Wub | Wobble de volumen a 1/8 solo en los medios |
| Sidechain clásico 1/4 | Bombeo a negras sincronizado al tempo |
| Kick duck solo sub (SC externo) | El kick por sidechain aparta solo el sub |
| Disperser punch | Rotación de fase en graves + saturación leve |
| Bus de drop fuerte | OTT ligero + clipper + limitador para el bus de bajos |
| Drop multibanda (MB) | Drive y OTT solo en medios y altos, dispersor solo en graves |
| Espacio sin ensuciar el sub | Reverb solo en medios y altos (MB con graves apagados) |
| Sub limpio + mids sucios | La regla de oro: sub mono saturado suave, medios rectificados |

## EQ de 8 bandas (funciones de EQ Eight)

El módulo 7 tiene el mismo estilo visual que el resto del rack; de EQ Eight se tomaron solo las
**funciones**. En el panel: gráfico con los puntos de cada banda, botones **1-8** para elegir banda
(doble clic = encender/apagar), y abajo Tipo, Freq, Gain y Q de la banda elegida, más Modo, Edit,
Adapt. Q, HQ, Scale y Salida. Sobre el gráfico: **ANA** (analizador) y **AUD** (Audition).

Edición en el gráfico (como en el manual de EQ Eight):
- Arrastrar un punto: frecuencia y ganancia. En los cortes y el notch, que no tienen ganancia,
  el arrastre vertical cambia la **Q**.
- **Alt + arrastrar** o la **rueda**: Q.
- Arrastrar en una zona vacía dibuja un **recuadro** que selecciona varios puntos; luego se
  mueven todos juntos.
- **Flechas**: izquierda/derecha = frecuencia, arriba/abajo = ganancia (o Q en cortes).
  Con **Shift** los pasos son más grandes.
- **AUD (Audition)**: mientras mantienes presionado un punto, escuchas solo esa banda
  (en campana y notch, la zona de frecuencias que toca).

Calidad de audio:
- Filtros **analog-matched híbridos** en doble precisión: cada banda se diseña de dos formas
  (clásica RBJ y ajustada al filtro analógico) y se usa la más precisa. Así se elimina casi todo el
  "cramping" de agudos sin necesitar HQ.
- **Transición suave** (~15 ms) al mover o automatizar Freq, Gain y Q: sin clics ni "zipper".

| Filtro (44.1 kHz) | Error antes | Error ahora |
|---|---|---|
| Campana +6 dB, 10 kHz | 1.96 dB | 0.26 dB |
| Campana +6 dB, 15 kHz | 3.94 dB | 0.46 dB |
| Campana -9 dB, 12 kHz, Q2 | 2.85 dB | 0.66 dB |
| High shelf +6 dB, 10 kHz | 0.72 dB | 0.07 dB |
| High cut 12, 12 kHz | 21.5 dB | 0.55 dB |
| Low cut 12, 10 kHz, Q2 | 3.33 dB | 0.76 dB |

- **8 bandas**, cada una con encendido propio y 8 respuestas: Low cut 48, Low cut 12, Low shelf,
  Campana, Notch, High shelf, High cut 12 y High cut 48 (dB/oct).
- **Modos** Stereo, L/R y M/S. En L/R y M/S los botones **Edit** cambian entre las dos curvas;
  la otra curva se ve en gris.
- **Adaptive Q**: la Q sube cuando aumenta el realce o el corte, para mantener el volumen más parejo.
- **Scale**: escala la ganancia de todas las bandas que tienen ganancia (shelf y campana).
- **Gain**: nivel de salida del EQ.
- **HQ** (oversampling x2) y **ANA** (espectro de la salida del EQ detrás de la curva).

Rangos usados: frecuencia 10 Hz a 22 kHz, ganancia ±15 dB, Q 0.1 a 18, Scale ±200 %. El manual
de Ableton no publica sus rangos exactos, así que estos son propios.

Precisión medida con la prueba offline: campana +6 dB → 6.00 dB, Low cut 48 una octava abajo →
-48.2 dB, Low cut 12 → -12.3 dB, realce solo en Side con señal mono → 0.00 dB.

## Sidechain en Ableton Live

1. Pon BassRack en la pista del bajo.
2. En el dispositivo, abre la sección **Sidechain** y elige la pista del kick.
3. En el módulo 6 elige **Fuente: Sidechain externo** y **Destino: Solo sub**.
4. Ajusta **SC umbral** hasta ver que el volumen baja con cada golpe.

## Descargar (Windows)

Cada push compila el plugin en GitHub Actions. Entra a **Actions → la última
ejecución → Artifacts → BassRack-Windows**, descomprime el zip y copia
`BassRack.vst3` en `C:\Program Files\Common Files\VST3\`. También incluye
`BassRack.exe` (standalone) para probarlo sin DAW.

## Compilar tú mismo

```bash
cmake -S BassRack -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target BassRack_VST3
```

Prueba offline del DSP (pasa un bajo + kick por todos los presets):

```bash
cmake -S BassRack -B build -DBASSRACK_TESTS=ON
cmake --build build --config Release --target BassRackTest
./build/BassRackTest_artefacts/Release/BassRackTest 48000 512
```
