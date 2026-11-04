# Source this to use the nRF Connect SDK v2.2 toolchain inside the
# nordicplayground/nrfconnect-sdk:v2.2-branch container. Needed in shells
# that don't have it on PATH yet, e.g. `docker exec`.
#
# Overrides: NCS_TOOLCHAIN (toolchain dir), WORKSPACE (west workspace).

NCS_TOOLCHAIN="${NCS_TOOLCHAIN:-/root/ncs/toolchains/v2.2.0}"
WORKSPACE="${WORKSPACE:-/workdir}"

# NCS toolchain environment, as listed in $NCS_TOOLCHAIN/environment.json
if [ -d "$NCS_TOOLCHAIN" ]; then
	export PATH="$NCS_TOOLCHAIN/bin:$NCS_TOOLCHAIN/usr/bin:$NCS_TOOLCHAIN/usr/local/bin:$NCS_TOOLCHAIN/opt/bin:$NCS_TOOLCHAIN/opt/zephyr-sdk/arm-zephyr-eabi/bin:$PATH"
	export LD_LIBRARY_PATH="$NCS_TOOLCHAIN/lib:$NCS_TOOLCHAIN/lib/x86_64-linux-gnu:$NCS_TOOLCHAIN/usr/local/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
	export PYTHONHOME="$NCS_TOOLCHAIN/usr/local"
	export PYTHONPATH="$NCS_TOOLCHAIN/usr/local/lib/python3.8/site-packages"
	export GIT_EXEC_PATH="$NCS_TOOLCHAIN/usr/local/libexec/git-core"
	export ZEPHYR_SDK_INSTALL_DIR="$NCS_TOOLCHAIN/opt/zephyr-sdk"
fi
export ZEPHYR_BASE="${ZEPHYR_BASE:-$WORKSPACE/zephyr}"
