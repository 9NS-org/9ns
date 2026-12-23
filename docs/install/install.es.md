# Instalación, actualización, reparación y desinstalación

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · **Español** · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · [한국어](install.ko.md) · [Bahasa Melayu](install.ms.md) · [Русский](install.ru.md) · [Türkçe](install.tr.md) · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.es.md)

Esta guía cubre el instalador nativo de Windows para todos los usuarios `9NS-Setup-1.5.5.exe`, el paquete MSI `9NS-Setup-1.5.5.msi`, el archivo portátil `9ns-windows-x64.zip` y los paquetes nativos de Linux `9ns_1.5.5_amd64.deb`, `9ns-1.5.5.x86_64.rpm` y el AppImage. El asistente de Windows y las opciones de línea de comandos son independientes del script opcional de Inno Setup.

## Paquetes de Linux

Los paquetes Debian e RPM instalan el mismo contenido:

| Ruta | Función |
| --- | --- |
| `/usr/bin/9ns` | Aplicación de escritorio Qt, se ejecuta como usuario normal. |
| `/usr/libexec/9ns/9nsd` | Resolutor sin interfaz usado por `9ns.service`. |
| `/usr/libexec/9ns/9ns-dns` | Ayudante opcional de anulación del DNS del host, dirigido por `9ns-dns.service`. |
| `/usr/lib/systemd/system/9ns.service` | Unidad de resolución del sistema. |
| `/usr/lib/systemd/system/9ns-dns.service` | Unidad opcional que dirige el DNS del host al resolutor. |
| `/usr/share/9ns/config.json` | Perfil de servicio de ejemplo. |
| `/usr/share/applications/9ns.desktop`, `/usr/share/icons/hicolor/scalable/apps/9ns.svg` | Entrada de escritorio e icono. |
| `/usr/share/doc/9ns/copyright` | Texto de la licencia AGPL-3.0. |

Instala con `sudo apt install ./9ns_1.5.5_amd64.deb` o `sudo dnf install ./9ns-1.5.5.x86_64.rpm`. La instalación nunca activa ni inicia una unidad y nunca toca `/etc/resolv.conf`.

### Configurar e iniciar el servicio del sistema

```bash
sudo install -d -m 0700 /etc/9ns
sudo install -o root -g root -m 0600 /usr/share/9ns/config.json /etc/9ns/config.json
sudo systemctl enable --now 9ns.service
systemctl status 9ns.service
```

El servicio se ejecuta como usuario dinámico sin privilegios con `CAP_NET_BIND_SERVICE`, lee el perfil mediante una credencial de systemd y avisa a systemd cuando está listo. Se niega a iniciar sin `/etc/9ns/config.json`. Verifica un perfil sin iniciar nada con `/usr/libexec/9ns/9nsd --check /etc/9ns/config.json`.

La aplicación de escritorio escribe su propia configuración de vista previa en `~/.config/9ns/config.json` y escucha en el puerto 1053, por lo que nunca entra en conflicto con el servicio. Solo `system_dns: true` en el perfil del servicio solicita enrutamiento del sistema.

### DNS del host opcional

`9ns-dns.service` está desactivado por defecto. Para enrutar el DNS del host a través de 9NS:

```bash
sudo systemctl enable --now 9ns-dns.service
```

Escribe `/etc/9ns/dns-override.conf` y se niega a tocar cualquier archivo que no haya creado. Deténlo para restaurar el comportamiento anterior del resolutor.

### Actualización y eliminación

```bash
sudo apt install ./9ns_1.5.5_amd64.deb   # o: sudo dnf upgrade -y ./9ns-1.5.5.x86_64.rpm
sudo apt remove 9ns                        # o: sudo dnf remove 9ns
```

Las actualizaciones detienen el servicio antes de sustituir el ayudante y lo dejan detenido para su revisión. La eliminación detiene ambas unidades, retira la anulación y deja intactos `/etc/9ns/` y `~/.config/9ns/` de la aplicación de escritorio.

### Otros artefactos de Linux

También se publica un AppImage (`9ns-1.5.5-x86_64.AppImage`) para distribuciones sin un DEB/RPM correspondiente. Márcalo como ejecutable y ejecútalo directamente; no se registra en systemd. El archivo portátil de Windows `9ns-windows-x64.zip` es un artefacto de compilación que usa el generador del instalador y sirve para despliegue manual; para uso normal prefiere el instalador nativo.

