<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Cliente DNS avanzado del sistema para Windows y Linux**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · **Español** · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

<div align="center">
  <img src="../Main.png" alt="Ventana principal de 9NS con la barra lateral Logs, DNS y Settings y la tabla de servidores DNS" width="900">
</div>

## Descripción general

**9NS** es un cliente, proxy y motor de enrutamiento DNS para Windows 10 y 11 (x64) y Linux (x86_64). Recibe las consultas del sistema en el puerto local 53 y las dirige a través de servidores ascendentes configurables, transportes cifrados, grupos de servidores y reglas de filtrado.

Consulta [install.md](../install/install.es.md) para instalar, actualizar, automatizar la instalación, reparar o desinstalar 9NS.

## Funciones

- **DNS cifrado:** DNS over HTTPS (DoH), DoH over HTTP/3 (el tipo DoH3 se guarda pero aún no está implementado), DNS over TLS (DoT), DNS over QUIC (DoQ), DNSCrypt y Oblivious DoH (ODoH); también está disponible DNS sin cifrar.
- **Selección de resolutor:** Configura servidores y grupos con conmutación por error, selección del más rápido, turnos rotativos o selección aleatoria. Las opciones EDNS por ascendente cubren el tamaño de carga, los prefijos de subred del cliente, NSID, cookies y opciones personalizadas.
- **Reglas y filtrado:** Dirige o bloquea dominios según el patrón y el tipo de consulta. Importa archivos hosts y listas de bloqueo.
- **DNSSEC:** Valida las respuestas seguras de los ascendentes y notifica si son seguras, inseguras, no válidas o indeterminadas.
- **Privacidad:** Interfaz de bucle local de doble pila, mitigación de fugas de DNS en equipos con varias interfaces y un supervisor que puede restaurar el DNS de los adaptadores tras un cierre inesperado. Los controles opcionales de política DNS interceptan DNS inyectado, bloquean el DNS TCP del sistema y omiten el DNS local durante el inicio de sesión en portales cautivos.
- **Herramientas de consulta:** Explora el historial de consultas en vivo, examina detalles de paquetes decodificados y en bruto, busca y filtra resultados y revisa la latencia.
- **Navegador de resolutores:** Busca resolutores y retransmisores públicos, mide la latencia, ordena y filtra entradas e importa listas Markdown, CSV o TXT. Una lista importada sustituye al catálogo visible hasta la próxima actualización desde la web.
- **Integraciones opcionales:** Ejecuta un servicio de Windows en segundo plano o un resolutor systemd de Linux, activa el controlador de protección DNS del núcleo o usa un proxy SOCKS/HTTP CONNECT de reenvío que solo escucha en la interfaz de bucle local.
- **[Personal DNS Servers](../dnsserver/SERVER.md):** Instale y gestione un resolvedor Linux por SSH.
- **DNS Checker:** Con el motor de 9NS en marcha, introduzca una URL o un nombre de host.

Consulta [features.md](../features/features.es.md) para conocer los protocolos, las herramientas de la interfaz, la importación de listas y las limitaciones del proxy.

## Requisitos

### Windows

- Windows 10 u 11, x64 de 64 bits.
- Permisos de administrador para ejecutar la aplicación, ya que gestiona el DNS local y los ajustes de los adaptadores.
- El controlador opcional requiere Windows Driver Kit y un certificado de firma de confianza o una configuración de firma de prueba.

### Linux

- Una distribución x86_64 con systemd (Debian, Ubuntu, Fedora y RHEL son los destinos cualificados).
- Qt 6.12.1, OpenSSL 3 con QUIC y HPKE, libsodium, libcurl y libsystemd.
- Permisos de administrador para ejecutar el `9ns.service` incluido en el puerto 53. La aplicación de escritorio se ejecuta como usuario normal y ofrece una vista previa en el puerto 1053.

## Compilación

Ejecuta estos comandos en la raíz del proyecto desde MSYS2 UCRT64 con CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, libssh y nlohmann-json.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

En Linux, compila de forma nativa con CMake, Ninja y la misma cadena de herramientas fijada:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Crea `9ns_1.5.7_amd64.deb` o `9ns-1.5.7.x86_64.rpm` con `-DNS9_FORMAT=DEB` o `-DNS9_FORMAT=RPM` y `cpack`. Consulta [CONTRIBUTING.md](../../CONTRIBUTING.md) para conocer la cadena de herramientas completa y las reglas de empaquetado.

En Linux, [`scripts/setup-mxe-cross.sh`](../../scripts/setup-mxe-cross.sh) ya no es necesario para una compilación nativa; se mantiene para generar de forma cruzada el binario de Windows desde Linux. Consulta [CONTRIBUTING.md](../../CONTRIBUTING.md) para compilar, probar y empaquetar el proyecto.

