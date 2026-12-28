# 9NS – Referencia de funciones

[English](features.md) · [العربية](features.ar.md) · [Deutsch](features.de.md) · **Español** · [فارسی](features.fa.md) · [Français](features.fr.md) · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · [Bahasa Melayu](features.ms.md) · [Русский](features.ru.md) · [Türkçe](features.tr.md) · [简体中文](features.zh_CN.md)

9NS es un cliente DNS del sistema, proxy y motor de enrutamiento para Windows y Linux. Escucha el tráfico DNS del sistema en el puerto local 53 y enruta las solicitudes a través de servidores ascendentes, grupos, reglas e integraciones de seguridad opcionales configurados. Esta página describe las capacidades principales de la aplicación; consulte [README.md](../../README.md) para la descripción del proyecto e [install.md](../install/install.es.md) para las instrucciones de instalación, reparación y desinstalación.

## Protocolos DNS y sellos de resolución

9NS admite estos protocolos ascendentes:

- **DNS simple:** UDP y TCP tradicionales en el puerto 53, con control de reserva y tiempos de espera.
- **DNS over HTTPS (DoH):** DNS cifrado sobre HTTP/2. Las IP de arranque configurables evitan depender del arranque DNS cuando se llega a un resolutor por nombre de host.
- **DNS over HTTPS 3 (DoH3):** DoH sobre HTTP/3. El tipo `doh3` se valida y se guarda, pero informa «not implemented in this build» hasta que se distribuya un cliente HTTP/3; use `doh` o `doq` hasta entonces.
- **DNS over TLS (DoT):** TLS sobre el puerto TCP 853, con indicación de nombre de servidor (SNI) y verificación mediante el almacén de confianza de la plataforma.
- **DNSCrypt v2:** DNS cifrado y autenticado con DNSCrypt v2.
- **DNSCrypt anonimizado:** Enrutamiento DNSCrypt de dos saltos a través de repetidores. Los sellos DNS usan el identificador de protocolo `0x81`.
- **Oblivious DoH (ODoH):** Consultas cifradas con HPKE enviadas a través de repetidores ODoH, de modo que el destino y el repetidor reparten el conocimiento del cliente y la consulta. Los sellos usan el identificador `0x85`; también se admite el funcionamiento directo al destino cuando está configurado.
- **DNS over QUIC (DoQ):** Flujos QUIC sobre UDP puerto 853, con TLS 1.3 y ALPN `doq`.

Los sellos DNS (`sdns://`) se pueden importar y decodificar en los protocolos cifrados admitidos. La información del protocolo del resolutor se deriva del sello.

## Ascendentes, grupos y balanceo

Configure servidores ascendentes individuales, agrúpelos en grupos y elija un destino predeterminado. Estrategias de grupo:

- **Conmutación por error:** Probar los servidores por orden de prioridad y pasar a otro cuando uno falla.
- **Más rápido:** Preferir el servidor con la menor latencia de ida y vuelta medida.
- **Por turnos:** Distribuir las solicitudes de manera uniforme entre los miembros sanos.
- **Aleatorio:** Elegir al azar entre los miembros activos del grupo.

Las pestañas **Servidores DNS** y **Grupos** admiten pruebas de ascendentes en línea y gestión de grupos. Ambas tablas comparten una columna de casillas con encabezado de selección total de tres estados, ordenación por tipo y columnas redimensionables cuyo ancho y orden se conservan. La selección está ligada a identificadores de negocio estables, por lo que sobrevive al orden y a las reconstrucciones. La **Eliminación** masiva (con confirmación, lista de omisión consciente de dependencias e informe de resultados) está disponible en ambas tablas. La **Prueba** masiva está disponible en la tabla de servidores DNS (progreso por fila, selección conservada y un resumen que nombra cada fallo). Las pruebas manuales aquí, en el editor de servidores y en el navegador de resolutores públicos envían una consulta A para el **Nombre de host de prueba**. Ajústelo en **Configuración → DNS → Validación y diagnóstico** (`test_hostname`; por defecto `example.com`). Use un nombre DNS público sin punto final. Las **Comprobaciones simultáneas de servidores** (`concurrent_server_checks`) limitan cuántas comprobaciones del navegador se ejecutan a la vez: 10 por defecto, configurable de 1 a 64. Las comprobaciones adicionales se ponen en cola en lugar de omitirse. Guarde los ajustes antes de probar. Las comprobaciones automáticas del grupo **Más rápido** siguen usando `example.com` y no emplean el límite de concurrencia manual.

