# Guía de instalación: Raspberry Pi 5, Mosquitto 2, Node-RED y SQLite

**Plataforma IoT para la red de sensores de la cámara atmosférica IDeTIC**

Documento complementario a la «Guía del laboratorio, Bloque II» (`Guia_Bloque_II.pdf`) del Máster GreenTech, asignatura Internet de las Cosas (CURSO-IOT). Se coloca junto a ese guion en la carpeta `Bloque II - Diseño y despliegue de plataformas IoT integradas/Practicas/`.

**Autor:** Vicente Matus Icaza

**Afiliación:** IDeTIC, Universidad de Las Palmas de Gran Canaria

**Fecha:** 7 de diciembre de 2026

**Público:** puesta en marcha de la pasarela de la cámara y, si se desea, preparación de una Pi 5 alineada con el Bloque II

Esta guía no sustituye la «guía de preparación» ni los guiones P4 a P7 del paquete de código del Bloque II (`preparacion`, `P4`, `P5`, `P6`, `P7`). Aplica la misma plataforma (Raspberry Pi, Mosquitto, Node-RED, SQLite y FlowFuse Dashboard) al árbol de tópicos de la cámara atmosférica IDeTIC: `chamber/m{N}/temps`, `chamber/m{N}/state` y, reservados, `chamber/m{N}/cmd` y `chamber/all/cmd`. El panel de esta práctica es solo de consulta, como el de P7: la actuación y una interfaz de mando quedan fuera (en el máster, Bloque III).

## 1. Qué prescribe el Bloque II (resumen)

La «Guía del laboratorio, Bloque II» (José A. Rabadán) incorpora la Raspberry Pi como pasarela: recibe, interpreta, conserva y ofrece una vista consultable, sin modificar el contrato de mensajes de P3 ni trasladar a la Pi la autoridad del control local. El itinerario de 16 horas es P4 (pasarela MQTT), P5 (interpretación y calidad), P6 (persistencia SQLite) y P7 (consulta visual). La implementación docente elegida es Node-RED, SQLite y **FlowFuse Dashboard**.

De esa guía, y en particular de su Figura 1 y de las secciones 2, 4 y 6, se toman aquí como referencia:

| Elemento | Convenio del Bloque II |
|---|---|
| Equipo de referencia | Raspberry Pi 4 Model B de 4 GB, fuente oficial USB-C 5,1 V / 3 A, microSD de alta resistencia (32 GB o más), carcasa ventilada, Ethernet |
| Pi 5 | Alternativa válida; hay que comprobar instalación, fuente y refrigeración. No exige cambiar los flujos |
| Red | Pi por Ethernet, nodos por Wi-Fi de 2,4 GHz, LAN común **sin aislamiento de clientes**, reserva DHCP (ejemplo `192.168.1.60`, sujeto a la red real) |
| Sin GPIO entre Pi y ESP32 | Solo comunicación IP a través del router |
| Mosquitto | Puerto **1883**, accesible en la LAN y en local |
| Node-RED | Solo en **127.0.0.1:1880**; el editor y el panel se abren por **túnel SSH** |
| Rutas web | Editor `/editor`; panel `/dashboard/laboratorio` |
| Cuentas | SSH: usuario `iot`. Servicio de Node-RED y SQLite: `iotlab` (sin sudo) |
| MQTT | Cuentas con privilegios mínimos: en el aula, `nodo_a` / `nodo_b`, `nodered_lectura` y `docente` |
| SQLite | Archivo local de cada instalación; el esquema se crea **antes** de activar las escrituras; se conserva entre sesiones; modo WAL |
| Panel | Consulta, sin autoridad de mando |

Este documento compacta, para la cámara, la recepción (P4), la persistencia (P6) y la consulta (P7). No implementa la validación por magnitud ni la deduplicación de P5 y P6: el contrato de la cámara (`sensors` con `rom` y `c`, más `ts`) es distinto del de A/B con BME280. Si también cursa el Bloque II, complete primero la guía de preparación y su comprobación previa (SSH, servicios y versiones) y no mezcle en el mismo flujo los `P4_Flujo_Completo.json` a `P7_Flujo_Completo.json` con el flujo de la cámara.

