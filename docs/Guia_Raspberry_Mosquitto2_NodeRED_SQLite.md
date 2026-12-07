# Guía de instalación: Raspberry Pi 5, Mosquitto 2, Node-RED y SQLite

**Plataforma IoT para la red de sensores de la cámara atmosférica IDeTIC**

**Autor:** Vicente Matus Icaza

**Afiliación:** IDeTIC, Universidad de Las Palmas de Gran Canaria

**Fecha:** 7 de diciembre de 2026

**Público:** práctica de laboratorio (Máster y Bloque II de plataformas IoT integradas)

Esta guía instala en una Raspberry Pi 5 un broker **Mosquitto 2**, un flujo **Node-RED** y una base **SQLite** que registra la telemetría MQTT de cinco módulos ESP32. El esquema de tópicos es el de la cámara atmosférica IDeTIC (`chamber/m1` a `chamber/m5`). El documento es autónomo: puede usarse como práctica de plataforma IoT y como puesta en marcha del banco de pruebas de la cámara.

## 1. Objetivo y material

Al terminar, la Pi debe:

- ofrecer MQTT en el puerto 1883 a los ESP32 de la LAN del laboratorio;
- ejecutar Node-RED en el puerto 1880;
- guardar cada lectura en SQLite (una fila por muestra);
- mostrar las 25 filas más recientes en un panel web.

**Material**

- Raspberry Pi 5 con Raspberry Pi OS **Bookworm** de 64 bits, actualizado, con red y acceso a Internet (para NTP y para el script de Node-RED).
- Router dedicado de la cámara, con reserva DHCP (o IP estática) para la Pi y **sin aislamiento de clientes** (client isolation / AP isolation desactivado).
- Cinco ESP32, o un portable, para publicar un mensaje de prueba.
- Este repositorio (`idetic-atmospheric-chamber`), clonado en la Pi. En adelante, `$REPO` es la raíz del clon, por ejemplo `$HOME/idetic-atmospheric-chamber`.

**Puertos**

| Servicio | Puerto | Dirección |
|---|---|---|
| Mosquitto (MQTT) | 1883 | LAN del laboratorio |
| Editor de Node-RED | 1880 | `http://<IP-de-la-Pi>:1880` |
| Panel (dashboard clásico) | 1880/ui | `http://<IP-de-la-Pi>:1880/ui` |

El usuario de Raspberry Pi OS ya no es necesariamente `pi`: desde Bookworm el nombre se elige en el primer arranque. En los comandos use `$HOME` y `$(whoami)`.

## 2. Sistema operativo

1. Instale Raspberry Pi OS Bookworm 64 bits con Raspberry Pi Imager. Active SSH si va a trabajar en remoto.
2. Arranque la Pi, conéctela al router de la cámara y actualice:

```bash
sudo apt update
sudo apt full-upgrade -y
sudo reboot
```

3. Anote la dirección IP de la Pi (`ip -4 addr` o la reserva DHCP del router). Esa dirección será `MQTT_HOST` en el firmware de los ESP32.

## 3. Mosquitto 2

Bookworm incluye **Mosquitto 2.x** en los repositorios de Debian. Esa es la vía recomendada. Si `apt` no ofreciera la rama 2, use el repositorio oficial de Mosquitto (sección 3.4).

### 3.1 Instalación y arranque

```bash
sudo apt update
sudo apt install -y mosquitto mosquitto-clients
sudo systemctl enable --now mosquitto
```

Compruebe que la versión es 2.x:

```bash
mosquitto -h | head -1
```

Debe aparecer una línea del tipo `mosquitto version 2.x.x`.

### 3.2 Configuración: listener 1883

Mosquitto 2, a diferencia de la serie 1.x, **no abre el puerto a la LAN si no hay un `listener`**. Sin esa línea, el broker solo acepta clientes en `localhost`. Los ESP32 de la red no podrán conectar.

Copie la configuración del repositorio (anónima, pensada para la LAN aislada de la cámara). En la Pi el fichero instalado sigue llamándose `chamber.conf`. El origen es el que ya usa el orquestador:

```bash
sudo cp "$REPO/orchestrator/src/orchestrator/broker_config/mosquitto.conf" \
  /etc/mosquitto/conf.d/chamber.conf
sudo systemctl restart mosquitto
```

Ese fichero declara, entre otras cosas:

```
listener 1883
allow_anonymous true
```