### Opciones EDNS por ascendente

Cada servidor DNS puede llevar sus propios ajustes EDNS (clave JSON `edns`):

- **Activar opciones EDNS** (`enabled`) — activa el bloqueo para ese ascendente.
- **Tamaño de carga UDP** (`payload_size`) — 512–4096, por defecto 1232.
- **Subred del cliente (ECS)** (`client_subnet`) — con longitud de prefijo IPv4 0–32 (por defecto 24) e IPv6 0–128 (por defecto 56).
- **NSID** (`nsid`) — solicita la opción de identidad del servidor.
- **Cookies** (`cookies`) — activa las cookies DNS.
- **Opciones personalizadas** (`options`) — una lista de entradas `{ "code": 1–65535, "hex": "..." }`.

La validación rechaza tamaños de carga fuera de 512–4096, longitudes de prefijo fuera de sus rangos, códigos de opción fuera de 1–65535, códigos duplicados y códigos personalizados que colisionen con los conmutadores dedicados NSID (3), ECS (8) o cookie (10). El tamaño de carga EDNS y las opciones participan en la clave de la caché de respuestas.

## Reglas, archivos hosts y filtrado

El motor de reglas evalúa las reglas en orden y usa la primera que coincida. Los patrones admiten comodines como `*.example.com`, `*` y `ad*.domain.org`; en el editor de reglas, separa los nombres de host con punto y coma o saltos de línea.

Las reglas se pueden restringir por tipo de consulta DNS (por ejemplo A, AAAA, PTR o ANY). El proxy de bucle local no admite reglas vinculadas a una interfaz de red. Acciones:

- **Procesar:** Enrutar la consulta a un ascendente o grupo elegido.
- **Bloquear:** Devolver NXDOMAIN, una IP nula (`0.0.0.0` o `::`), REFUSED, o descartar la solicitud silenciosamente.
- **Omitir:** Resolver directamente mediante el adaptador de red del sistema en lugar de la ruta del proxy configurada.
- **Local:** Devolver una dirección IPv4 o IPv6 estática configurada.

Los archivos con formato hosts y las listas de bloqueo se pueden importar al flujo de trabajo de reglas.

Al terminar el asistente de inicio se crea una regla **Predeterminada** al final. Al principio coincide con `*` y usa el servidor o grupo predeterminado global. Puedes editar la regla y elegir un destino explícito, pero no puedes eliminarla ni moverla en la interfaz de reglas. Las reglas nuevas, incluidas las creadas desde el Registro de consultas, se insertan encima. En JSON, el asistente guarda `"First start wizard": true` y marca la última regla con `"is_default_rule": true`. Si una configuración completada carece de una regla marcada, 9NS añade una al cargar el archivo.

## Validación DNSSEC

Para las respuestas ascendentes seguras admitidas, 9NS valida el bit Authenticated Data (AD) y comprueba la validez de RRSIG frente a las horas de inicio y caducidad. Los resultados se notifican como **Seguro**, **Inseguro**, **Bogus** o **Indeterminado**. Las respuestas Bogus se devuelven como SERVFAIL para no aceptar respuestas que fallan la validación.

## Privacidad, DNS de adaptadores y recuperación

9NS configura direcciones DNS de bucle invertido de doble pila (`127.0.0.1` y `::1`) en los adaptadores de red activos y mitiga las fugas DNS multihomed de Windows gestionando la directiva `DisableSmartNameResolution`.

Un vigilante de recuperación ante fallos aislado supervisa el proxy principal y puede restaurar la configuración DNS original de los adaptadores tras una terminación inesperada. La aplicación también ofrece un comando explícito de restauración DNS: `9ns.exe --restore-dns`.

## Opciones de política DNS

**Configuración → DNS → Protección DNS** contiene cuatro ajustes opcionales (todos con valor predeterminado `false`). El primero es un comportamiento de caché; los otros tres son opciones de política solo para Windows:

