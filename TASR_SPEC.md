# TASR: motor tonal adaptativo para tsrossa

Especificación v1 · borrador del 23 de diciembre de 2026

## Objetivo y límites

Un procesador original, inspirado en la idea de Bloom: medir la forma espectral de la música y corregirla suavemente hacia un balance objetivo. No copia código, algoritmo, interfaz ni nombre de oeksound.

- Vive solo en el modo DSP de 64 bits.
- El camino bit-perfect y el motor USB no se tocan.
- La estructura de archivos es provisional hasta auditar el código real del repositorio.

## Decisiones al combinar las propuestas

| Tema | Decisión v1 | Motivo |
| --- | --- | --- |
| Núcleo | 8 bandas TPT-SVF, sin FFT | Sin latencia añadida y fácil de probar. Tiene menos resolución que una STFT, así que el analizador queda intercambiable |
| Normalización | Promedio en dB, no suma de energías | Con la suma lineal domina el grave y cada bombo levantaría los agudos |
| Controles de tono | Dentro del objetivo | Si se suman por fuera, son un EQ fijo incluso con Amount en 0 |
| Ganancias | Resolver la interacción entre filtros | Los filtros se solapan y sus ganancias se acumulan |
| Compensación de nivel | Un solo trim de banda ancha, lento | Un valor por banda cambiaría el tono |
| Hilo de análisis | Ninguno | El cálculo de control es mínimo |
| Precisión | Double | El modo DSP ya trabaja en 64 bits |
| ISO 226 | Fuera de v1 | El objetivo se calibra con material de referencia |

## Cadena de señal

Decoder → Float64 → TASR → PEQ → compresor → limitador → dither → USB

TASR va antes del PEQ para no deshacer la corrección de los audífonos. El orden actual debe confirmarse en la auditoría.

## Análisis y adaptación

Bandas: 45, 100, 250, 630, 1600, 3800, 8500 y 16000 Hz. Medición con pasabanda (Q ≈ 1), pasabajos en B1 y pasaaltos en B8. La detección es común para L y R.

- `L_i = 10·log10(E_i + ε)` nivel de la banda i
- `N_i = L_i − Σ w_j·L_j` forma espectral (Σ w = 1)
- `D_i = (T_i + U_i) − N_i` — T: objetivo, U: controles de tono
- `G_i = clip(A·(D_i − Σ w_j·D_j), ±Gmax)` corrección deseada
- `g = M⁻¹·G` ganancia real de cada filtro

`M[i][j]` son los dB que produce el filtro j en el centro de la banda i por cada dB de ganancia. Se invierte al configurar la frecuencia de muestreo, fuera del hilo de audio, y `g` también se limita.

`T_i` se obtiene pasando material de referencia por este mismo analizador, porque depende del ancho de cada filtro.

- Silencio: por debajo de −60 dBFS las ganancias vuelven a 0.
- Banda vacía: si `N_i` queda más de 24 dB bajo el objetivo, no se realza. Ahí solo subiría ruido.
- Balística: attack cuando la banda sube y release cuando baja, más lentos en graves.

## Reconstrucción

Low shelf en B1 (~70 Hz), campanas en B2 a B7 y high shelf en B8 (~12 kHz). Coeficientes actualizados cada ~1.3 ms e interpolados.

```cpp
// Campana TPT-SVF (formulación de A. Simper). Con 0 dB, y == x.
struct Bell {
    double a1, a2, a3, m1, ic1 = 0, ic2 = 0;
    void set(double fc, double q, double dB, double fs) {
        const double A = std::pow(10.0, dB / 40.0);
        const double g = std::tan(M_PI * fc / fs);
        const double k = 1.0 / (q * A);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        m1 = k * (A * A - 1.0);
    }
    double process(double x) {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return x + m1 * v1;
    }
};
```

- Low shelf: `g = tan(…)/√A`, `k = 1/q`, `y = x + k(A−1)·v1 + (A²−1)·v2`
- High shelf: `g = tan(…)*√A`, `k = 1/q`, `y = A²·x + k(1−A)A·v1 + (1−A²)·v2`

## Valores iniciales

Son puntos de partida para afinar de oído.

| Parámetro | Valor |
| --- | --- |
| Amount | 3.5 de 10 (A = Amount/7, máximo 1) |
| Gmax | ±3 dB, opción de ±6 dB |
| Attack / Release | 80 ms / 600 ms |
| Trim de nivel | constante de 2 s, máximo ±3 dB, 0 con Amount en 0 |
| Controles de tono | Lows, Lo-mids, Hi-mids, Highs |

## Para la versión 2

- Squash (Amount 7 a 10): compresión ascendente y descendente por banda, con entrada progresiva. El reproductor puede medir la pista completa y calibrar el umbral solo.
- Mid/Side: con Link y Focus. El Side necesita su propio umbral relativo al Mid para no amplificar ruido.
- Reference Lock: guardar el promedio de `N_i` de una canción o álbum como objetivo, limitado a ±3 dB.
- Más resolución: analizador de 24 bandas o STFT si las 8 bandas se quedan cortas.

## Pruebas de aceptación

1. Con Amount en 0, la salida de TASR es idéntica a su entrada, muestra por muestra.
2. Con la entrada 12 dB más baja (sobre el umbral), las ganancias difieren menos de 0.1 dB.
3. Con material igual al objetivo y controles en 0, las ganancias quedan cerca de 0 dB.
4. En silencios y fade-outs no sube el ruido.
5. El modo bit-perfect entrega los mismos buffers USB que antes del cambio.
6. Activar, desactivar y mover controles no produce clics.
7. En el HONOR X5c, 30 minutos a la frecuencia más alta que admita el DAC sin cortes.

Prompt para Freebuff:

```text
Guarda este documento en el repositorio como TASR_SPEC.md y pega esto:

Lee TASR_SPEC.md. Trabaja en dos etapas.

ETAPA 1, solo auditoría. No modifiques ningún archivo.
Localiza con rutas y funciones reales: decodificación, conversión a float64,
orden de la cadena DSP (PEQ, compresor, limitador, dither), bypass, salida USB,
paso de parámetros de Compose a C++ por JNI, y cómo se compila y se prueba.
Señala todo lo que contradiga la especificación.
Detente y espera mi aprobación.

ETAPA 2, después de aprobar. Implementa solo la v1.
- Orden: filtros SVF, analizador, adaptación, integración, controles.
- Después de cada paso compila, ejecuta las pruebas y haz un commit.
- No modifiques el motor USB ni el camino bit-perfect.
- En el hilo de audio: sin reservas de memoria, locks, logs ni E/S.
- Escribe pruebas de host en C++ para las pruebas de aceptación 1 a 4.
- Si algo no se puede verificar, dilo; no lo des por hecho.
```

## Fuentes

- Manual de Bloom, oeksound
- Sitio de tsrossa