## Instalador de Windows

Se publican dos paquetes nativos: `9NS-Setup-1.5.5.exe` (el asistente y el instalador de línea de comandos descritos abajo) y `9NS-Setup-1.5.5.msi` (un envoltorio MSI para despliegue empresarial). El MSI expone las propiedades `INSTALLSERVICE` e `INSTALLDRIVER` y sigue los mismos valores predeterminados de componentes que el EXE. Prefiere el EXE para instalaciones interactivas y el MSI cuando tus herramientas de despliegue lo requieran.

## Requisitos

- Windows 10 u 11, x64 de 64 bits.
- Permisos de administrador. El instalador solicita elevación.
- El controlador opcional de protección DNS debe cumplir las normas de firma de Windows. Activa la firma de prueba solo si entiendes y aceptas sus riesgos.

Se comprueban Windows y x64, `tar.exe` del sistema, la ruta, los permisos, el espacio libre y los procesos y servicios de 9NS en ejecución.

## Instalación

1. Ejecuta `9NS-Setup-1.5.5.exe` y lee la licencia.
2. Elige **Typical** para usar los valores predeterminados o **Custom** para elegir la carpeta y los componentes.
3. Revisa la selección y espera a que termine. La aplicación solo se abre si pulsas **Finish** con el inicio activado.

Una instalación nueva crea accesos directos en el escritorio y en Inicio. El servicio y el controlador están desactivados por defecto. El controlador requiere una versión firmada compatible o un equipo de pruebas configurado.

El asistente de inicio de la aplicación es independiente del instalador. Al terminar el asistente se guarda la configuración; después puedes decidir si quieres iniciar el motor DNS. Si cancelas, el archivo queda intacto. La aplicación pide confirmación antes de sustituir una configuración anterior sin marca de finalización.

### Actualizar 9NS

Sal de 9NS desde la bandeja y detén el servicio normalmente para restaurar el DNS de los adaptadores. Antes de reinstalar el controlador, detén `NineNsFlt`. La instalación normal no cierra procesos ni servicios activos.

Se actualiza la carpeta registrada y se conservan los ajustes y copias DNS de `%ProgramData%\9NS` y el `config.json` de la raíz de instalación. Desmarcar componentes no los elimina. Al actualizar la ruta del servicio se conservan la cuenta, el inicio y la recuperación. Un servicio nuevo arranca en el siguiente inicio de Windows.

### Recuperación ante errores

Antes de sustituir archivos se registra su lista en un manifiesto de recuperación. Puedes reintentar incluso si falta `9ns.exe`. Se respetan los archivos ajenos, incluidos los nuevos.

**No hay reversión automática**. Puede haber archivos actualizados. Corrige el error y vuelve a ejecutar el instalador sin borrar el manifiesto. Si falla un servicio nuevo, se solicita revertir su creación y se indica si se pidió eliminarlo o si se desconoce su estado. Windows puede esperar a que se detenga y se cierren los identificadores abiertos.

El instalador no inicia el servicio, reinicia Windows, activa la firma de prueba ni desactiva el arranque seguro.

## Instalación desatendida y opciones

Usa PowerShell como administrador. Para instalar con `/silent` se requiere `/acceptlicense`. UAC sigue activo y la aplicación no se abre ni con `/launch=yes`.

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.5.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

Cada opción se admite una sola vez, sin distinguir mayúsculas de minúsculas.

| Opción | Función |
| --- | --- |
| `/silent` | Ocultar la interfaz. Instalar requiere `/acceptlicense`. |
| `/uninstall` | Eliminar la instalación registrada. |
| `/repair` | Volver a extraer los archivos para reparar la instalación registrada. |
| `/keepdata=yes\|no` | Conservar los datos al desinstalar. (Por defecto `yes`) |
| `/acceptlicense` | Aceptar la licencia AGPL v3 incluida. |
| `/dir=<absolute folder>` | Carpeta registrada o `Program Files\9NS` para instalaciones nuevas. |
| `/log=<absolute file>` | Crear un registro UTF-8 en una carpeta existente sin sobrescribir archivos. |
| `/desktop=yes\|no` | Acceso directo en el escritorio. (Por defecto `yes`) |
| `/startmenu=yes\|no` | Acceso directo en Inicio. (Por defecto `yes`) |
| `/service=yes\|no` | Registrar el servicio en segundo plano. (Por defecto `no`) |
| `/driver=yes\|no` | Instalar el controlador de protección DNS. (Por defecto `no`) |
| `/launch=yes\|no` | Abrir la aplicación al terminar. Siempre desactivado en modo silencioso. (Por defecto `yes`) |
| `/help`, `/?` | Mostrar ayuda. `/silent /help` la imprime sin diálogo. |