- **Vaciar la caché DNS al guardar la configuración** (`clear_dns_cache_on_change`) — vacía la caché de respuestas del resolutor de escritorio en ejecución e intenta vaciar la caché del cliente DNS de Windows tras guardar, importar o recargar una configuración modificada.
- **Interceptar paquetes DNS inyectados por filtros de terceros** (`intercept_injected_dns`) — fuerza el puerto UDP 53 a través de 9NS para que los filtros no puedan inyectar DNS hacia resolutores remotos. Se aplica con el controlador de protección DNS del núcleo opcional NineNsFlt.
- **Bloquear DNS sin cifrar por TCP desde el resolutor del sistema** (`block_system_dns_tcp`) — bloquea el puerto TCP 53 hacia destinos distintos del bucle local (el bucle local queda excluido para que 9NS siga funcionando). También se aplica con el controlador NineNsFlt.
- **Detectar portales cautivos y omitir el DNS local** (`captive_portal_and_local_bypass`) — los nombres locales y, durante el inicio de sesión del portal, otras consultas DNS pasan al servidor DNS del adaptador activo (sin cifrar) durante un máximo de cinco minutos por sesión de portal, sin tocar los ascendentes configurados ni la caché de respuestas.

## Interfaz y diagnóstico

La navegación principal es una barra lateral plegable con tres destinos: **Registros**, **DNS** y **Configuración**. El conmutador alterna entre icono+título y solo iconos y se recuerda entre sesiones. Cada destino agrupa el trabajo relacionado tras pestañas de formulario. Los atajos de teclado saltan directamente a una pestaña (`Ctrl+1`–`Ctrl+6`):

| Atajo | Destino | Pestaña |
| --- | --- | --- |
| `Ctrl+1` | Registros | Registro de consultas |
| `Ctrl+2` | DNS | Servidores DNS |
| `Ctrl+3` | DNS | Grupos |
| `Ctrl+4` | DNS | Reglas |
| `Ctrl+5` | Configuración | (pestaña de Configuración actual) |
| `Ctrl+6` | Registros | Registro del sistema |

- **[Personal DNS Servers](../dnsserver/SERVER.md):** Instale y gestione un resolvedor Linux por SSH.
- **DNS Checker:** Con el motor de 9NS en marcha, introduzca una URL o un nombre de host. Exporte las respuestas a CSV. Las consultas PTR usan las direcciones devueltas por A y AAAA.
- **Registros → Registro de consultas:** Historial acotado de consultas con búsqueda de dominios (`Ctrl+F`), filtro por estado, ordenación numérica de latencia y acciones de clic derecho para bloquear, omitir o inspeccionar. La visualización del registro y su filtro de estado predeterminado se pueden cambiar en **Configuración → General → Registro de consultas**.
- **Registros → Registro del sistema:** Buscar con Ctrl+F en los últimos 5.000 mensajes de diagnóstico, filtrar por nivel y copiar las entradas coincidentes. Desplazarse hacia arriba pausa el desplazamiento automático; **Más reciente** lo reanuda. **Borrar registro** borra solo el historial en memoria.
- **DNS → Servidores DNS:** Resolutores ascendentes, destino predeterminado y pruebas de latencia en línea. Selección con casillas y encabezado de selección total de tres estados, eliminación masiva (ambas tablas) y prueba masiva (servidores) con resultados por fila, y opciones EDNS y DoH3 por servidor. **Resolutores públicos** abre el navegador para buscar, medir e importar.
- **DNS → Grupos:** Grupos de servidores DNS con estrategias de conmutación por error, más rápido, por turnos o aleatorias. Buscar miembros del grupo por nombre o protocolo y seleccionar o deseleccionar todos a la vez.
- **DNS → Reglas:** Reglas de enrutamiento y bloqueo por primera coincidencia, con reordenación por teclado.
- **Configuración:** Cuatro pestañas — *General* (idioma, funcionamiento en segundo plano, registro y visualización del Registro de consultas), *DNS* (agrupada en *Escucha y caché*, *Integración del sistema*, *Protección DNS* y *Validación y diagnóstico*), *Proxies* (reenvío local de entrada y proxy DNS de salida) y *Servicio de Windows*.

La barra de estado muestra los totales de consultas en vivo, las consultas bloqueadas, las consultas por segundo y la tasa de aciertos de la caché.

El inspector de consultas DNS separa el resumen del evento, la solicitud y la respuesta. Muestra campos decodificados –incluidos destinos CNAME, preferencia e intercambio MX, y prioridad, peso, puerto y destino SRV– junto a los datos hexadecimales sin procesar. Las secciones de paquete ausentes y mal formadas se identifican explícitamente. Los usuarios pueden buscar en los campos decodificados y filtrar las líneas hexadecimales, ASCII y de desplazamiento del paquete; el filtrado hexadecimal tiene antirrebote y resalta la primera coincidencia de cada línea visible.