## Configuración

En Windows, la configuración de la aplicación se guarda en `%ProgramData%\9NS\config.json`. En Linux, el perfil del servicio es `/etc/9ns/config.json` y la vista previa de escritorio `~/.config/9ns/config.json`. Las opciones opcionales del proxy y un ejemplo completo están documentados en [`src/config/config.example.json`](../../src/config/config.example.json).

### Primer inicio y ajustes de DNS

Termina el asistente de inicio para guardar `"First start wizard": true` en `config.json`. Si cancelas, el archivo queda intacto y el asistente vuelve a aparecer en el próximo inicio. Si ya existe una configuración sin esta marca, 9NS pide confirmación antes de sustituirla. Guardar e iniciar el motor son decisiones independientes. El asistente añade una regla **Predeterminada** editable que al principio coincide con `*` y usa el servidor o grupo predeterminado. Permanece al final y no se puede eliminar desde la interfaz de reglas; las reglas nuevas se insertan encima.

En **Configuración → DNS → Validación y diagnóstico**, el **Nombre de host de prueba** (`test_hostname`) es `example.com` por defecto. Los servidores que pruebes reciben este nombre, así que elige un nombre de host público. Las **Comprobaciones simultáneas de servidores** (`concurrent_server_checks`) son 10 por defecto (rango 1–64). En el navegador de resolutores públicos, las comprobaciones por encima de ese límite esperan una ranura libre. Guarda antes de iniciar nuevas pruebas manuales; estos ajustes no controlan las comprobaciones automáticas del grupo más rápido.

El grupo **Protección DNS** contiene cuatro ajustes opcionales (todos con valor predeterminado `false`):

- `clear_dns_cache_on_change` vacía la caché de respuestas del resolutor de escritorio en ejecución e intenta vaciar la caché del cliente DNS de Windows tras guardar, importar o recargar una configuración modificada. Los borradores, las escrituras fallidas y las guardas sin cambios no vacían ninguna caché. El servicio de Windows tiene su propia caché y lee los ajustes guardados al reiniciarse.
- `intercept_injected_dns` fuerza el puerto UDP 53 a través de 9NS para que los filtros de terceros no puedan inyectar DNS hacia resolutores remotos. Se aplica con el guardián DNS del núcleo opcional NineNsFlt.
- `block_system_dns_tcp` bloquea el DNS sin cifrar por TCP desde el resolutor del sistema hacia destinos distintos del bucle local. El bucle local sigue permitido. También se aplica con el controlador NineNsFlt.
- `captive_portal_and_local_bypass` detecta portales cautivos y dirige los nombres locales (y el tráfico de inicio de sesión del portal) al DNS del adaptador durante un máximo de cinco minutos por sesión de portal.

**Configuración → General → Registro de consultas** contiene preferencias de visualización por usuario (mostrar u ocultar el Registro de consultas y un filtro de estado predeterminado). Se guardan en los ajustes del usuario, no en `config.json`.

El navegador de resolutores se sincroniza con el [repositorio oficial de resolutores y retransmisores DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers). Las importaciones admiten archivos Markdown (`.md`/`.markdown`), CSV y TXT de hasta 8 MiB; cada registro debe incluir una huella `sdns://` válida.

## Instalación y desinstalación

En Windows, el asistente de instalación nativo (`9NS-Setup-1.5.7.exe`) y el paquete MSI (`9NS-Setup-1.5.7.msi`) permiten instalar, actualizar, reparar y desinstalar. También se publica un ZIP portátil (`9ns-windows-x64.zip`).

En Linux, instala el paquete de la distribución con `sudo apt install ./9ns_1.5.7_amd64.deb` o `sudo dnf install ./9ns-1.5.7.x86_64.rpm`. El paquete incluye la aplicación de escritorio (`/usr/bin/9ns`), el resolutor sin interfaz (`/usr/libexec/9ns/9nsd`) y dos unidades systemd. Nada se activa ni se inicia durante la instalación: crea `/etc/9ns/config.json` a partir del ejemplo en `/usr/share/9ns/config.json` y luego ejecuta `sudo systemctl enable --now 9ns.service`. El servicio independiente `9ns-dns.service` es opcional y dirige el DNS del host al resolutor.

Para los requisitos, las opciones de línea de comandos, la conservación de datos y la recuperación, consulta [install.md](../install/install.es.md).

## Donaciones

9NS es gratuito y de código abierto. Puedes contribuir a su mantenimiento con una donación en bitcoin.

**BTC (Native SegWit / bech32)**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

La misma dirección aparece en **Acerca de 9NS** y en el botón **Donar** del navegador de resolutores públicos.

---

## Licencia

9NS se distribuye bajo la licencia GNU Affero General Public License v3.0. Consulta [LICENSE](../../LICENSE) para más información.
