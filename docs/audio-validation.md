# Validación musical y de reproductores

El analizador sigue onsets locales con resolución de unos 5,8 ms y adapta
el período a cambios graduales. Un BPM etiquetado elegido conserva la rejilla
fija. No detecta compás ni downbeat.
Los beats nuevos usan `number = 0` (posición de compás desconocida), que se
conserva en la biblioteca. ANLZ necesita números 1–4: el escritor aplica un
ciclo convencional únicamente en la salida. No equivale a compás confirmado.
Las rejillas antiguas mantienen su numeración; se requiere reanálisis para
actualizar su semántica. No hay migración que pueda inferir su procedencia.

## Ensayos reproducibles

`QT_QPA_PLATFORM=offscreen build/open-deck-tests-analysis exactKeys estimatesPulseTempo followsChangingTempo keyUsesAudioAfterTwoMinutes`

Las 24 tonalidades se comprueban con tríadas aisladas mayores y menores,
tanto en chroma como en WAV sintetizado pasando por FFmpeg y FFT.
Son pruebas de regresión, no una medida de exactitud sobre música comercial.

El ensayo temporal usa pulsos de 120 segundos a 72, 128 y 174 BPM.
Reporta error firmado de BPM, fase inicial respecto al pulso más próximo,
y deriva acumulada (tiempo entre primer y último beat menos la duración
esperada de esos intervalos). Las rampas de 100→150 y 150→100 BPM en 90 segundos
comparan cada beat con tiempos conocidos y verifican su persistencia.
Un ensayo con silencio inicial de 125 segundos verifica análisis tonal tardío.
La confianza tonal es el margen relativo de las dos mejores hipótesis: no es
probabilidad calibrada; valores inferiores a 0,25 llevan `?` en la interfaz.
Se almacena con migración de esquema 6; las pistas antiguas parten de confianza 0.

## Validación física pendiente

Ningún modelo ni firmware queda certificado por las pruebas automáticas.
Completar una fila por combinación real, sin extrapolar a otros firmwares:

| Modelo exacto | Firmware leído en equipo | USB / formato | Revisión del software | Resultado / evidencia |
|---|---|---|---|---|
| Pendiente de equipo | Pendiente | Pendiente | Pendiente | No validado |

Para cada combinación:
1. Exportar una biblioteca de prueba con audio autorizado, playlists, cues,
   loops y análisis; guardar revisión del código y manifiesto de archivos.
2. Verificar carga y navegación, caracteres especiales, orden de playlists,
   duración, BPM, tonalidad y formas de onda.
3. Comprobar cues y loops contra tiempos conocidos, cuantización y alineación
   al comienzo y al final. Revisar manualmente la posición de compás.
4. Probar exportación incremental, reconexión y lectura tras expulsión segura.
5. Registrar resultados por caso, fotografías o vídeo y errores exactos.

Un resultado satisfactorio sólo cubre la combinación ensayada. No anunciar
compatibilidad profesional sin evidencia física y revisión musical.

## Medición local (pulsos, inicio desplazado 137 ms)

| BPM real | Error BPM | Fase inicial (ms) | Deriva a ~120 s (ms) |
|---|---:|---:|---:|
| 72 | +0.027439 | -3.485 | +3.946 |
| 128 | -0.000774 | -3.485 | -0.728 |
| 174 | -0.286765 | -3.485 | +3.059 |

La fase y la deriva son métricas distintas: la segunda no incluye el error
inicial. El BPM de la tabla es el resumen global; el tempo de cada beat se
calcula desde el intervalo local. Las rampas dieron errores máximos de
4,691 ms (aceleración) y 4,671 ms (desaceleración). Los límites de regresión
son 10 ms para estos ensayos sintéticos y 1 BPM para el resumen global.
No representan una garantía de exactitud sobre música real: síncopas, cambios
abruptos y pasajes sin transitorios claros pueden requerir corrección manual.

## Conversión

Por defecto se conservan frecuencia y canales. FLAC usa PCM entero de al menos
la profundidad original, con verificación por hash del PCM decodificado.
Fuentes con pérdida usan float de 32 bits en modo nativo; no recupera información
perdida ni se etiqueta como conversión sin pérdida del original.
La opción de compatibilidad solicita 44,1 kHz/16 bits/estéreo explícitamente.
La prueba de conservación cubre FLAC 96 kHz/24 bits/6 canales. La resolución
nativa no implica compatibilidad con todos los reproductores.
