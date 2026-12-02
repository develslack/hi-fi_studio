#!/usr/bin/env bash
set -e

APP_NAME="hifiStudio"
APP_DISPLAY_NAME="HI-FI Studio"
APP_VERSION="0.1.0"

SRC_DIR="src"
BUILD_DIR="build"
OBJ_DIR="${BUILD_DIR}/obj"
DIST_LINUX_DIR="dist/linux"
DIST_WIN_DIR="dist/windows"
LINUX_INSTALL_DIR="/opt/${APP_NAME}"
WIN_INSTALL_DIR="C:\\Program Files\\${APP_NAME}"

# Paquetes pkg-config base (se irán sumando gstreamer-1.0, taglib_c, etc. según avancemos)
GTK_PKG="${GTK_PKG:-gtk+-3.0}"
EXTRA_PKGS="${EXTRA_PKGS:-gstreamer-1.0 taglib_c}"

# Valores por defecto
DO_CLEAN=false
BUILD_MODE="release"
DO_INSTALL=false
DO_DEPLOY_LINUX=false
DO_DEPLOY_WIN=false
DO_RUN=false
AS_ROOT=false

# Colores para la salida en terminal
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
CYAN='\033[0;36m'
NC='\033[0m'

show_help() {
    cat << EOF
Uso: ./build.sh [OPCIONES]

Script de compilación, instalación, empaquetado y ejecución para ${APP_DISPLAY_NAME} (${APP_NAME}).
Las opciones son combinables entre sí.

Opciones:
  -h, --help               Muestra esta ayuda y sale.
  -c, --clean              Limpia compilaciones previas ('${BUILD_DIR}').
  -d, --debug              Compila en modo Debug para desarrollo (salida en '${BUILD_DIR}/').
  -r, --release            Compila en modo Release optimizado (por defecto).
  -i, --install            Instala la aplicación en '${LINUX_INSTALL_DIR}/' (Linux).
      --make-deploy-linux  Compila en Release y genera '${DIST_LINUX_DIR}/${APP_NAME}-<arch>.run'.
      --make-deploy-win    Compila en Release y genera '${DIST_WIN_DIR}/${APP_NAME}-<arch>.exe'.
  -x, --run                Ejecuta la aplicación tras compilar (ignorado en modos --make-deploy-*).
      --root               Ejecuta la aplicación como root (implica --run, ignorado en --make-deploy-*).

Variables de entorno opcionales:
  CC             Compilador C nativo (por defecto: gcc).
  WIN_CC         Compilador C cruzado MinGW (ej. x86_64-w64-mingw32-gcc).
  GTK_PKG        Paquete pkg-config de GTK (por defecto: gtk+-3.0; alternativa: gtk4).
  EXTRA_PKGS     Librerías pkg-config adicionales (ej. "gstreamer-1.0 taglib_c").

Ejemplos:
  ./build.sh --clean --debug -x
  ./build.sh --clean --release --install
  ./build.sh --clean --make-deploy-linux
  ./build.sh --clean --make-deploy-win
EOF
}

# Parseo de argumentos combinables
while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            show_help
            exit 0
            ;;
        -c|--clean)
            DO_CLEAN=true
            shift
            ;;
        -d|--debug)
            BUILD_MODE="debug"
            shift
            ;;
        -r|--release)
            BUILD_MODE="release"
            shift
            ;;
        -i|--install)
            DO_INSTALL=true
            shift
            ;;
        --make-deploy-linux)
            DO_DEPLOY_LINUX=true
            shift
            ;;
        --make-deploy-win)
            DO_DEPLOY_WIN=true
            shift
            ;;
        -x|--run)
            DO_RUN=true
            shift
            ;;
        --root)
            AS_ROOT=true
            DO_RUN=true
            shift
            ;;
        *)
            echo -e "${RED}[Error] Opción desconocida: $1${NC}"
            show_help
            exit 1
            ;;
    esac
done

# Verificar existencia del directorio fuente y main.c
if [ ! -f "${SRC_DIR}/main.c" ]; then
    echo -e "${RED}[Error] No se encontró '${SRC_DIR}/main.c' en el directorio actual.${NC}"
    exit 1
fi