## Navegador de resolutores y repetidores públicos

El navegador se sincroniza con el [repositorio oficial de resolutores DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers), incluidos resolutores públicos, repetidores, servidores ODoH y repetidores ODoH. Admite búsqueda por nombre, país y protocolo; filtros de capacidades para DNSSEC, sin registros y sin filtrado; y medición de RTT en vivo. Haga clic en una fila o en su casilla para seleccionarla, o use Ctrl/Mayús-clic para seleccionar varias. La latencia se ordena numéricamente de forma predeterminada y se indica con colores según umbrales.

Los usuarios pueden importar listas de resolutores o repetidores desde archivos Markdown (`.md` o `.markdown`), CSV y TXT de hasta 8 MiB. Las importaciones sustituyen el catálogo mostrado; **Actualizar desde la web** restaura la lista integrada del repositorio. Los elementos con sellos mal formados se marcan como **No válido** en el navegador, y se rechaza la importación de un sello no válido en la configuración del resolutor. Los sellos de repetidor no se aceptan como ascendentes de resolutor independientes. El navegador también admite la importación de servidores con un clic y la generación de grupos de servidores.

El importador acepta extensiones sin distinguir mayúsculas y minúsculas, con o sin punto inicial, y elimina una marca de orden de bytes UTF-8 inicial. Las entradas Markdown usan encabezados `##` y un sello en su propia línea. El CSV reconoce nombres de encabezado normalizados (se ignoran mayúsculas, espacios, guiones bajos y guiones), incluidos `stamp` y alias como `sdns` o `resolverstamp`; también se aceptan filas sin encabezado cuando un campo empieza por `sdns://`. Los campos CSV entre comillas pueden contener comas, comillas duplicadas y saltos de línea. Los campos de capacidad y las descripciones opcionales pueden aportar indicadores de DNSSEC, sin registros y sin filtrado. Los archivos TXT ignoran las líneas vacías y las que empiezan por `#` o `//`; un sello puede aparecer solo o tras un nombre de entrada. Un archivo TXT con encabezados Markdown `##` se analiza como Markdown.

Los fallos de lectura y análisis usan valores `ListErrorCode` estables en lugar de obligar a la interfaz a comparar textos de diagnóstico en inglés. Los códigos distinguen el límite de tamaño de 8 MiB, la entrada vacía, el fallo de lectura, una lectura sin progreso, un campo CSV entre comillas sin terminar, la ausencia de entradas y una extensión no admitida. La interfaz localiza estas condiciones conocidas y conserva los detalles de lectura proporcionados por el sistema operativo como texto complementario. Los fallos de apertura de archivo de `QFile::open()` siguen mostrando directamente el `errorString()` de Qt; aún no se clasifican mediante esta enumeración.

## Servicio en segundo plano de Windows

9NS puede ejecutarse como servicio en segundo plano de Windows cuando no hay ningún usuario conectado. Comandos de servicio:

```cmd
9ns.exe --install-service
9ns.exe --uninstall-service
9ns.exe --start-service
9ns.exe --stop-service
9ns.exe --enable-service-autostart
9ns.exe --disable-service-autostart
9ns.exe --service
```

Desactivar el inicio automático cambia el servicio a Manual; no detiene un servicio ya en ejecución ni impide un inicio explícito posterior. Los comandos de inicio y detención esperan a que el Administrador de control de servicios confirme el estado solicitado. Para las opciones de componentes de instalación y el comportamiento de actualización del servicio, consulte [install.md](../install/install.es.md).

## Demonio resolutor de Linux y unidades systemd

En Linux, el paquete incluye un resolutor sin interfaz (`9nsd`) y dos unidades systemd. La instalación del paquete no activa ni inicia nada.

- **`9ns.service`** ejecuta `9nsd` como usuario dinámico sin privilegios con `CAP_NET_BIND_SERVICE` y lee `/etc/9ns/config.json` mediante una credencial de systemd. Valide un perfil con `9nsd --check /etc/9ns/config.json`.
- **`9ns-dns.service`** es opcional y dirige el DNS del host al resolutor escribiendo `/etc/9ns/dns-override.conf`. Se niega a tocar cualquier archivo que no haya creado; deténgalo para restaurar el comportamiento anterior del resolutor.

