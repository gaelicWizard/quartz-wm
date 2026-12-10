#!/bin/sh
cd "$(dirname "$0")" && cc -Wall -Wextra -Wno-missing-field-initializers -O2 -I/opt/X11/include -L/opt/X11/lib -o ewmh-demo ewmh-demo.c -lX11 -lXext