# En modos --make-deploy-* siempre se compila en Release y NO se lanza la app
if [ "$DO_DEPLOY_LINUX" = true ] || [ "$DO_DEPLOY_WIN" = true ]; then
    BUILD_MODE="release"
    if [ "$DO_RUN" = true ]; then
        echo -e "${YELLOW}[Aviso] Se omite la ejecución automática porque se solicitó --make-deploy-*.${NC}"
        DO_RUN=false
        AS_ROOT=false
    fi
fi

# Detectar sistema operativo anfitrión
HOST_OS="$(uname -s)"
IS_WINDOWS_HOST=false
case "${HOST_OS}" in
    MINGW*|MSYS*|CYGWIN*)
        IS_WINDOWS_HOST=true
        ;;
esac

CORES=$(nproc 2>/dev/null || echo 2)

detect_native_cc() {
    if [ -n "${CC:-}" ] && command -v "${CC}" &> /dev/null; then
        echo "${CC}"
    elif command -v gcc &> /dev/null; then
        echo "gcc"
    elif command -v clang &> /dev/null; then
        echo "clang"
    else
        echo ""
    fi
}

detect_win_cc() {
    if [ -n "${WIN_CC:-}" ] && command -v "${WIN_CC}" &> /dev/null; then
        echo "${WIN_CC}"
        return
    fi

    if [ "$IS_WINDOWS_HOST" = true ]; then
        detect_native_cc
        return
    fi

    for candidate in x86_64-w64-mingw32-gcc i686-w64-mingw32-gcc; do
        if command -v "${candidate}" &> /dev/null; then
            echo "${candidate}"
            return
        fi
    done

    echo ""
}

copy_project_assets() {
    local dest_root="$1"

    mkdir -p "${dest_root}/documentation" "${dest_root}/icons"

    if [ -d "documentation" ] && [ "$(ls -A documentation 2>/dev/null)" ]; then
        cp -r documentation/. "${dest_root}/documentation/"
    fi

    if [ -d "resources/icons" ] && [ "$(ls -A resources/icons 2>/dev/null)" ]; then
        cp -r resources/icons/. "${dest_root}/icons/"
    elif [ -d "icons" ] && [ "$(ls -A icons 2>/dev/null)" ]; then
        cp -r icons/. "${dest_root}/icons/"
    fi
}

generate_desktop_file() {
    local dest_file="$1"
    local icon_value="multimedia-audio-player"

    if [ -f "resources/icons/${APP_NAME}.svg" ] || [ -f "icons/${APP_NAME}.svg" ]; then
        icon_value="${LINUX_INSTALL_DIR}/icons/${APP_NAME}.svg"
    elif [ -f "resources/icons/${APP_NAME}.png" ] || [ -f "icons/${APP_NAME}.png" ]; then
        icon_value="${LINUX_INSTALL_DIR}/icons/${APP_NAME}.png"
    fi

    cat > "${dest_file}" << EOF
[Desktop Entry]
Version=${APP_VERSION}
Type=Application
Name=${APP_DISPLAY_NAME}
GenericName=Reproductor, Conversor y Editor de Etiquetas de Audio
Comment=Suite todo en uno de reproducción, conversión y edición de etiquetas en C/GTK
Exec=${LINUX_INSTALL_DIR}/bin/${APP_NAME}
Icon=${icon_value}
Terminal=false
Categories=AudioVideo;Audio;Player;GTK;
StartupNotify=true
EOF
}