`listener 1883` sin dirección de enlace escucha en todas las interfaces, que es lo que necesitan los ESP32 de la LAN. `listener 1883 0.0.0.0` fija el mismo puerto solo en IPv4. El repositorio no guarda una segunda copia: en esta red el efecto es el mismo. En la Pi de la cámara instale solo ese fichero. `teaching/51535-iot/broker/mosquitto.conf` es el broker de las prácticas de 51535, y un segundo `listener 1883` chocaría con este.

El fichero principal `/etc/mosquitto/mosquitto.conf` de Bookworm ya incluye `include_dir /etc/mosquitto/conf.d`. No hace falta un segundo `listener` en el fichero principal: chocaría con este.

`allow_anonymous true` es aceptable **solo** en el router aislado de la cámara. No reenvíe el puerto 1883 a la red de campus ni a Internet.

### 3.3 Paso posterior a contraseñas

Cuando deje de ser una prueba de banco, desactive el acceso anónimo:

```bash
sudo mosquitto_passwd -c /etc/mosquitto/passwd nodered
sudo mosquitto_passwd /etc/mosquitto/passwd m1
# repita para m2, m3, m4 y m5
sudo chown mosquitto:mosquitto /etc/mosquitto/passwd
sudo chmod 640 /etc/mosquitto/passwd
```

En `/etc/mosquitto/conf.d/chamber.conf` sustituya `allow_anonymous true` por:

```
allow_anonymous false
password_file /etc/mosquitto/passwd
```

Reinicie Mosquitto y configure el mismo usuario y contraseña en Node-RED (nodo broker) y en `secrets.ini` de cada ESP32. En una fase siguiente puede añadir un `acl_file` para limitar cada módulo a `chamber/mN/#`.

### 3.4 Repositorio oficial de Mosquitto (solo si hace falta)

