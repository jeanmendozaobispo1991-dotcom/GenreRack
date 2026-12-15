# BassRack

Rack de efectos VST3 para **bass music** (dubstep, riddim, neuro / DnB, brostep).
Reúne en un solo plugin los procesos que los productores más conocidos del género
usan en sus drops. Es el primer rack de **GenreRack**: después vendrán EDM y
Progressive House.

> No copia ningún plugin comercial. Cada módulo implementa el **proceso** que se hace
> con ese tipo de herramienta. Los nombres entre paréntesis solo indican en qué se inspira.

## Cadena de señal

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
| 4 | Multibanda OTT | Compresión hacia arriba y hacia abajo en 3 bandas (88 Hz / 2.5 kHz) con depth, tiempo, arriba, abajo | Preset OTT de Ableton / Xfer OTT |
| 5 | Dispersor | Hasta 32 filtros all-pass en cadena: rota la fase y da golpe sin subir picos | Kilohearts Disperser (Noisia) |
| 6 | LFO / Sidechain | Volumen rítmico sincronizado al tempo (6 formas) o ducking con un kick por la entrada sidechain; destino: todo, solo sub o solo medios | Xfer LFO Tool, sidechain al kick |
| 7 | EQ Eight | 8 bandas con el flujo de trabajo del EQ Eight de Ableton Live (ver abajo) | Ableton EQ Eight |
| 8 | Clipper | Recorte suave o duro con sobremuestreo x4 | StandardCLIP, KClip |
| 9 | Limiter | Limitador de picos con lookahead de 1.5 ms y techo | FabFilter Pro-L |

Global: entrada, salida y **mix** (mezcla paralela con la señal seca, alineada en latencia).

Un módulo apagado no colorea el sonido: con todo apagado, el plugin devuelve la señal
idéntica bit a bit, solo con la latencia (unos 4 ms).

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
| Sub limpio + mids sucios | La regla de oro: sub mono saturado suave, medios rectificados |

## EQ de 8 bandas (estilo EQ Eight)

Pulsa **ABRIR EQ EIGHT** en el módulo 7: se abre una ventana compacta con la misma distribución
que EQ Eight. A la izquierda Freq / Gain / Q de la banda seleccionada; al centro el gráfico con
una sola curva y los puntos numerados; abajo las 8 casillas (menú del tipo de filtro con icono +
cuadrito de encendido); a la derecha Mode, Edit, Adapt. Q, Scale y Gain. Arriba, **ANA**
(analizador) y **HQ** (oversampling x2). Clic fuera de la ventana o en X para cerrarla.

- **8 bandas**, cada una con encendido propio y 8 respuestas: Low cut 48, Low cut 12, Low shelf,
  Campana, Notch, High shelf, High cut 12 y High cut 48 (dB/oct).
- **Modos** Stereo, L/R y M/S. En L/R y M/S los botones **Edit** cambian entre las dos curvas;
  la otra curva se ve en gris.
- **Adaptive Q**: la Q sube cuando aumenta el realce o el corte, para mantener el volumen más parejo.
- **Scale**: escala la ganancia de todas las bandas que tienen ganancia (shelf y campana).
- **Gain**: nivel de salida del EQ.
- **HQ** (oversampling x2) y **ANA** (espectro de la salida del EQ detrás de la curva).
- En el gráfico: arrastra un punto para cambiar frecuencia y ganancia, **Alt + arrastrar** o la
  **rueda** del mouse para la Q.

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