# Compilar fuentes C con detección de dependencias mediante pkg-config
compile_project() {
    local cc_bin="$1"
    local out_dir="$2"
    local mode="$3"
    local target_bin="$4"
    local pkg_cmd="${5:-pkg-config}"

    if ! command -v "${pkg_cmd}" &> /dev/null; then
        echo -e "${RED}[Error] No se encontró '${pkg_cmd}' en el sistema.${NC}"
        exit 1
    fi

    local all_pkgs="${GTK_PKG} ${EXTRA_PKGS}"
    if ! ${pkg_cmd} --exists ${all_pkgs}; then
        echo -e "${RED}[Error] Faltan librerías de desarrollo para pkg-config: ${all_pkgs}${NC}"
        echo -e "${YELLOW}Sugerencia: instala los paquetes -dev/-devel correspondientes (ej. libgtk-3-dev o gtk+3).${NC}"
        exit 1
    fi

    local pkg_cflags pkg_libs gtk_ver
    pkg_cflags=$(${pkg_cmd} --cflags ${all_pkgs})
    pkg_libs=$(${pkg_cmd} --libs ${all_pkgs})
    gtk_ver=$(${pkg_cmd} --modversion "${GTK_PKG}" 2>/dev/null || echo "desconocida")

    local mode_flags="-O2 -DNDEBUG"
    if [ "${mode}" = "debug" ]; then
        mode_flags="-O0 -g3 -DDEBUG"
    fi

    local base_cflags="-std=c11 -Wall -Wextra -I${SRC_DIR} ${mode_flags} ${pkg_cflags}"
    local ldflags="${pkg_libs}"

    # En Windows en modo Release ocultamos la consola negra de fondo
    if [[ "${target_bin}" == *.exe ]] && [ "${mode}" = "release" ]; then
        ldflags="${ldflags} -mwindows"
    fi

    mkdir -p "${out_dir}/obj"

    mapfile -t C_FILES < <(find "${SRC_DIR}" -type f -name "*.c" | sort)
    if [ ${#C_FILES[@]} -eq 0 ]; then
        echo -e "${RED}[Error] No se encontraron archivos .c en '${SRC_DIR}/'.${NC}"
        exit 1
    fi

    echo -e "${GREEN}==> Configurando ${APP_NAME} con ${cc_bin} (${GTK_PKG} ${gtk_ver} | Modo: ${mode})...${NC}"
    echo -e "${GREEN}==> Compilando ${#C_FILES[@]} archivos fuente (${CORES} hilos disponibles)...${NC}"

    local obj_files=()
    local pids=()

    for src_file in "${C_FILES[@]}"; do
        local rel_path="${src_file#${SRC_DIR}/}"
        local obj_file="${out_dir}/obj/${rel_path%.c}.o"
        local dep_file="${obj_file%.o}.d"
        mkdir -p "$(dirname "${obj_file}")"
        obj_files+=("${obj_file}")

        # Compilación incremental: recompila si cambió el .c o alguno de sus headers (.d)
        local needs_build=false
        if [ ! -f "${obj_file}" ] || [ "${src_file}" -nt "${obj_file}" ]; then
            needs_build=true
        elif [ -f "${dep_file}" ]; then
            while IFS= read -r dep; do
                dep="${dep%%:*}"
                dep="${dep//\\/}"
                for word in ${dep}; do
                    if [ -f "${word}" ] && [ "${word}" -nt "${obj_file}" ]; then
                        needs_build=true
                        break 2
                    fi
                done
            done < "${dep_file}"
        fi

        if [ "$needs_build" = true ]; then
            echo -e "  ${CYAN}[CC]${NC} ${src_file}"
            "${cc_bin}" ${base_cflags} -MMD -MP -MF "${dep_file}" -c "${src_file}" -o "${obj_file}" &
            pids+=($!)
            if [ ${#pids[@]} -ge "${CORES}" ]; then
                wait "${pids[0]}"
                pids=("${pids[@]:1}")
            fi
        fi
    done

    for pid in "${pids[@]}"; do
        wait "${pid}"
    done

    echo -e "${GREEN}==> Enlazando binario ${target_bin}...${NC}"
    "${cc_bin}" "${obj_files[@]}" -o "${target_bin}" ${ldflags}
}

# ==============================================================================
# 1. Limpieza previa si se solicitó (--clean)
# ==============================================================================
if [ "$DO_CLEAN" = true ]; then
    echo -e "${YELLOW}==> Limpiando archivos de compilación previos...${NC}"
    rm -rf "${BUILD_DIR}"
fi

mkdir -p "${BUILD_DIR}"

# ==============================================================================
# 2. Empaquetado autocontenido para Linux (--make-deploy-linux)
# ==============================================================================
if [ "$DO_DEPLOY_LINUX" = true ]; then
    if [ "$IS_WINDOWS_HOST" = true ]; then
        echo -e "${RED}[Error] --make-deploy-linux debe ejecutarse en un entorno Linux.${NC}"
        exit 1
    fi

    CC_BIN=$(detect_native_cc)
    if [ -z "${CC_BIN}" ]; then
        echo -e "${RED}[Error] No se encontró un compilador C (gcc o clang) en el sistema.${NC}"
        exit 1
    fi

    BIN_PATH="${BUILD_DIR}/${APP_NAME}"
    compile_project "${CC_BIN}" "${BUILD_DIR}" "release" "${BIN_PATH}" "pkg-config"

    ARCH=$(uname -m)
    STAGE_DIR="${BUILD_DIR}/deploy_stage_linux"
    mkdir -p "${DIST_LINUX_DIR}"
    RUN_OUTPUT="${DIST_LINUX_DIR}/${APP_NAME}-${ARCH}.run"

    echo -e "${CYAN}==> Preparando paquete autocontenido Linux (${ARCH})...${NC}"
    rm -rf "${STAGE_DIR}"
    mkdir -p "${STAGE_DIR}/bin" "${STAGE_DIR}/libs" "${STAGE_DIR}/share"

    cp "${BIN_PATH}" "${STAGE_DIR}/bin/${APP_NAME}"
    strip --strip-unneeded "${STAGE_DIR}/bin/${APP_NAME}" 2>/dev/null || true
    copy_project_assets "${STAGE_DIR}"

    # Recolectar librerías compartidas específicas de GTK/GLib/Audio usadas por el binario
    echo -e "${GREEN}==> Recolectando librerías en libs/...${NC}"
    APP_LIBS=$(ldd "${BIN_PATH}" | awk '/=> \// {print $3}' | grep -E '/lib(gtk|gdk|gio|glib|gobject|pango|cairo|harfbuzz|atk|gst|tag)' || true)
    for lib in ${APP_LIBS}; do
        [ -f "${lib}" ] && cp -Ln "${lib}" "${STAGE_DIR}/libs/"
    done

    # Copiar esquemas GLib compilados si existen para asegurar portabilidad de diálogos GTK
    if [ -d "/usr/share/glib-2.0/schemas" ]; then
        mkdir -p "${STAGE_DIR}/share/glib-2.0/schemas"
        cp -r /usr/share/glib-2.0/schemas/*.compiled "${STAGE_DIR}/share/glib-2.0/schemas/" 2>/dev/null || true
    fi

    if command -v patchelf &> /dev/null; then
        echo -e "${GREEN}==> Ajustando RPATH con patchelf...${NC}"
        patchelf --set-rpath '$ORIGIN/../libs' "${STAGE_DIR}/bin/${APP_NAME}" 2>/dev/null || true
        find "${STAGE_DIR}/libs" -type f -name "*.so*" -exec patchelf --set-rpath '$ORIGIN' {} + 2>/dev/null || true
    else
        echo -e "${YELLOW}[Aviso] 'patchelf' no encontrado; el binario dependerá de las librerías del sistema.${NC}"
    fi

    find "${STAGE_DIR}/libs" -type f -name "*.so*" -exec strip --strip-unneeded {} + 2>/dev/null || true

    generate_desktop_file "${STAGE_DIR}/${APP_NAME}.desktop"

    PAYLOAD_TAR="${BUILD_DIR}/payload_linux.tar.gz"
    tar -czf "${PAYLOAD_TAR}" -C "${STAGE_DIR}" .

    cat > "${RUN_OUTPUT}" << 'EOF'
#!/usr/bin/env bash
set -e

APP_NAME="hifiStudio"
APP_DISPLAY_NAME="HI-FI Studio"
INSTALL_DIR="/opt/${APP_NAME}"

if [ "$(id -u)" -ne 0 ]; then
    echo "==> Se requieren permisos de root para instalar ${APP_DISPLAY_NAME} en ${INSTALL_DIR}..."
    if command -v sudo &> /dev/null; then
        exec sudo bash "$0" "$@"
    elif command -v pkexec &> /dev/null; then
        exec pkexec bash "$0" "$@"
    else
        exec su -c "bash '$0' $*"
    fi
fi

echo "==> Instalando ${APP_DISPLAY_NAME} en ${INSTALL_DIR}..."
rm -rf "${INSTALL_DIR}"
mkdir -p "${INSTALL_DIR}"

ARCHIVE_LINE=$(awk '/^__ARCHIVE_BELOW__/ {print NR + 1; exit 0;}' "$0")
tail -n+"${ARCHIVE_LINE}" "$0" | tar -xzf - -C "${INSTALL_DIR}"

chmod 755 "${INSTALL_DIR}/bin/${APP_NAME}"
ln -sf "${INSTALL_DIR}/bin/${APP_NAME}" "/usr/local/bin/${APP_NAME}"

if [ -f "${INSTALL_DIR}/${APP_NAME}.desktop" ]; then
    mkdir -p /usr/share/applications
    cp "${INSTALL_DIR}/${APP_NAME}.desktop" "/usr/share/applications/${APP_NAME}.desktop"
fi

echo "==> ${APP_DISPLAY_NAME} instalado correctamente en ${INSTALL_DIR}."
echo "==> Puedes abrirlo desde el menú de aplicaciones o ejecutando: ${APP_NAME}"
exit 0

__ARCHIVE_BELOW__
EOF

    cat "${PAYLOAD_TAR}" >> "${RUN_OUTPUT}"
    chmod +x "${RUN_OUTPUT}"

    rm -rf "${STAGE_DIR}" "${PAYLOAD_TAR}"
    echo -e "${GREEN}==> Instalador Linux generado: ${RUN_OUTPUT} ($(du -h "${RUN_OUTPUT}" | cut -f1))${NC}"
fi

# ==============================================================================
# 3. Empaquetado autocontenido para Windows (--make-deploy-win)
# ==============================================================================
if [ "$DO_DEPLOY_WIN" = true ]; then
    WIN_CC_BIN=$(detect_win_cc)
    if [ -z "${WIN_CC_BIN}" ]; then
        echo -e "${RED}[Error] No se encontró un compilador MinGW (gcc / x86_64-w64-mingw32-gcc) para Windows.${NC}"
        exit 1
    fi

    WIN_PKG_CMD="pkg-config"
    if [ "$IS_WINDOWS_HOST" = false ] && command -v x86_64-w64-mingw32-pkg-config &> /dev/null; then
        WIN_PKG_CMD="x86_64-w64-mingw32-pkg-config"
    fi

    WIN_BUILD_DIR="${BUILD_DIR}/win_release"
    mkdir -p "${WIN_BUILD_DIR}"
    WIN_BIN_PATH="${WIN_BUILD_DIR}/${APP_NAME}.exe"

    compile_project "${WIN_CC_BIN}" "${WIN_BUILD_DIR}" "release" "${WIN_BIN_PATH}" "${WIN_PKG_CMD}"

    WIN_ARCH="x86_64"
    case "${WIN_CC_BIN}" in
        *i686*|*mingw32-gcc) [[ "${WIN_CC_BIN}" != *x86_64* ]] && WIN_ARCH="x86" ;;
    esac

    STAGE_WIN_DIR="${BUILD_DIR}/deploy_stage_win"
    mkdir -p "${DIST_WIN_DIR}"
    EXE_OUTPUT="${DIST_WIN_DIR}/${APP_NAME}-${WIN_ARCH}.exe"

    echo -e "${CYAN}==> Preparando paquete autocontenido Windows (${WIN_ARCH})...${NC}"
    rm -rf "${STAGE_WIN_DIR}"
    mkdir -p "${STAGE_WIN_DIR}/bin" "${STAGE_WIN_DIR}/share"

    cp "${WIN_BIN_PATH}" "${STAGE_WIN_DIR}/bin/${APP_NAME}.exe"
    copy_project_assets "${STAGE_WIN_DIR}"

    # Recolectar DLLs de GTK/MinGW necesarias junto al ejecutable en bin/
    SYSROOT_BIN=$(dirname "$(command -v "${WIN_CC_BIN}")")
    OBJDUMP_BIN=$(command -v x86_64-w64-mingw32-objdump || command -v objdump || echo "")
    if [ -n "${OBJDUMP_BIN}" ]; then
        NEEDED_DLLS=$("${OBJDUMP_BIN}" -p "${STAGE_WIN_DIR}/bin/${APP_NAME}.exe" 2>/dev/null \
            | awk '/DLL Name:/ {print $3}' | sort -u)
        for dll in ${NEEDED_DLLS}; do
            [ -f "${SYSROOT_BIN}/${dll}" ] && cp -n "${SYSROOT_BIN}/${dll}" "${STAGE_WIN_DIR}/bin/"
        done
    fi

    NSI_FILE="${BUILD_DIR}/${APP_NAME}.nsi"
    ABS_EXE_OUTPUT="$(realpath -m "${EXE_OUTPUT}" 2>/dev/null || echo "$(pwd)/${EXE_OUTPUT}")"
    ABS_STAGE_WIN="$(realpath "${STAGE_WIN_DIR}" 2>/dev/null || echo "$(pwd)/${STAGE_WIN_DIR}")"

    cat > "${NSI_FILE}" << EOF
!define APP_NAME "${APP_NAME}"
!define APP_DISPLAY_NAME "${APP_DISPLAY_NAME}"
!define APP_VERSION "${APP_VERSION}"

Name "\${APP_DISPLAY_NAME} \${APP_VERSION}"
OutFile "${ABS_EXE_OUTPUT}"
InstallDir "${WIN_INSTALL_DIR}"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

Page directory
Page instfiles
UninstPage confirm
UninstPage instfiles

Section "Instalar \${APP_DISPLAY_NAME}"
    SetOutPath "\$INSTDIR"
    File /r "${ABS_STAGE_WIN}\\*.*"

    CreateDirectory "\$SMPROGRAMS\\\${APP_DISPLAY_NAME}"
    CreateShortCut "\$SMPROGRAMS\\\${APP_DISPLAY_NAME}\\\${APP_DISPLAY_NAME}.lnk" "\$INSTDIR\\bin\\${APP_NAME}.exe"
    CreateShortCut "\$SMPROGRAMS\\\${APP_DISPLAY_NAME}\\Desinstalar \${APP_DISPLAY_NAME}.lnk" "\$INSTDIR\\uninstall.exe"

    WriteUninstaller "\$INSTDIR\\uninstall.exe"
SectionEnd

Section "Uninstall"
    Delete "\$SMPROGRAMS\\\${APP_DISPLAY_NAME}\\\${APP_DISPLAY_NAME}.lnk"
    Delete "\$SMPROGRAMS\\\${APP_DISPLAY_NAME}\\Desinstalar \${APP_DISPLAY_NAME}.lnk"
    RMDir "\$SMPROGRAMS\\\${APP_DISPLAY_NAME}"
    RMDir /r "\$INSTDIR"
SectionEnd
EOF

    if command -v makensis &> /dev/null; then
        echo -e "${GREEN}==> Generando instalador Windows (.exe) con NSIS...${NC}"
        makensis -V2 "${NSI_FILE}"
        rm -rf "${STAGE_WIN_DIR}" "${NSI_FILE}"
        echo -e "${GREEN}==> Instalador Windows generado: ${EXE_OUTPUT} ($(du -h "${EXE_OUTPUT}" | cut -f1))${NC}"
    else
        echo -e "${YELLOW}[Aviso] 'makensis' (NSIS) no está instalado. Se dejó la estructura lista en '${STAGE_WIN_DIR}'.${NC}"
    fi
fi

# ==============================================================================
# 4. Compilación estándar de desarrollo/release (cuando no se pidió deploy)
# ==============================================================================
if [ "$DO_DEPLOY_LINUX" = false ] && [ "$DO_DEPLOY_WIN" = false ]; then
    CC_BIN=$(detect_native_cc)
    if [ -z "${CC_BIN}" ]; then
        echo -e "${RED}[Error] No se encontró un compilador C (gcc o clang) en el sistema.${NC}"
        exit 1
    fi

    if [ "$IS_WINDOWS_HOST" = true ]; then
        BIN_PATH="${BUILD_DIR}/${APP_NAME}.exe"
    else
        BIN_PATH="${BUILD_DIR}/${APP_NAME}"
    fi

    compile_project "${CC_BIN}" "${BUILD_DIR}" "${BUILD_MODE}" "${BIN_PATH}" "pkg-config"
    echo -e "${GREEN}==> Compilación exitosa: ${BIN_PATH}${NC}"

    # 5. Instalación directa en /opt/hifiStudio/ (Linux)
    if [ "$DO_INSTALL" = true ]; then
        if [ "$IS_WINDOWS_HOST" = true ]; then
            echo -e "${YELLOW}[Aviso] En Windows utiliza --make-deploy-win para generar el instalador en '${DIST_WIN_DIR}/'.${NC}"
        else
            echo -e "${YELLOW}==> Instalando ${APP_DISPLAY_NAME} en ${LINUX_INSTALL_DIR}/...${NC}"
            TMP_DESKTOP="${BUILD_DIR}/${APP_NAME}.desktop"
            generate_desktop_file "${TMP_DESKTOP}"

            INSTALL_CMD="mkdir -p '${LINUX_INSTALL_DIR}/bin' '${LINUX_INSTALL_DIR}/icons' '${LINUX_INSTALL_DIR}/documentation' && \
                         cp '${BIN_PATH}' '${LINUX_INSTALL_DIR}/bin/${APP_NAME}' && \
                         chmod 755 '${LINUX_INSTALL_DIR}/bin/${APP_NAME}' && \
                         ln -sf '${LINUX_INSTALL_DIR}/bin/${APP_NAME}' '/usr/local/bin/${APP_NAME}' && \
                         cp '${TMP_DESKTOP}' '/usr/share/applications/${APP_NAME}.desktop'"

            if [ -d "resources/icons" ] && [ "$(ls -A resources/icons 2>/dev/null)" ]; then
                INSTALL_CMD="${INSTALL_CMD} && cp -r resources/icons/. '${LINUX_INSTALL_DIR}/icons/'"
            elif [ -d "icons" ] && [ "$(ls -A icons 2>/dev/null)" ]; then
                INSTALL_CMD="${INSTALL_CMD} && cp -r icons/. '${LINUX_INSTALL_DIR}/icons/'"
            fi

            if [ -d "documentation" ] && [ "$(ls -A documentation 2>/dev/null)" ]; then
                INSTALL_CMD="${INSTALL_CMD} && cp -r documentation/. '${LINUX_INSTALL_DIR}/documentation/'"
            fi

            if [ "$(id -u)" -eq 0 ]; then
                eval "${INSTALL_CMD}"
            elif command -v sudo &> /dev/null; then
                sudo bash -c "${INSTALL_CMD}"
            elif command -v pkexec &> /dev/null; then
                pkexec bash -c "${INSTALL_CMD}"
            else
                echo -e "${YELLOW}Introduce la contraseña de root para instalar en ${LINUX_INSTALL_DIR}:${NC}"
                su -c "${INSTALL_CMD}"
            fi

            rm -f "${TMP_DESKTOP}"
            echo -e "${GREEN}==> Instalación completada en ${LINUX_INSTALL_DIR}/bin/${APP_NAME}${NC}"
        fi
    fi

    # 6. Ejecución si se indicó --run o --root
    if [ "$DO_RUN" = true ]; then
        if [ "$DO_INSTALL" = true ] && [ "$IS_WINDOWS_HOST" = false ]; then
            EXEC_TARGET="${LINUX_INSTALL_DIR}/bin/${APP_NAME}"
        else
            EXEC_TARGET="./${BIN_PATH}"
        fi

        if [ "$AS_ROOT" = true ] && [ "$IS_WINDOWS_HOST" = false ]; then
            echo -e "${YELLOW}==> Ejecutando ${EXEC_TARGET} como root...${NC}"
            if [ "$(id -u)" -eq 0 ]; then
                "${EXEC_TARGET}"
            elif command -v pkexec &> /dev/null; then
                pkexec env DISPLAY="$DISPLAY" XAUTHORITY="$XAUTHORITY" "$(realpath "${EXEC_TARGET}")"
            elif command -v sudo &> /dev/null; then
                sudo -E "${EXEC_TARGET}"
            else
                su -c "${EXEC_TARGET}"
            fi
        else
            echo -e "${GREEN}==> Ejecutando ${EXEC_TARGET}...${NC}"
            "${EXEC_TARGET}"
        fi
    fi
fi
