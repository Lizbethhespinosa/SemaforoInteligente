# Sistema de Semáforo Vial Inteligente con Detección de Infracciones

Proyecto desarrollado en **Arduino Uno** que simula un cruce vehicular y peatonal sincronizado, con conteo regresivo en tiempo real, señalética visual en matriz LED, alertas sonoras de accesibilidad y detección de vehículos que invaden el paso en luz roja mediante sensor ultrasónico.

## Componentes de Hardware
* **Microcontrolador:** Arduino Uno (ATmega328P)
* **Semáforos:** 5 LEDs (3 vehiculares, 2 peatonales) con resistencias de 220 Ω
* **Display:** 7 segmentos de 2 dígitos, cátodo común (`5621AS`) con multiplexado directo
* **Matriz LED:** Módulo 8x8 con controlador `MAX7219` (bus SPI)
* **Sensor:** Ultrasónico `HC-SR04`
* **Audio:** Buzzer piezoeléctrico (con resistencia *pull-down* en paralelo a GND)

## Mapa de Conexiones (Pinout)

| Componente | Pines en Arduino Uno | Notas |
| :--- | :--- | :--- |
| **Semáforo Vehicular** | `D2` (Verde), `D3` (Amarillo), `D4` (Rojo) | Con resistencia de 220 Ω a GND |
| **Semáforo Peatonal** | `D7` (Rojo), `D8` (Verde) | Con resistencia de 220 Ω a GND |
| **Display 5621AS (Segmentos)** | `A0`–`A5` (A–F), `D12` (G) | Multiplexado directo sin driver |
| **Display 5621AS (Dígitos)** | `D0` (Decenas), `D1` (Unidades) | Cátodos comunes |
| **Matriz LED 8x8 (MAX7219)** | `D10` (CS), `D11` (DIN), `D13` (CLK) | Protocolo SPI |
| **Sensor HC-SR04** | `D5` (TRIG), `D6` (ECHO) | Alimentado a 5V |
| **Buzzer** | `D9` (+) | Negativo a GND |

## Requisitos e Instalación
1. Abrir el archivo `.ino` en **Arduino IDE**.
2. Instalar la librería **`LedControl`** (por Eberhard Fahle) desde el Gestor de Bibliotecas (*Sketch > Include Library > Manage Libraries*).
3. Seleccionar la placa **Arduino Uno** y el puerto correspondiente.

> **Nota crítica antes de subir el código:**
> Los pines **`D0` (`RX`)** y **`D1` (`TX`)** controlan los dígitos del display y comparten línea con el puerto USB. **Desconecta los cables de `D0` y `D1` antes de subir el programa** al Arduino y vuelve a conectarlos al finalizar la carga. No habilitar `Serial.begin()` en el código.

## Arquitectura y Lógica del Sistema
* **Ciclo de fases:** Verde vehicular (`30 s`) → Amarillo (`4 s`) → Rojo vehicular / Verde peatonal (`30 s`), garantizando exclusión mutua en todo momento.
* **Ejecución no bloqueante (`millis()`):** Permite gestionar el conteo de segundos, la lectura del sensor cada `250 ms`, el parpadeo de la matriz y los tonos del buzzer sin congelar el microcontrolador.
* **Refresco de display (`Timer1`):** Una interrupción por hardware cada `2 ms` alterna los dígitos del `5621AS` en segundo plano, evitando parpadeos cuando el sensor realiza mediciones (`pulseIn()`).
* **Detección de infracciones:** El sensor único `HC-SR04` está calibrado para detectar vehículos entre `4.0 cm` y `13.8 cm` (ignorando el suelo de la maqueta a `~15 cm`) y requiere 3 lecturas consecutivas durante la fase roja para disparar la alarma sonora y visual.

## Autores
* [Lizbeth Espinosa Mendoza]
* [Dahiana Bran Agudelo]