Si el paquete de Bookworm no fuera 2.x, siga la documentación de [mosquitto.org/download](https://mosquitto.org/download/) para añadir el repositorio oficial y vuelva a `sudo apt install mosquitto mosquitto-clients`. El `listener` de la sección 3.2 sigue siendo obligatorio.

### 3.5 Comprobaciones

Puerto a la espera en todas las interfaces, no solo en `127.0.0.1`:

```bash
ss -tlnp | grep 1883
```

Debe verse `0.0.0.0:1883` o `[::]:1883`. Si solo aparece `127.0.0.1:1883`, el `listener` no se ha cargado: revise que la copia está en `conf.d` como `chamber.conf` y consulte `journalctl -u mosquitto -e`.

Prueba local de publicación y suscripción (dos terminales):

```bash
mosquitto_sub -h 127.0.0.1 -t 'chamber/#' -v
```

```bash
mosquitto_pub -h 127.0.0.1 -t chamber/m1/temps -m '{"ctrl":1.65,"array":[1.64,1.65,1.66,1.65,1.64],"ts":5}'
```

El suscriptor debe mostrar el tópico y el JSON. Repita la publicación desde un equipo de la LAN, usando la IP de la Pi en lugar de `127.0.0.1`. Si falla en la LAN y funciona en local, revise el aislamiento de clientes del router y el `listener`.

## 4. Node-RED

### 4.1 Instalación con el script oficial

La vía recomendada en Raspberry Pi OS Bookworm (Pi 5 incluida) es el [script oficial de Node-RED](https://nodered.org/docs/getting-started/raspberrypi). Instala una versión actual de Node.js y registra el servicio `nodered`:

```bash
bash <(curl -sL https://raw.githubusercontent.com/node-red/linux-installers/master/deb/update-nodejs-and-nodered)
```

El script pregunta si confirma la instalación y si desea fijar una contraseña de administrador del editor. Conteste que sí a la contraseña: el editor queda entonces protegido en el puerto 1880.

Si prefiere una ejecución no interactiva en una Pi:

```bash
bash <(curl -sL https://raw.githubusercontent.com/node-red/linux-installers/master/deb/update-nodejs-and-nodered) --confirm-pi
```

Habilite e inicie el servicio:

```bash
sudo systemctl enable --now nodered.service
sudo systemctl status nodered.service --no-pager
```

Abra `http://<IP-de-la-Pi>:1880` desde un navegador de la LAN. También vale `http://127.0.0.1:1880` en la propia Pi.

### 4.2 Si el script oficial fallara

1. Compruebe la fecha y la red (`timedatectl`, `ping -c 2 nodered.org`).
2. Instale dependencias de compilación y reintente el mismo script:

```bash
sudo apt install -y build-essential python3 git curl
```

3. No use `sudo apt install nodered` como primera opción: el paquete de Debian suele ir retrasado respecto al script oficial. Solo recúrralo si el script no puede completarse, y anote la versión instalada (`npm list -g node-red` o el mensaje de arranque).

### 4.3 Paleta: SQLite y panel

Hacen falta dos paquetes de paleta:

- `node-red-node-sqlite`, nodo `sqlite` (el SQL va en `msg.topic` y los parámetros en `msg.payload`);
- `node-red-dashboard`, panel clásico en `/ui`.

En el editor: menú, Manage palette, Install, busque cada nombre e instálelo. En la terminal, equivalente:

```bash
sudo apt install -y build-essential python3 sqlite3
cd ~/.node-red
npm install node-red-node-sqlite node-red-dashboard
sudo systemctl restart nodered.service
```

`node-red-node-sqlite` compila el módulo nativo `sqlite3`; por eso se instalan las herramientas de compilación. Si `npm install` falla, revise que existen `build-essential` y `python3`, y vuelva a intentarlo.

Esta práctica usa el dashboard clásico (`node-red-dashboard`), habitual en las prácticas de plataforma IoT. El sucesor `@flowfuse/node-red-dashboard` (Dashboard 2.0) es compatible en espíritu, pero el flujo importado de esta guía está cableado para el clásico (`ui_table` en `/ui`). No mezcle ambos paneles en el mismo flujo.

## 5. Base de datos SQLite

El esquema es el mismo que el del logger Python `deploy/raspberry-pi/logger/mqtt_sqlite_logger.py`, para que Node-RED y el logger sean intercambiables. Las dependencias de ese script están en `deploy/raspberry-pi/logger/requirements.txt` (`paho-mqtt` 2.x).

**Tópicos**

- `chamber/+/temps`: payload JSON `{"ctrl", "array":[5], "ts"}`, con campos opcionales `adc`, `unix_ts`, `unix_ts_ms`, `ntp_ok` y `unit`.
- `chamber/+/status`: `{"state", "pwm", "fan", "uptime_s", "rssi", "fw"}`.

`ts` es el tiempo de arranque del ESP32 (`millis()/1000`), como en el firmware de producción. Si el nodo envía también `unix_ts` (NTP), se guarda en su propia columna. Node-RED añade siempre `recv_ts_utc` y `recv_ts_unix` (reloj de la Pi) en el momento de la recepción.

Cada paquete `temps` genera **una fila por lectura**: `role = ctrl` con `sample_index = -1`, y cinco filas `role = array` con índices 0 a 4. Así quedan registradas las 5 x n muestras de los cinco módulos.

El SQL está en `deploy/raspberry-pi/nodered/schema.sql`. Elija una ruta única, por ejemplo:

```bash
DB=$HOME/chamber_samples.db
```

Use esa misma ruta en el nodo `sqlitedb` del flujo y, si también usa el logger Python, en `--db`.

En el banco de pruebas basta con uno de los dos escritores (Node-RED o el script Python). Si los ejecuta a la vez sobre el mismo fichero, SQLite lo permite en modo WAL, pero duplicará filas.

## 6. Importar el flujo y desplegar

1. En el editor de Node-RED: menú, Import, seleccione `$REPO/deploy/raspberry-pi/nodered/flows/chamber-temps-sqlite-dashboard.json`.
2. Abra el nodo de configuración **sqlitedb** (doble clic en cualquier nodo `sqlite` y luego el lápiz de la base). Sustituya `CHANGE_ME` por su usuario, de modo que la ruta sea la de `$DB`. Mode: `RWC`.
3. El broker MQTT del flujo apunta a `127.0.0.1:1883`, correcto si Node-RED corre en la misma Pi que Mosquitto. Si más adelante pone contraseña al broker, indíquela en la pestaña Security de ese nodo.
4. Pulse **Deploy**.
5. Pulse el inject **Crear tablas** una vez. En la pestaña Debug no debe haber error SQL.
6. Abra `http://<IP-de-la-Pi>:1880/ui`. El grupo "Últimas 25 muestras" se actualiza cada 5 s (inject **Cada 5 s**) y también con **Consultar ahora**.

El flujo ya reserva el árbol de tópicos de la cámara, incluidos los de mando (`chamber/mN/cmd/#`, `chamber/all/cmd/#`), aunque esta práctica solo suscribe telemetría. Los actuadores (ventiladores y lecho calefactado por PWM) se añadirán después sin cambiar la raíz `chamber/`.

## 7. Pruebas

Con el suscriptor de la sección 3.5 todavía abierto, publique un paquete de prueba:

```bash
mosquitto_pub -h 127.0.0.1 -t chamber/m1/temps \
  -m '{"ctrl":1.65,"array":[1.64,1.65,1.66,1.65,1.64],"adc":[2000,2001,2002,2003,2004],"ts":12,"unix_ts":1765100000,"unit":"V"}'
```

En el Debug de Node-RED deben aparecer seis escrituras (un `ctrl` y cinco `array`). El panel `/ui` debe mostrar esas filas. Compruebe también un `status`:

```bash
mosquitto_pub -h 127.0.0.1 -t chamber/m1/status -r \
  -m '{"state":"IDLE","pwm":0.0,"fan":false,"uptime_s":12,"rssi":-50,"fw":"0.1.0-adc-test"}'
```

Consulta directa (con el paquete `sqlite3`, o con Python si no está el cliente):

```bash
sqlite3 "$HOME/chamber_samples.db" < "$REPO/deploy/raspberry-pi/nodered/query_latest25.sql"
```

Cuente filas por módulo y rol:

```bash
sqlite3 "$HOME/chamber_samples.db" \
  "SELECT module_id, role, sample_index, COUNT(*) FROM samples GROUP BY 1,2,3 ORDER BY 1,3;"
```

Una corrida sana con cinco ESP32 acaba con 5 módulos x (1 `ctrl` + 5 `array`) claves distintas. Si aún no hay ESP32, el `mosquitto_pub` anterior ya valida la cadena broker, flujo y base de datos.

Para la prueba con hardware, flashee los cinco ESP32 (`MODULE_ID=m1` a `m5`, `MQTT_HOST` = IP de la Pi) con el firmware de producción en `firmware/esp32-module/` (DS18B20). Copie `firmware/esp32-module/secrets.ini.example` a `secrets.ini` en esa carpeta. Pines y mapa de GPIO: `firmware/esp32-module/include/board_config.h` y `PROJECT_SEED.md`. La marca `ts` es el tiempo de arranque del ESP32, como se describe en la sección 5.

## 8. Mosquitto 1.x frente a 2.x

Las guías de prácticas escritas para Mosquitto 1.x suelen limitarse a `apt install mosquitto` y a probar con `mosquitto_sub`. Eso era suficiente entonces: la serie 1 escuchaba en todas las interfaces y permitía clientes anónimos por defecto.

En Mosquitto 2 cambian dos puntos, y ambos afectan a esta práctica:

- Sin un `listener`, el proceso queda en localhost. Hay que declarar `listener 1883`, como en `orchestrator/src/orchestrator/broker_config/mosquitto.conf`. La forma `listener 1883 0.0.0.0` limita el enlace a IPv4 y no hace falta en esta LAN.
- El acceso anónimo está denegado por defecto. En la LAN aislada se habilita con `allow_anonymous true`. En cuanto la red no esté aislada, pase a `password_file` como en la sección 3.3.

El resto (puerto 1883, tópicos, QoS, persistencia, clientes `mosquitto_pub` / `mosquitto_sub`) se mantiene.

## 9. Referencia rápida de comandos

```bash
# Mosquitto 2
sudo apt install -y mosquitto mosquitto-clients
sudo cp "$REPO/orchestrator/src/orchestrator/broker_config/mosquitto.conf" \
  /etc/mosquitto/conf.d/chamber.conf
sudo systemctl enable --now mosquitto
sudo systemctl restart mosquitto
mosquitto -h | head -1
ss -tlnp | grep 1883
mosquitto_sub -h 127.0.0.1 -t 'chamber/#' -v

# Node-RED
bash <(curl -sL https://raw.githubusercontent.com/node-red/linux-installers/master/deb/update-nodejs-and-nodered)
sudo systemctl enable --now nodered.service
cd ~/.node-red && npm install node-red-node-sqlite node-red-dashboard
sudo systemctl restart nodered.service
```

Editor: `http://<IP-de-la-Pi>:1880`  
Panel: `http://<IP-de-la-Pi>:1880/ui`

## 10. Licencia y mantenimiento

Documento preparado para la cámara atmosférica IDeTIC y para su reutilización como práctica de plataforma IoT. Autor: Vicente Matus Icaza (IDeTIC-ULPGC). No sustituye las normas de seguridad de la cámara (corte térmico, fusible, MOSFET) cuando se pase del banco de pruebas MQTT a calentar el nichrome.
