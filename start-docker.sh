#!/bin/bash

docker run --rm -it --device=/dev/ttyACM0 -v $(pwd):/project -w /project -u $(id -u) -e HOME=/tmp --group-add $(getent group uucp | cut -d: -f3) espressif/idf:v6.0.1

