<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Cliente DNS avanzado para Windows**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · **Español** · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

## Descripción general

**9NS** es un cliente, proxy y motor de enrutamiento DNS para Windows 10 y 11 (x64). Recibe las consultas del sistema en el puerto local 53 y las dirige a servidores o grupos según las reglas de filtrado y los protocolos de cifrado elegidos.

Consulta [install.md](../install/install.es.md) para instalar, actualizar, automatizar la instalación, reparar o desinstalar 9NS.

## Funciones

- Usa DNS cifrado con DoH, DoT, DoQ, DNSCrypt y ODoH, o DNS sin cifrar.
- Configura servidores y grupos con conmutación por error, selección del más rápido, turnos rotativos o selección aleatoria.
- Dirige o bloquea dominios según el patrón y el tipo de consulta. Importa archivos hosts y listas de bloqueo.
- Valida las respuestas con DNSSEC y comprueba si son seguras, inseguras, no válidas o indeterminadas.
- Usa la interfaz de bucle local con IPv4 e IPv6 y reduce las fugas de DNS en equipos con varias interfaces. Un proceso de supervisión puede restaurar el DNS de los adaptadores tras un cierre inesperado.
- Busca y filtra el historial de consultas en tiempo real, examina paquetes en bruto y decodificados y revisa la latencia.
- Busca, ordena y filtra resolutores y retransmisores públicos y compara sus tiempos de respuesta. Una lista importada sustituye al catálogo visible hasta la próxima actualización desde la web.
- Puedes ejecutar un servicio de Windows en segundo plano, activar el controlador de protección DNS del núcleo o usar un proxy SOCKS/HTTP CONNECT que solo escucha en la interfaz de bucle local.

Consulta [features.md](../features/features.md) para conocer los protocolos, las herramientas de la interfaz, la importación de listas y las limitaciones del proxy.

## Requisitos

- Windows 10 u 11 (x64).
- Permisos de administrador para gestionar el DNS local y los adaptadores de red.
- El controlador opcional requiere Windows Driver Kit y un certificado de firma de confianza o una configuración de firma de prueba.

## Compilación

Ejecuta estos comandos en la raíz del proyecto desde MSYS2 UCRT64 con CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, nlohmann-json.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

En Linux, [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) prepara las dependencias de Qt con MXE, compila la aplicación y las pruebas para Windows y ejecuta CTest con Wine. Consulta [CONTRIBUTING.md](../../CONTRIBUTING.md) para compilar, probar y empaquetar el proyecto.

## Configuración

La configuración se guarda en `%ProgramData%\9NS\config.json`. Encontrarás un ejemplo completo con las opciones del proxy en [src/config/config.example.json](../../src/config/config.example.json).

El asistente de inicio guarda la configuración antes de preguntar si quieres iniciar el motor DNS. También añade una regla predeterminada editable que permanece al final de la lista. En los ajustes de DNS puedes elegir el nombre de host para las pruebas manuales y cuántos servidores se comprueban a la vez.

El navegador se sincroniza con el repositorio oficial de resolutores y retransmisores públicos de [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers). Admite archivos Markdown (`.md` o `.markdown`), CSV y TXT de hasta 8 MiB. Cada registro debe incluir una huella `sdns://` válida.

## Instalación y desinstalación

El asistente y el instalador de línea de comandos permiten instalar, actualizar, reparar y desinstalar 9NS. Consulta [install.md](../install/install.es.md) para conocer los requisitos, las opciones, la conservación de datos y la recuperación.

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
