#!/bin/bash

# Create or update the TotalSegmentator venv, and download weights. Used by the script filters and the installers.
# Usage: cxCreateTotalSegmentatorVenv.sh venvPath [task ...]
# venvPath = The venv root, e.g. ~/CustusX/virtualEnvironments/TotalSegmentator/venv
# task = Tasks to download weights for. Default: all the script filters use. "none" downloads no weights.
# Exits with 1 if the venv could not be installed, and 3 if only some weights could not be downloaded (2 is bash's own error code).

TOTALSEG_VERSION="2.18.0" # The CLI changes between releases: re-check totalseg_download_weights when bumping
DIPY_VERSION="1.11.0" # The newest dipy with prebuilt wheels for Python 3.10 (Ubuntu 22.04)
DEFAULT_TASKS=(total total_fast total_mr total_fast_mr lung_vessels lung_nodules
	liver_vessels liver_lesions liver_segments liver_lesions_mr liver_segments_mr)
DOWNLOAD_TIMEOUT_S=1800 # TotalSegmentator's own download has no timeout
INSTALLED="import importlib.util as u, sys; sys.exit(not all(u.find_spec(p) for p in ('totalsegmentator', 'torch', 'nnunetv2')))"
MISSING="import importlib.util as u; print(', '.join(p for p in ('totalsegmentator', 'torch', 'nnunetv2') if not u.find_spec(p)))"
PINNED="import importlib.metadata as m, sys; sys.exit(m.version('TotalSegmentator') != '$TOTALSEG_VERSION')"

venv="$1"
shift
tasks=("$@")
if [ ${#tasks[@]} -eq 0 ]; then
	tasks=("${DEFAULT_TASKS[@]}")
elif [ "${tasks[*]}" = "none" ]; then
	tasks=()
fi

# On Linux the system python, not one from e.g. conda that happens to be first in PATH. On macOS it is too old.
systemPython() {
	if [ "$(uname)" = "Linux" ] && [ -x /usr/bin/python3 ]; then
		echo /usr/bin/python3
	else
		echo python3
	fi
}

venvPython() {
	"$venv/bin/python" -c "$1" 2>/dev/null
}

# macOS has timeout only as gtimeout, from Homebrew's coreutils
withTimeout() {
	if command -v timeout >/dev/null; then
		timeout "$DOWNLOAD_TIMEOUT_S" "$@"
	elif command -v gtimeout >/dev/null; then
		gtimeout "$DOWNLOAD_TIMEOUT_S" "$@"
	else
		"$@"
	fi
}

# Only a venv (with pyvenv.cfg) that lacks the packages, so a wrong path or a broken library never deletes anything
removeUnusableVenv() {
	if [ -f "$venv/pyvenv.cfg" ] && ! venvPython "$INSTALLED"; then
		echo "The TotalSegmentator environment in $venv can't be used, and is removed. Missing:"
		"$venv/bin/python" -c "$MISSING" 2>&1 | tail -1
		rm -rf "$venv"
	fi
}

# Else pip could install into another python, or a failed install make removeUnusableVenv delete the files there
isMissingEmptyOrVenv() {
	local entries
	[ ! -d "$venv" ] || [ -f "$venv/pyvenv.cfg" ] || { entries="$(ls -A "$venv")" && [ -z "$entries" ]; }
}

createVenv() {
	local python
	python="$(systemPython)"
	if ! "$python" -c 'import sys; sys.exit(sys.version_info < (3, 10))'; then
		echo "ERROR: $python is too old for TotalSegmentator (needs >= 3.10)."
		echo "On Ubuntu, use 22.04 or 24.04. On macOS, install a newer python3, e.g. with Homebrew."
		return 1
	fi
	mkdir -p "$(dirname "$venv")" || return 1
	if ! "$python" -m venv "$venv"; then
		if command -v apt-get >/dev/null; then
			echo "$python -m venv failed, trying to install python3-venv"
			sudo apt-get install -y python3-venv && "$python" -m venv "$venv" || return 1
		else
			return 1
		fi
	fi
}

installVenv() {
	removeUnusableVenv
	if ! isMissingEmptyOrVenv; then
		echo "ERROR: $venv is not empty, and not a virtual environment. Remove it, or use another path."
		return 1
	fi
	if [ ! -x "$venv/bin/python" ]; then
		createVenv || return 1
	fi
	"$venv/bin/pip" install --upgrade pip || return 1
	"$venv/bin/pip" install "dipy==$DIPY_VERSION" || return 1
	"$venv/bin/pip" install "TotalSegmentator==$TOTALSEG_VERSION" || return 1
}

downloadWeights() {
	local task attempt result
	for task in "${tasks[@]}"; do
		for attempt in 1 2 3; do
			result=0
			withTimeout "$venv/bin/totalseg_download_weights" -t "$task" || result=$?
			if [ "$result" -eq 0 ]; then
				break
			elif [ "$result" -ne 124 ] && [ "$attempt" -lt 3 ]; then
				echo "Download attempt $attempt for $task failed, retrying in 5s..."
				sleep 5
			else
				# No retry after a timeout (124): a hanging connection would block for hours
				echo "WARNING: Could not download the TotalSegmentator weights for $task."
				echo "         TotalSegmentator downloads them when a filter first needs them."
				retval=3
				break
			fi
		done
	done
}

retval=0
if [ -z "$venv" ]; then
	echo "Usage: $0 venvPath [task ...]"
	retval=1
elif venvPython "$INSTALLED" && venvPython "$PINNED"; then
	echo "TotalSegmentator $TOTALSEG_VERSION is already installed in $venv"
	downloadWeights
elif echo "Installing TotalSegmentator $TOTALSEG_VERSION in $venv..." && installVenv; then
	downloadWeights
else
	echo "ERROR: Could not install TotalSegmentator in $venv"
	removeUnusableVenv
	retval=1
fi
exit $retval