## 2. Objetivo de esta práctica (cámara)

Al terminar, la Pi debe:

- ofrecer MQTT en el puerto 1883 a los ESP32 de la LAN (tópicos `chamber/`);
- ejecutar Node-RED solo en `127.0.0.1:1880`, con editor en `/editor` y panel FlowFuse en `/dashboard/laboratorio`;
- guardar cada lectura en SQLite, en `/home/iotlab/chamber_samples.db`;
- mostrar las 25 filas más recientes en el panel de consulta.

**Material.** Raspberry Pi 5 (alternativa reconocida en el Bloque II) con Raspberry Pi OS Bookworm de 64 bits, fuente y refrigeración adecuadas al modelo, red e Internet (NTP y script de Node-RED). Router dedicado de la cámara, con reserva DHCP (o IP estática) y sin aislamiento de clientes. Cinco ESP32, o un portable, para un mensaje de prueba. Este repositorio (`idetic-atmospheric-chamber`) se clona en el directorio personal de la cuenta que administra la Pi, antes de instalar Mosquitto (paso 6 de la sección 3). El equipo Windows se mantiene para programar los ESP32 y para el túnel SSH, como en el Bloque II.

**Puertos y accesos**

| Servicio | Dónde escucha | Cómo se abre |
|---|---|---|
| Mosquitto (MQTT) | 1883 en la LAN y en local | Los ESP32 usan la IP de la Pi; en la propia Pi, `127.0.0.1` |
| Editor de Node-RED | Solo `127.0.0.1:1880/editor` | Túnel SSH, luego `http://127.0.0.1:1880/editor` |
| Panel FlowFuse | Solo `127.0.0.1:1880/dashboard/laboratorio` | El mismo túnel, luego esa URL |

## 3. Sistema operativo y cuentas

1. Instale Raspberry Pi OS Bookworm 64 bits con Raspberry Pi Imager. Active SSH. En el aula del máster, si ya dispone de una imagen de la guía de preparación, use esa imagen y pase a las comprobaciones.
2. Arranque la Pi, conéctela por Ethernet al router y actualice:

```bash
sudo apt update
sudo apt full-upgrade -y
sudo reboot
```

3. Sincronice la hora del sistema antes de escribir en SQLite (criterio del Bloque II): `timedatectl status` debe mostrar NTP sincronizado (`systemd-timesyncd` suele estar activo en Bookworm).
4. Si las cuentas no vienen en la imagen, créelas. `iot` administra la Pi por SSH; `iotlab` ejecuta Node-RED y es dueña del archivo SQLite, **sin sudo**:

```bash
sudo adduser --gecos "Administracion IoT" iot
sudo adduser --gecos "Servicio Node-RED y SQLite" iotlab
sudo usermod -aG iotlab iot
```

Fije contraseñas o claves en la propia Pi. Las claves privadas no se añaden a este repositorio ni al ZIP, igual que en el Bloque II.
5. Anote la dirección IP de la Pi (`ip -4 addr` o la reserva DHCP). El ejemplo del Bloque II es `192.168.1.60`; use la de su red. Esa dirección será `MQTT_HOST` en el firmware de los ESP32.
6. En la cuenta con la que administra la Pi, clone este repositorio y defina `$REPO`. Hágalo antes de la sección 4. En el aula esa cuenta suele ser `iot`; en la cámara puede ser otra, por ejemplo `chamber`. Los comandos usan `$HOME`, así que la ruta sigue el directorio personal de quien está conectado. Si clona en otro sitio, adapte `REPO` a esa ruta.

```bash
sudo apt install -y git
cd "$HOME"
git clone https://github.com/inventor-loco/idetic-atmospheric-chamber.git
export REPO="$HOME/idetic-atmospheric-chamber"
```

La orden `export` solo dura la sesión de terminal en curso; para dejarla fijada, ejecute `echo 'export REPO="$HOME/idetic-atmospheric-chamber"' >> ~/.bashrc`.

