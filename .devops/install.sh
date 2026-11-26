#!/bin/bash

source $(dirname $(realpath "$0"))/build_utilities.sh

install_mantis()
{
    local sudo=""
    [ "$EUID" -ne 0 ] && sudo="sudo"
    build_mantis install
    $sudo ldconfig
}

install_mantis