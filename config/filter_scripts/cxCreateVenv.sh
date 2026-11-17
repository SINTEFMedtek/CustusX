#!/bin/bash

# Create python virtual environment
# Usage:
# cxCreateVenv venvBasePath reqPath
# venvBasePath = Path to location where the venv should be created
# reqPath = Path to requirements.txt, or program name to install

venvBasePath=$1;
scriptDir="$(cd "$(dirname "$0")" && pwd)";
reqPath=$2;

#if [ $1 -eq 0 ]; then
if [ -z $venvBasePath ]; then
  echo "No venvBasePath input. Setting it to ./"
  venvBasePath="./";
fi

#if [ $2 -eq 0 ]; then
if [ -z $reqPath ]; then
  echo "No reqPath input. Setting it to $venvBasePath"
  reqPath=$venvBasePath;
fi

cd "$venvBasePath";
# venvBasePath is already the intended venv root (GenericScriptFilter derives it
# by stripping "bin/python" off the .ini's environment path), so the venv must be
# created directly in "." here - creating a nested "venv" subdir instead leaves
# the real venv one level too deep, and CustusX then can't find its python binary.
if [[ $reqPath == *"."* ]] || [[ $reqPath == *"/"* ]]; then # If using requirements.txt
  python3 -m venv .;
  source bin/activate;
  pip install --upgrade pip;
  python -m pip install -r "$reqPath/requirements.txt";
elif [[ $reqPath == "TotalSegmentator" ]]; then
  # No weights: TotalSegmentator downloads the ones a filter needs when it runs
  "$scriptDir/cxCreateTotalSegmentatorVenv.sh" "$(pwd)" none
  exit $?
else #Install other program, not tested
  python3 -m venv .;
  source bin/activate;
  pip install --upgrade pip;
  python -m pip install $reqPath;
fi

deactivate