Entrecomilla todo argumento con espacios, por ejemplo `"/dir=C:\Program Files\9NS"`.

El registro único `%TEMP%\9NS-Setup-<random>.log` guarda las etapas, los errores previos y los avisos de integración. La pantalla final y la consola muestran la ruta.

### Códigos de instalación

| Código | Función |
| --- | --- |
| `0` | Correcto |
| `1` | Error de instalación o registro |
| `2` | Comando inválido |
| `3` | Error de comprobación previa |
| `4` | Archivos principales instalados con avisos de integración o registro. Consulta el registro antes de dar por instalado el servicio o controlador. |
| `1602` | Cancelado |

No combines `/uninstall` con `/repair` ni con opciones de componentes. `/dir` debe coincidir con la carpeta registrada. La eliminación silenciosa no requiere `/acceptlicense`.

## Desinstalación

Abre **Aplicaciones instaladas** o **Agregar o quitar programas** → **9NS** → **Desinstalar**, o ejecuta `uninstall.exe /uninstall` desde la carpeta registrada. Se solicitan permisos de administrador. Por defecto se conservan ajustes, registros y copias DNS.

Se requieren la instalación registrada y un manifiesto válido. Si falta o no se puede leer, falla la comprobación previa y se evita borrar la carpeta de forma recursiva.

Este ejemplo elimina también los datos de ejecución admitidos.

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

La carpeta del registro debe existir y el archivo debe ser nuevo. La desinstalación silenciosa de Windows conserva los datos por defecto.

Se cierra la interfaz instalada, se detiene y elimina el servicio, se espera al supervisor y se ejecuta `9ns.exe --restore-dns` antes de eliminar archivos. Después se limpian el servicio y el paquete identificado del controlador, los accesos compartidos, `HKCU\Software\9NS` del usuario actual, los archivos del manifiesto y las carpetas vacías. La entrada de programas (ARP) solo se elimina tras borrar los archivos correctamente. El informe y el registro indican si hace falta reiniciar para eliminar `uninstall.exe`.

Siempre se conservan los archivos desconocidos y el `config.json` de la raíz de instalación. `/keepdata=no` solo elimina `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` y rotaciones conocidas del registro en la carpeta protegida de datos. Se conservan las carpetas con contenido y se dejan en ejecución las copias portátiles externas.

Si falla la restauración del DNS o la eliminación del controlador, consulta los avisos del registro. Si falla el borrado de archivos, se conserva la entrada ARP para reintentar.

### Códigos de desinstalación

| Código | Función |
| --- | --- |
| `0` | Correcto |
| `1` | Error grave de operación o registro |
| `2` | Argumentos inválidos |
| `3` | Error de comprobación previa |
| `4` | Avisos. Consulta el registro y el informe final. |
| `1602` | Cancelado |

Usa `uninstall.bat` solo en emergencias si falta `uninstall.exe`. No restaura el DNS ni ofrece las mismas garantías de limpieza y registro. Ejecuta primero `9ns.exe --restore-dns` mientras esté disponible y luego el script como administrador. Los comandos de servicio admiten `--quiet` para ocultar diálogos modales.

## Reparación

Ejecuta `uninstall.exe /repair` o `uninstall.exe /repair /silent` desde la carpeta registrada. Se detienen los procesos instalados, se restaura el DNS de los adaptadores y se vuelven a extraer los archivos incluidos. Antes de sustituirlos se guardan el manifiesto y el desinstalador.

Se conservan los ajustes de `%ProgramData%\9NS`, los archivos ajenos y la versión actual. `/service=yes` y `/driver=yes` vuelven a registrar los componentes elegidos sin quitar los demás. Se aplican el registro y los códigos del instalador. La reparación nativa se ejecuta por comandos y carece de botón de reparación MSI en Windows.

## Crear el instalador nativo

Desde MSYS2 UCRT64 crea el paquete portátil y luego el instalador.

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

El generador reutiliza el ZIP portátil. Vuelve a crearlo tras cambiar la aplicación. El asistente y las opciones descritas corresponden al instalador nativo. Inno Setup usa un script independiente.