La aplicación de escritorio escribe su propia configuración de vista previa en `~/.config/9ns/config.json` y escucha en el puerto 1053, por lo que nunca entra en conflicto con el servicio. Solo `system_dns: true` en el perfil del servicio solicita enrutamiento del sistema.

## Controlador de protección DNS del kernel opcional

El controlador de devolución de llamada NineNsFlt de la Plataforma de filtrado de Windows bloquea el tráfico DNS (UDP/TCP puerto 53) hacia direcciones no locales y fuerza la resolución DNS a través de 9NS a nivel de kernel. Se incluye en el paquete portátil y en el instalador nativo, pero es opcional. Se instala como servicio de kernel que depende del Motor de filtrado base (BFE).

El controlador está firmado de prueba de forma predeterminada. Úselo solo en una máquina de prueba con el modo de firma de prueba activado y confíe en el certificado usado para firmar el paquete, o use un certificado de firma de código de confianza. Mientras la protección está activa, también bloquea el propio tráfico ascendente DNS sin cifrar de 9NS; use en su lugar un ascendente cifrado como DoH, DoT, DoQ, ODoH o DNSCrypt.

## Proxy de reenvío local

El proxy de reenvío local opcional acepta **SOCKS5**, **SOCKS4/4a** y **HTTP CONNECT** en un puerto TCP con autodetección. Solo escucha en el bucle invertido (`127.0.0.1` y, cuando está disponible, `::1`), está desactivado de forma predeterminada y funciona en modo interfaz gráfica y servicio. El puerto predeterminado es `1080`; los ajustes surten efecto en el siguiente inicio del motor. Un puerto de proxy ocupado se registra sin detener el DNS.

Use la resolución remota de nombres de host de SOCKS5 (a menudo llamada `socks5h`) o SOCKS4a para enviar los nombres de host a través de 9NS en lugar de que el cliente los resuelva. Estas resoluciones siguen las reglas DNS normales, la caché, los grupos y la canalización DNSSEC, y aparecen en el Registro de consultas. Las reglas de bloqueo rechazan conexiones; las reglas locales usan la dirección estática configurada. Una regla de omisión no omite la resolución DNS para los destinos de reenvío, y las direcciones numéricas no pueden recuperar un nombre de host ya resuelto por el cliente.

La autenticación opcional de usuario/contraseña admite SOCKS5 y HTTP Basic; ambas credenciales deben configurarse juntas. SOCKS4/4a se rechaza cuando la autenticación está activada. Las credenciales se guardan en el archivo de configuración protegido, pero no se cifran por separado. El proxy admite túneles TCP CONNECT y, cuando está activada la opción **Reenviar también solicitudes HTTP sin cifrar** (por defecto, `allow_plain_http`), el reenvío de HTTP simple en forma absoluta. No admite SOCKS BIND ni UDP ASSOCIATE. Las conexiones se limitan a 128 con un tiempo de inactividad de retransmisión de 120 segundos.

## Proxy ascendente DNS de salida

El bloque de configuración separado `upstream_proxy` enruta los **transportes ascendentes DNS** admitidos a través de un proxy HTTP CONNECT o SOCKS5. No enruta a través del proxy de salida las conexiones de aplicación aceptadas por el proxy de reenvío local.

El puerto `0` selecciona `1080` para SOCKS5 o `8080` para HTTP. DoH y ODoH usan WinHTTP y requieren un proxy HTTP, no SOCKS5; se omite la fijación de IP de arranque porque el proxy alcanza el destino. El DNS simple usa TCP cuando se usa proxy, y DoT usa un túnel. Las combinaciones no admitidas se rechazan en lugar de recurrir silenciosamente al DNS directo, y un fallo de consulta DNS no desencadena una reserva de conexión directa. El nombre de host del propio proxy puede resolverse por el sistema fuera del túnel. Los ascendentes DoQ y DNSCrypt no se admiten con un proxy ascendente.

## Configuración

En Windows, la configuración se guarda en `%ProgramData%\9NS\config.json`. En Linux, el perfil del servicio está en `/etc/9ns/config.json` y la vista previa de escritorio en `~/.config/9ns/config.json`. Los bloques opcionales `forward_proxy` y `upstream_proxy` están desactivados de forma predeterminada; omitirlos conserva el comportamiento de solo DNS. Consulte [`src/config/config.example.json`](../../src/config/config.example.json) para ver un ejemplo completo.