La cuenta de servicio `iotlab` debe poder leer los ficheros que importa. El clon queda en `$HOME/idetic-atmospheric-chamber`: los comandos que usan `$REPO` se ejecutan como la cuenta que clonó, con `sudo` cuando el destino no pertenece a esa cuenta. El JSON del flujo de Node-RED puede importarse desde el PC Windows en el editor del navegador, o copiarse a una ruta que `iotlab` pueda leer.

## 4. Mosquitto 2

Bookworm incluye **Mosquitto 2.x** en los repositorios de Debian. Esa es la vía recomendada. La Figura 1 del Bloque II sitúa el broker en el puerto 1883, en la LAN y en local. Si `apt` no ofreciera la rama 2, use el repositorio oficial ([mosquitto.org/download](https://mosquitto.org/download/)) y vuelva a instalar.

### 4.1 Instalación y arranque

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

#### Arranque en cada inicio

`sudo systemctl enable --now mosquitto` deja el servicio preparado para arrancar en cada inicio (`enable`) y lo pone en marcha ahora (`--now`).

Compruebe el alta:

```bash
systemctl is-enabled mosquitto
```

Debe imprimir `enabled`.

La comprobación real es un reinicio, sin volver a arrancar el servicio a mano. Ejecute `sudo reboot`. Cuando vuelva a entrar en la Pi:

```bash
systemctl status mosquitto
sudo ss -tlnp | grep 1883
```

`systemctl status` debe mostrar `active (running)`, y `ss` el puerto 1883.

Para dejar de arrancarlo en cada inicio, ejecute `sudo systemctl disable mosquitto`.

### 4.2 Configuración: listener 1883

Mosquitto 2, a diferencia de la serie 1.x, **no abre el puerto a la LAN si no hay un `listener`**. Sin esa línea, el broker solo acepta clientes en `localhost`. Los ESP32 de la red no podrán conectar. La «Guía del laboratorio, Bloque II» no incluye un `mosquitto.conf`: esa parte vive en la guía de preparación del paquete. Si esa preparación aún supone los valores por defecto de Mosquitto 1.x, en Bookworm hay que añadir de todos modos el `listener`.

```bash
sudo cp "$REPO/orchestrator/src/orchestrator/broker_config/mosquitto.conf" \
  /etc/mosquitto/conf.d/chamber.conf
sudo systemctl restart mosquitto
```

El fichero del repositorio es un fragmento de `conf.d`. Solo añade lo que el `/etc/mosquitto/mosquitto.conf` de Bookworm no trae:

```
listener 1883
allow_anonymous true
log_type warning
log_type error
log_type notice
```

`listener 1883` sin dirección de enlace escucha en todas las interfaces (IPv4 y IPv6). Eso cubre el puerto 1883 en la LAN y en local que pide la Figura 1. `listener 1883 0.0.0.0` fija el mismo puerto solo en IPv4. En esta red el efecto para los ESP32 es el mismo, así que la guía instala el fichero del orquestador y no una segunda copia. En la Pi de la cámara use solo ese fichero: `teaching/51535-iot/broker/mosquitto.conf` es el broker de las prácticas de 51535, y un segundo `listener 1883` chocaría con este.

El fichero principal ya incluye `include_dir /etc/mosquitto/conf.d`, y también `persistence true`, `persistence_location /var/lib/mosquitto/` y `log_dest file /var/log/mosquitto/mosquitto.log`. La persistencia y ese destino de registro vienen de ahí y no deben repetirse en `chamber.conf`. Mosquitto 2 no arranca si `persistence_location` o el mismo `log_dest file` aparecen dos veces. No añada un segundo `listener` en el fichero principal.

Si `sudo systemctl restart mosquitto` falla, el servicio no muestra la línea que sobra. Ejecute el broker en primer plano para verla:

```bash
sudo mosquitto -c /etc/mosquitto/mosquitto.conf -v
```

El mensaje indica el fichero y la línea que hay que quitar (por ejemplo `Duplicate persistence_location`).

`allow_anonymous true` sirve solo para una **primera prueba de banco** en el router aislado de la cámara. El Bloque II, en su sección 6, trabaja con cuentas MQTT de privilegio mínimo, no con acceso anónimo. En cuanto cierre esa prueba, pase a la sección 4.3.

### 4.3 Cuentas MQTT (alineadas con el Bloque II)

En el aula, el Bloque II define `nodo_a` / `nodo_b` (publicación de A y B), `nodered_lectura` (solo lectura de telemetría) y `docente` (observación, sin órdenes arbitrarias). En la cámara el mapeo es:

| Cuenta | Uso en la cámara |
|---|---|
| `m1` a `m5` | Cada ESP32 publica `chamber/mN/#` y puede suscribir `chamber/mN/cmd/#` y `chamber/all/cmd/#` |
| `nodered_lectura` | Node-RED solo se suscribe a `chamber/+/temps` y `chamber/+/state` |
| `docente` | Observación y diagnóstico, sin publicar órdenes |

```bash
sudo mosquitto_passwd -c /etc/mosquitto/passwd nodered_lectura
sudo mosquitto_passwd /etc/mosquitto/passwd docente
sudo mosquitto_passwd /etc/mosquitto/passwd m1
# repita para m2, m3, m4 y m5
sudo chown root:mosquitto /etc/mosquitto/passwd && sudo chmod 640 /etc/mosquitto/passwd
```

En `/etc/mosquitto/conf.d/chamber.conf` sustituya `allow_anonymous true` por:

```
allow_anonymous false
password_file /etc/mosquitto/passwd
```

Reinicie Mosquitto. Configure el usuario `nodered_lectura` en el nodo broker del flujo, y `m1` a `m5` en el `secrets.ini` de cada ESP32. En una fase siguiente puede añadir un `acl_file` que limite cada módulo a su subárbol.

Con `allow_anonymous false`, `mosquitto_sub` y `mosquitto_pub` sin credenciales fallan con `Connection Refused: not authorised`. Indique el usuario y la contraseña: `-u <usuario> -P '<contraseña>'`.

Si la conexión autenticada también falla, recorra esta lista:

- El usuario figura en `/etc/mosquitto/passwd`. Use `mosquitto_passwd -c` solo al crear el primer usuario: `-c` borra el fichero y deja únicamente esa cuenta.
- Permisos del fichero: `sudo chown root:mosquitto /etc/mosquitto/passwd && sudo chmod 640 /etc/mosquitto/passwd`.
- `chamber.conf` contiene la línea `password_file /etc/mosquitto/passwd`, y Mosquitto se ha reiniciado después de guardarla.
- Si añade un `acl_file`, aplique el mismo dueño y el mismo modo (`root:mosquitto`, `640`) para que el broker pueda leerlo.
- Consulte `/var/log/mosquitto/mosquitto.log`.

### 4.4 Comprobaciones

```bash
ss -tlnp | grep 1883
```

Debe verse `0.0.0.0:1883` o `[::]:1883`. Si solo aparece `127.0.0.1:1883`, el `listener` no se ha cargado: revise `chamber.conf` y `journalctl -u mosquitto -e`.

En dos terminales de la Pi:

```bash
mosquitto_sub -h 127.0.0.1 -t 'chamber/#' -v
```

```bash
mosquitto_pub -h 127.0.0.1 -t chamber/m1/temps -m '{"sensors":[{"rom":"28aabbccddeeff00","c":23.4}],"ts":5}'
```

Si ya desactivó el anónimo, añada `-u` y `-P`. Repita la publicación desde un equipo de la LAN, usando la IP de la Pi. Si falla en la LAN y funciona en local, revise el aislamiento de clientes y el `listener`.

## 5. Node-RED

### 5.1 Instalación con el script oficial, cuenta `iotlab`

La «Guía del laboratorio, Bloque II» remite a la documentación de Node-RED y a la guía de preparación del paquete; no copia aquí el comando de instalación. En una Pi 5 con Bookworm, la vía alineada con [nodered.org/docs/getting-started/raspberrypi](https://nodered.org/docs/getting-started/raspberrypi) es el script oficial, ejecutado de modo que el **servicio corra como `iotlab`** (sin sudo), como indica la Figura 1:

```bash
sudo apt install -y build-essential python3 git curl
bash <(curl -sL https://raw.githubusercontent.com/node-red/linux-installers/master/deb/update-nodejs-and-nodered) --confirm-pi --nodered-user=iotlab
sudo systemctl enable --now nodered.service
sudo systemctl status nodered.service --no-pager
```

Si la guía de preparación del máster instala Node-RED de otra forma sobre una imagen ya comprobada, siga esa guía en el aula y, aun así, verifique que el proceso pertenece a `iotlab` y que el editor no queda expuesto en la LAN (sección 5.2).

### 5.2 Solo localhost, editor y panel

Edite `/home/iotlab/.node-red/settings.js` e integre el fragmento de `$REPO/deploy/raspberry-pi/settings-fragment.js`:

```
uiHost: "127.0.0.1",
httpAdminRoot: "/editor",
```

Reinicie el servicio (`sudo systemctl restart nodered.service`). Node-RED debe escuchar solo en `127.0.0.1:1880`. Desde el equipo Windows (o desde otro de la LAN), abra un túnel, como en el Bloque II:

```bash
ssh -L 1880:127.0.0.1:1880 iot@192.168.1.60
```

Sustituya la IP por la de su Pi. En el navegador de esa máquina:

- editor: `http://127.0.0.1:1880/editor`
- panel: `http://127.0.0.1:1880/dashboard/laboratorio` (tras importar el flujo)

No abra el puerto 1880 en la LAN. El túnel conserva el modelo de accesos del Bloque II (editor con privilegio de desarrollo; consulta del panel sin cambiar permisos MQTT).

### 5.3 Paleta: SQLite y FlowFuse Dashboard

El Bloque II elige **FlowFuse Dashboard**, no el dashboard clásico (`node-red-dashboard`, ruta `/ui`). Instale exactamente estos paquetes, como usuario `iotlab`:

```bash
sudo apt install -y build-essential python3 sqlite3
sudo -u iotlab bash -lc 'cd ~/.node-red && npm install node-red-node-sqlite @flowfuse/node-red-dashboard'
sudo systemctl restart nodered.service
```

También puede instalarlos desde el editor: menú, Manage palette, Install. `node-red-node-sqlite` compila el módulo nativo `sqlite3`; por eso se instalan las herramientas de compilación.

No instale `node-red-dashboard` en este flujo: los nodos `ui-page`, `ui-group` y `ui-table` son de FlowFuse Dashboard 2.0. No mezcle ambos paneles.

### 5.4 Si el script oficial fallara

1. Compruebe la fecha y la red (`timedatectl`, `ping -c 2 nodered.org`).
2. Reintente el mismo script con `build-essential`, `python3`, `git` y `curl` ya instalados.
3. No use `sudo apt install nodered` como primera opción: el paquete de Debian suele ir retrasado. Solo recúrralo si el script no puede completarse, y anote la versión.

## 6. Base de datos SQLite

Ruta de referencia, dueño `iotlab`, archivo local conservado entre sesiones (criterio P6):

```bash
sudo -u iotlab touch /home/iotlab/chamber_samples.db
```

El esquema `$REPO/deploy/raspberry-pi/nodered/schema.sql` es el **mismo** que el del logger Python `deploy/raspberry-pi/logger/mqtt_sqlite_logger.py`, para que ambos escritores sean intercambiables. `status` guarda `fan_in` y `fan_out` (el campo único `fan` ya no existe). Se activa `PRAGMA journal_mode=WAL`, como en el logger y en el criterio de pruebas del Bloque II.

**Tópicos de la cámara** (no se cambia el contrato de la cámara para adaptarlo al de P3):

- `chamber/+/temps`: `{"sensors":[{"rom","c"}], "ts"}`. Cada sonda va con su ROM.
- `chamber/+/state`: `{"state", "duty", "pwm", "relays":{"spare","inlet","outlet","heater"}, "fan_in", "fan_out", "relay_spare", "relay_heater", "faults", "uptime_s", "rssi", "fw"}`. Los cuatro valores de `relays` son booleanos.

`ts` es el tiempo de arranque del ESP32 (`millis()/1000`), análogo al `uptime_ms` del Bloque II (tiempo desde el arranque, no una fecha). Si el nodo envía también `unix_ts` (NTP), se guarda en su columna. Node-RED añade siempre `recv_ts_utc` y `recv_ts_unix` en la recepción.

**Unidad de la recepción.** En el Bloque II la recepción UTC se guarda en **milisegundos** desde 1970. En este esquema, `recv_ts_unix` está en **segundos** (igual que `time.time()` del logger Python). No se ha cambiado la columna, para no romper la intercambiabilidad. El equivalente en milisegundos es `recv_ts_unix * 1000` (la consulta `query_latest25.sql` ya lo devuelve como `recv_ts_unix_ms`).

Cada paquete `temps` genera una fila por sonda: `role` es el ROM y `value` es `c`.

Cree el esquema **antes** de activar las escrituras (P6): en el flujo, pulse **Crear tablas** una vez tras el Deploy. En el banco de pruebas basta con uno de los dos escritores (Node-RED o el script Python). Si los ejecuta a la vez sobre el mismo fichero, WAL lo permite, pero se duplicarán filas: este flujo no implementa la deduplicación de P6.

## 7. Importar el flujo y desplegar

1. Con el túnel abierto, entre en `http://127.0.0.1:1880/editor`.
2. Menú, Import. Desde el PC Windows, seleccione en el editor del navegador `deploy/raspberry-pi/nodered/flows/chamber-temps-sqlite-dashboard.json` si el repositorio está en ese equipo. Si lo toma de la Pi, copie `$REPO/deploy/raspberry-pi/nodered/flows/chamber-temps-sqlite-dashboard.json` a una ruta que `iotlab` pueda leer.
3. El nodo `sqlitedb` apunta a `/home/iotlab/chamber_samples.db`. Mode: `RWC`. Si usa otra ruta, cámbiela y conserve el mismo valor en el logger Python (`--db`).
4. En el nodo broker (127.0.0.1:1883), deje vacías las credenciales solo mientras el banco sea anónimo. Cuando active `password_file`, indique el usuario `nodered_lectura` y su contraseña (sección 6 del Bloque II: Node-RED solo lee telemetría).
5. Pulse **Deploy** completo. Como en el Bloque II, un despliegue completo reinicia la vista en memoria y no borra SQLite. No active a la vez un flujo P4 a P7 del máster y este flujo.
6. Pulse **Crear tablas** una vez, **antes** de esperar escrituras. En Debug no debe haber error SQL.
7. Abra `http://127.0.0.1:1880/dashboard/laboratorio`. El grupo de las 25 muestras se actualiza cada 5 s y también con **Consultar ahora**.

El flujo se suscribe solo a telemetría. Los tópicos de mando (`chamber/mN/cmd/#`, `chamber/all/cmd/#`) quedan reservados y este panel no publica en ellos (misma idea que P7: sin autoridad de mando).

## 8. Pruebas

Con el suscriptor de la sección 4.4 abierto, publique:

```bash
mosquitto_pub -h 127.0.0.1 -t chamber/m1/temps \
  -m '{"sensors":[{"rom":"28aabbccddeeff00","c":23.4},{"rom":"28aabbccddeeff01","c":23.5}],"ts":12}'
```

En el Debug debe aparecer una escritura por sonda del mensaje. El panel debe mostrar esas filas. Compruebe también un `state`:

```bash
mosquitto_pub -h 127.0.0.1 -t chamber/m1/state -r \
  -m '{"state":"OFF","duty":0.0,"pwm":0.0,"relays":{"spare":false,"inlet":false,"outlet":false,"heater":false},"fan_in":false,"fan_out":false,"relay_spare":false,"relay_heater":false,"faults":[],"uptime_s":12,"rssi":-50,"fw":"0.1.0"}'
```

Consulta directa, como `iotlab`:

```bash
sudo -u iotlab sqlite3 /home/iotlab/chamber_samples.db < "$REPO/deploy/raspberry-pi/nodered/query_latest25.sql"
```

Cuente filas por módulo y rol:

```bash
sudo -u iotlab sqlite3 /home/iotlab/chamber_samples.db \
  "SELECT module_id, role, sample_index, COUNT(*) FROM samples GROUP BY 1,2,3 ORDER BY 1,3;"
```

Una corrida sana con cinco ESP32 acaba con una clave por ROM y módulo. Si aún no hay ESP32, el `mosquitto_pub` anterior ya valida broker, flujo y base.

Para la prueba con hardware, flashee los cinco ESP32 (`MODULE_ID=m1` a `m5`, `MQTT_HOST` = IP de la Pi) con el firmware de producción en `firmware/esp32-module/` (DS18B20). Copie `firmware/esp32-module/secrets.ini.example` a `secrets.ini` en esa carpeta. Pines y mapa de GPIO del ESP32 DevKit V1 (30 pines): `firmware/esp32-module/include/board_config.h` y `PROJECT_SEED.md` §4.5. Otro módulo ESP32 puede necesitar otro cableado; los números están solo en `board_config.h`. La marca `ts` es el tiempo de arranque del ESP32, como se describe en la sección 6.

## 9. Mosquitto 1.x frente a 2.x

La «Guía del laboratorio, Bloque II» no incluye sintaxis de `mosquitto.conf`. Las preparaciones escritas para Mosquitto 1.x suelen limitarse a `apt install mosquitto` y a un `mosquitto_sub`: en la serie 1 el proceso escuchaba en todas las interfaces y permitía clientes anónimos por defecto.

En Mosquitto 2, que es lo que instala Bookworm, cambian dos puntos:

- Sin un `listener`, el proceso queda en localhost. Hay que declarar `listener 1883`, como en `orchestrator/src/orchestrator/broker_config/mosquitto.conf` (escucha en todas las interfaces; la Figura 1 exige 1883 en la LAN y en local). La forma `listener 1883 0.0.0.0` limita el enlace a IPv4 y no hace falta en esta LAN.
- El acceso anónimo está denegado por defecto. El Bloque II ya trabaja con `password_file` y cuentas de privilegio mínimo. `allow_anonymous true` queda restringido a la primera prueba de banco aislada (sección 4.2).

El resto (puerto 1883, tópicos, QoS, persistencia, clientes `mosquitto_pub` / `mosquitto_sub`) se mantiene.

## 10. Referencia rápida de comandos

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

# Node-RED como iotlab, solo localhost
bash <(curl -sL https://raw.githubusercontent.com/node-red/linux-installers/master/deb/update-nodejs-and-nodered) --confirm-pi --nodered-user=iotlab
sudo systemctl enable --now nodered.service
sudo -u iotlab bash -lc 'cd ~/.node-red && npm install node-red-node-sqlite @flowfuse/node-red-dashboard'
sudo systemctl restart nodered.service

# Túnel desde el equipo de desarrollo (IP de ejemplo del Bloque II)
ssh -L 1880:127.0.0.1:1880 iot@192.168.1.60
```

Editor: `http://127.0.0.1:1880/editor`  
Panel: `http://127.0.0.1:1880/dashboard/laboratorio`

## 11. Licencia y mantenimiento

Documento preparado para la cámara atmosférica IDeTIC y para su reutilización junto a la «Guía del laboratorio, Bloque II» (CURSO-IOT). Autor: Vicente Matus Icaza (IDeTIC-ULPGC). No sustituye las normas de seguridad de la cámara (corte térmico, fusible, MOSFET) cuando se pase del banco de pruebas MQTT a calentar el nichrome, ni los criterios de evaluación del máster, que aquella guía no incorpora.
